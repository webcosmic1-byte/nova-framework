// ============================================================
//  nova::SaveManager self-check — JSON + binary saves, slots, checksum
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>

#include <cstdint>
#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::SaveManager")

    const std::string dir = TempFile::uniquePath("nova-saves");
    FileSystem::createDirectories(dir);

    // ---- checksum (CRC32 ka standard test vector) ----
    {
        NOVA_CHECK_EQ(SaveManager::checksum(std::string("123456789")), 0xCBF43926u);
        NOVA_CHECK_EQ(SaveManager::checksum(std::string("")), 0u);
        NOVA_CHECK_EQ(SaveManager::checksum(std::string("nova")),
                      SaveManager::checksum(std::string("nova")));
        NOVA_CHECK_NE(SaveManager::checksum(std::string("nova")),
                      SaveManager::checksum(std::string("novb")));
    }

    // ---- JSON save / load ----
    {
        SaveManager saves(dir);
        saves.setGameVersion("0.2.2");
        NOVA_CHECK_STR_EQ(saves.gameVersion(), "0.2.2");

        Json state = Json::object();
        state["level"] = 3;
        state["coins"] = 250;
        state["name"] = "hero";

        NOVA_CHECK_TRUE(saves.saveJson("slot1", state, "Chapter 2"));
        NOVA_CHECK_TRUE(saves.exists("slot1"));

        Json loaded;
        NOVA_CHECK_TRUE(saves.loadJson("slot1", loaded));
        NOVA_CHECK_EQ(loaded["level"].toInt(), 3);
        NOVA_CHECK_EQ(loaded["coins"].toInt(), 250);
        NOVA_CHECK_STR_EQ(loaded["name"].asString(), "hero");

        SaveInfo info;
        NOVA_CHECK_TRUE(saves.info("slot1", info));
        NOVA_CHECK_STR_EQ(info.slot, "slot1");
        NOVA_CHECK_STR_EQ(info.label, "Chapter 2");
        NOVA_CHECK_STR_EQ(info.gameVersion, "0.2.2");
        NOVA_CHECK_EQ(info.formatVersion, 1);
        NOVA_CHECK_TRUE(info.timestamp > 0);
        NOVA_CHECK_TRUE(info.size > 0);
        NOVA_CHECK_FALSE(info.binary);
        NOVA_CHECK_EQ(info.checksum, SaveManager::checksum(state.dump()));

        // file me checksum + label likhe hain
        const std::string text = FileSystem::readAll(saves.pathFor("slot1"));
        NOVA_CHECK_TRUE(text.find("checksum") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("Chapter 2") != std::string::npos);

        // overwrite
        Json next = Json::object();
        next["level"] = 4;
        NOVA_CHECK_TRUE(saves.saveJson("slot1", next));
        NOVA_CHECK_TRUE(saves.loadJson("slot1", loaded));
        NOVA_CHECK_EQ(loaded["level"].toInt(), 4);
        NOVA_CHECK_FALSE(loaded.contains("coins"));
    }

    // ---- file me ched-chaad -> checksum mismatch ----
    {
        SaveManager saves(dir);
        Json state = Json::object();
        state["level"] = 3;
        NOVA_CHECK_TRUE(saves.saveJson("tamper", state));

        Json envelope = Json::parse(FileSystem::readAll(saves.pathFor("tamper")));
        envelope["data"]["level"] = 9;          // data badal diya, checksum wahi purana
        FileSystem::writeAll(saves.pathFor("tamper"), envelope.dump(2));

        Json loaded;
        NOVA_CHECK_FALSE(saves.loadJson("tamper", loaded));
        NOVA_CHECK_FALSE(saves.lastError().empty());

        SaveInfo info;
        NOVA_CHECK_FALSE(saves.info("tamper", info));

        // bilkul galat file
        FileSystem::writeAll(saves.pathFor("garbage"), "not json at all");
        NOVA_CHECK_FALSE(saves.loadJson("garbage", loaded));
    }

    // ---- galat slot naam ----
    {
        SaveManager saves(dir);
        Json state = Json::object();
        NOVA_CHECK_FALSE(saves.saveJson("../evil", state));
        NOVA_CHECK_FALSE(saves.lastError().empty());
        NOVA_CHECK_FALSE(saves.saveJson("", state));
        NOVA_CHECK_FALSE(saves.saveJson("bad slot", state));     // space allowed nahi
        NOVA_CHECK_FALSE(saves.exists("../evil"));
        NOVA_CHECK_FALSE(saves.remove("../evil"));
        NOVA_CHECK_TRUE(saves.saveJson("slot-2_ok", state));     // - aur _ chalte hain
    }

    // ---- binary save / load ----
    {
        SaveManager saves(dir);
        const std::vector<std::uint8_t> bytes = {1, 2, 3, 250, 0, 99};
        NOVA_CHECK_TRUE(saves.saveBinary("quick", bytes, "Quick save"));
        NOVA_CHECK_TRUE(saves.exists("quick"));

        std::vector<std::uint8_t> loaded;
        NOVA_CHECK_TRUE(saves.loadBinary("quick", loaded));
        NOVA_CHECK_EQ(loaded.size(), bytes.size());
        bool same = loaded.size() == bytes.size();
        for (std::size_t i = 0; same && i < bytes.size(); ++i) {
            if (loaded[i] != bytes[i]) { same = false; }
        }
        NOVA_CHECK_TRUE(same);

        SaveInfo info;
        NOVA_CHECK_TRUE(saves.info("quick", info));
        NOVA_CHECK_TRUE(info.binary);
        NOVA_CHECK_STR_EQ(info.slot, "quick");
        NOVA_CHECK_STR_EQ(info.label, "Quick save");
        NOVA_CHECK_EQ(info.size, bytes.size());
        NOVA_CHECK_EQ(info.checksum, SaveManager::checksum(bytes));

        // ek byte ulta -> checksum mismatch
        std::vector<std::uint8_t> raw = FileSystem::readBytes(saves.binaryPathFor("quick"));
        raw[raw.size() - 1] ^= 0xFF;
        FileSystem::writeBytes(saves.binaryPathFor("quick"), raw);
        std::vector<std::uint8_t> broken;
        NOVA_CHECK_FALSE(saves.loadBinary("quick", broken));
        NOVA_CHECK_FALSE(saves.lastError().empty());

        // galat file binary ki jagah
        FileSystem::writeAll(saves.binaryPathFor("junk"), "not a save");
        NOVA_CHECK_FALSE(saves.loadBinary("junk", broken));
    }

    // ---- ek slot = ya JSON ya binary ----
    {
        SaveManager saves(dir);
        Json state = Json::object();
        state["a"] = 1;

        NOVA_CHECK_TRUE(saves.saveBinary("both", std::vector<std::uint8_t>{1, 2}));
        NOVA_CHECK_FALSE(saves.loadJson("both", state));     // json file nahi hai
        NOVA_CHECK_TRUE(saves.exists("both"));

        NOVA_CHECK_TRUE(saves.saveJson("both", state));
        std::vector<std::uint8_t> bytes;
        NOVA_CHECK_FALSE(saves.loadBinary("both", bytes));   // binary hat gaya
        Json loaded;
        NOVA_CHECK_TRUE(saves.loadJson("both", loaded));
        NOVA_CHECK_EQ(loaded["a"].toInt(), 1);
    }

    // ---- list / remove / clear ----
    {
        SaveManager saves(dir);
        const std::vector<SaveInfo> all = saves.list();
        NOVA_CHECK_TRUE(all.size() >= 3u);

        bool hasSlot1 = false;
        bool hasBoth = false;
        for (const SaveInfo& entry : all) {
            if (entry.slot == "slot1") { hasSlot1 = true; }
            // "quick" ka .sav upar jaan-boojh kar corrupt kiya gaya hai, isliye
            // list() usse nahi dikhata — "both" (JSON) ko dekhte hain
            if (entry.slot == "both") { hasBoth = true; }
        }
        NOVA_CHECK_TRUE(hasSlot1);
        NOVA_CHECK_TRUE(hasBoth);

        NOVA_CHECK_TRUE(saves.remove("slot1"));
        NOVA_CHECK_FALSE(saves.exists("slot1"));
        NOVA_CHECK_FALSE(saves.remove("slot1"));

        const int removed = saves.clear();
        NOVA_CHECK_TRUE(removed > 0);
        NOVA_CHECK_TRUE(saves.list().empty());
        NOVA_CHECK_FALSE(saves.exists("quick"));
    }

    // ---- missing slot ----
    {
        SaveManager saves(dir);
        Json out;
        NOVA_CHECK_FALSE(saves.loadJson("nope", out));
        NOVA_CHECK_FALSE(saves.lastError().empty());

        std::vector<std::uint8_t> bytes;
        NOVA_CHECK_FALSE(saves.loadBinary("nope", bytes));

        SaveInfo info;
        NOVA_CHECK_FALSE(saves.info("nope", info));
    }

    // ---- directory na ho to crash na ho ----
    {
        SaveManager saves(FileSystem::join(dir, "does-not-exist"));
        NOVA_CHECK_TRUE(saves.list().empty());
        NOVA_CHECK_EQ(saves.clear(), 0);
    }

    FileSystem::removeAll(dir);

NOVA_TEST_END()
