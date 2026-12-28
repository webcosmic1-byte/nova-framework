// ============================================================
//  nova::AssetManager self-check — load, cache, manifest, hot reload
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>

#include <cstdint>
#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::AssetManager")

    const std::string dir = TempFile::uniquePath("nova-assets");
    FileSystem::createDirectories(dir);

    FileSystem::writeAll(FileSystem::join(dir, "hello.txt"), "hello nova");
    FileSystem::writeAll(FileSystem::join(dir, "data.json"), R"({"name": "nova", "level": 3})");
    FileSystem::writeBytes(FileSystem::join(dir, "raw.bin"), std::vector<std::uint8_t>{1, 2, 3, 250});
    FileSystem::writeAll(FileSystem::join(dir, "manifest.json"),
                         R"({"greeting": "hello.txt", "level": "data.json"})");

    // ---- text ----
    {
        AssetManager assets(dir);
        NOVA_CHECK_STR_EQ(assets.root(), dir);
        NOVA_CHECK_FALSE(assets.hotReload());

        AssetHandle<std::string> text = assets.loadText("hello.txt");
        NOVA_CHECK_TRUE(text.valid());
        NOVA_CHECK_STR_EQ(text.get(), "hello nova");
        NOVA_CHECK_TRUE(text.path().find("hello.txt") != std::string::npos);
        NOVA_CHECK_EQ(assets.count(), 1u);

        // cache: dobara load -> wahi object, ref count badha
        AssetHandle<std::string> again = assets.loadText("hello.txt");
        NOVA_CHECK_TRUE(again == text);
        NOVA_CHECK_EQ(assets.count(), 1u);

        const std::size_t before = text.useCount();
        {
            AssetHandle<std::string> copy = text;
            NOVA_CHECK_EQ(text.useCount(), before + 1);
            NOVA_CHECK_STR_EQ(copy.get(), "hello nova");
        }
        NOVA_CHECK_EQ(text.useCount(), before);

        text.reset();
        NOVA_CHECK_FALSE(text.valid());
        NOVA_CHECK_EQ(text.useCount(), 0u);
        NOVA_CHECK_TRUE(again.valid());        // dusra handle abhi bhi zinda
    }

    // ---- json + binary ----
    {
        AssetManager assets(dir);

        AssetHandle<Json> json = assets.loadJson("data.json");
        NOVA_CHECK_TRUE(json.valid());
        const Json parsed = json.get();
        NOVA_CHECK_STR_EQ(parsed["name"].asString(), "nova");
        NOVA_CHECK_EQ(parsed["level"].toInt(), 3);

        AssetHandle<std::vector<std::uint8_t>> raw = assets.loadBinary("raw.bin");
        NOVA_CHECK_TRUE(raw.valid());
        NOVA_CHECK_EQ(raw->size(), 4u);
        NOVA_CHECK_EQ((*raw)[0], 1);
        NOVA_CHECK_EQ((*raw)[3], 250);
        NOVA_CHECK_EQ(assets.count(), 2u);
    }

    // ---- missing file -> invalid handle + error ----
    {
        AssetManager assets(dir);
        AssetHandle<std::string> missing = assets.loadText("nope.txt");
        NOVA_CHECK_FALSE(missing.valid());
        NOVA_CHECK_FALSE(missing.error().empty());
        NOVA_CHECK_FALSE(assets.lastError().empty());
    }

    // ---- manifest: naam -> path ----
    {
        AssetManager assets(dir);
        NOVA_CHECK_TRUE(assets.loadManifest(FileSystem::join(dir, "manifest.json")));
        NOVA_CHECK_TRUE(assets.hasName("greeting"));
        NOVA_CHECK_TRUE(assets.hasName("level"));
        NOVA_CHECK_EQ(assets.manifestNames().size(), 2u);
        NOVA_CHECK_STR_EQ(assets.resolve("greeting"), FileSystem::join(dir, "hello.txt"));
        NOVA_CHECK_STR_EQ(assets.resolve("other.txt"), FileSystem::join(dir, "other.txt"));

        AssetHandle<std::string> greeting = assets.loadText("greeting");
        AssetHandle<std::string> text = assets.loadText("hello.txt");
        NOVA_CHECK_TRUE(greeting.valid());
        NOVA_CHECK_STR_EQ(greeting.get(), "hello nova");
        NOVA_CHECK_TRUE(greeting == text);            // wahi file -> wahi cache entry

        AssetHandle<Json> level = assets.loadJson("level");
        NOVA_CHECK_TRUE(level.valid());
        const Json levelJson = level.get();
        NOVA_CHECK_EQ(levelJson["level"].toInt(), 3);

        // galat manifest
        FileSystem::writeAll(FileSystem::join(dir, "bad.json"), "not json");
        AssetManager broken(dir);
        NOVA_CHECK_FALSE(broken.loadManifest(FileSystem::join(dir, "bad.json")));
        NOVA_CHECK_FALSE(broken.lastError().empty());
        NOVA_CHECK_FALSE(broken.loadManifest(FileSystem::join(dir, "missing.json")));
    }

    // ---- hot reload ----
    {
        AssetManager assets(dir);
        assets.setHotReload(true);
        NOVA_CHECK_TRUE(assets.hotReload());

        AssetHandle<std::string> text = assets.loadText("hello.txt");
        NOVA_CHECK_TRUE(text.valid());
        NOVA_CHECK_STR_EQ(text.get(), "hello nova");
        AssetHandle<std::string> missing = assets.loadText("nope.txt");   // fail hua
        NOVA_CHECK_FALSE(missing.valid());

        NOVA_CHECK_EQ(assets.reloadChanged(), 0);      // kuch nahi badla

        FileSystem::writeAll(FileSystem::join(dir, "hello.txt"), "hello again (longer)");
        NOVA_CHECK_EQ(assets.reloadChanged(), 1);      // sirf hello.txt
        NOVA_CHECK_STR_EQ(text.get(), "hello again (longer)");   // purana handle naya data
        NOVA_CHECK_EQ(assets.reloadChanged(), 0);

        // file wapas purani
        FileSystem::writeAll(FileSystem::join(dir, "hello.txt"), "hello nova");
        NOVA_CHECK_EQ(assets.reloadChanged(), 1);
        NOVA_CHECK_STR_EQ(text.get(), "hello nova");
    }

    // ---- unload / clear ----
    {
        AssetManager assets(dir);
        AssetHandle<std::string> text = assets.loadText("hello.txt");
        assets.loadJson("data.json");
        NOVA_CHECK_EQ(assets.count(), 2u);

        assets.unload("hello.txt");
        NOVA_CHECK_EQ(assets.count(), 1u);
        NOVA_CHECK_TRUE(text.valid());                  // purana handle abhi bhi zinda

        assets.clear();
        NOVA_CHECK_EQ(assets.count(), 0u);
        NOVA_CHECK_TRUE(assets.loaded().empty());
    }

    // ---- apna loader (custom type) ----
    {
        struct Sprite {
            int width = 0;
            int height = 0;
        };

        AssetManager assets(dir);
        assets.setLoader<Sprite>([](const std::string& path, Sprite& out, std::string& error) {
            const std::string content = FileSystem::readAll(path);
            if (content.empty()) {
                error = "empty sprite";
                return false;
            }
            out.width = static_cast<int>(content.size());
            out.height = 1;
            return true;
        });

        FileSystem::writeAll(FileSystem::join(dir, "hero.sprite"), "xxxx");
        AssetHandle<Sprite> sprite = assets.load<Sprite>("hero.sprite");
        NOVA_CHECK_TRUE(sprite.valid());
        NOVA_CHECK_EQ(sprite->width, 4);
        NOVA_CHECK_EQ(sprite->height, 1);

        // bina loader wala type -> invalid handle
        AssetHandle<int> unsupported = assets.load<int>("hello.txt");
        NOVA_CHECK_FALSE(unsupported.valid());
        NOVA_CHECK_FALSE(unsupported.error().empty());
    }

    FileSystem::removeAll(dir);

NOVA_TEST_END()
