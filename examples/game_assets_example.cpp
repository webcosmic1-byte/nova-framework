// ============================================================
//  nova::Game assets — chhota example (AssetManager)
//  manifest, cache, ref count, custom loader, hot reload
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_assets_example
// ============================================================

#include <nova/Game.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>

#include <iostream>
#include <string>

struct Sprite {
    int width = 0;
    int height = 0;
};

int main()
{
    // ek temp folder me chhota asset set bana lo
    const std::string dir = nova::TempFile::uniquePath("nova-assets-demo");
    nova::FileSystem::createDirectories(dir);
    nova::FileSystem::writeAll(nova::FileSystem::join(dir, "hello.txt"), "hello nova");
    nova::FileSystem::writeAll(nova::FileSystem::join(dir, "level.json"), R"({"name": "level 1", "enemies": 3})");
    nova::FileSystem::writeAll(nova::FileSystem::join(dir, "manifest.json"),
                               R"({"greeting": "hello.txt", "level": "level.json"})");

    nova::AssetManager assets(dir);

    // ---- manifest ----
    std::cout << "Manifest      : " << (assets.loadManifest("manifest.json") ? "loaded" : "failed") << "\n";
    std::cout << "Names         : ";
    for (const std::string& name : assets.manifestNames()) { std::cout << name << " "; }
    std::cout << "\n";

    // ---- load + cache ----
    nova::AssetHandle<std::string> text = assets.loadText("greeting");
    nova::AssetHandle<std::string> same = assets.loadText("hello.txt");
    std::cout << "Text          : \"" << text.get() << "\"  same=" << (text == same ? "yes" : "no")
              << " useCount=" << text.useCount() << "\n";

    nova::AssetHandle<nova::Json> level = assets.loadJson("level");
    std::cout << "Json          : name=" << level->at("name").asString()
              << " enemies=" << level->at("enemies").toInt() << "\n";

    // ---- missing file ----
    nova::AssetHandle<std::string> missing = assets.loadText("nope.txt");
    std::cout << "Missing       : valid=" << (missing.valid() ? "yes" : "no")
              << " error=\"" << missing.error() << "\"\n";

    // ---- custom loader ----
    assets.setLoader<Sprite>([](const std::string& path, Sprite& out, std::string&) {
        out.width = static_cast<int>(nova::FileSystem::size(path));
        out.height = 1;
        return true;
    });
    nova::FileSystem::writeAll(nova::FileSystem::join(dir, "hero.sprite"), "xxxx");
    nova::AssetHandle<Sprite> sprite = assets.load<Sprite>("hero.sprite");
    std::cout << "Sprite        : " << sprite->width << "x" << sprite->height << "\n";

    // ---- hot reload ----
    assets.setHotReload(true);
    std::cout << "Reload (none) : " << assets.reloadChanged() << "\n";
    nova::FileSystem::writeAll(nova::FileSystem::join(dir, "hello.txt"), "hello again (longer)");
    std::cout << "Reload (1)    : " << assets.reloadChanged() << "\n";
    std::cout << "Text now      : \"" << text.get() << "\" (purana handle, naya data)\n";

    std::cout << "Assets loaded : " << assets.count() << "\n";
    assets.clear();
    std::cout << "After clear   : " << assets.count() << "\n";

    nova::FileSystem::removeAll(dir);
    return 0;
}
