// ============================================================
//  nova::Game save game — chhota example (SaveManager)
//  JSON + binary saves, slots, checksum
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_save_example
// ============================================================

#include <nova/Game.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>

#include <iostream>
#include <string>

int main()
{
    const std::string dir = nova::TempFile::uniquePath("nova-saves-demo");
    nova::FileSystem::createDirectories(dir);

    nova::SaveManager saves(dir, "save");
    saves.setGameVersion("0.2.2");

    // ---- JSON save ----
    nova::Json state = nova::Json::object();
    state["level"] = 3;
    state["coins"] = 250;
    state["name"] = "hero";

    std::cout << "Save slot1    : " << (saves.saveJson("slot1", state, "Chapter 2") ? "ok" : "fail") << "\n";
    std::cout << "Save slot2    : " << (saves.saveJson("slot2", state, "Chapter 3") ? "ok" : "fail") << "\n";

    nova::Json loaded;
    if (saves.loadJson("slot1", loaded)) {
        std::cout << "Loaded slot1  : level=" << loaded["level"].toInt()
                  << " coins=" << loaded["coins"].toInt()
                  << " name=" << loaded["name"].asString() << "\n";
    }

    // ---- slot info ----
    nova::SaveInfo info;
    if (saves.info("slot1", info)) {
        std::cout << "Info          : slot=" << info.slot << " label=" << info.label
                  << " version=" << info.gameVersion << " size=" << info.size
                  << " checksum=" << info.checksum << "\n";
    }

    // ---- binary save ----
    const std::vector<std::uint8_t> bytes = {1, 2, 3, 250, 0, 99};
    std::cout << "Save quick    : " << (saves.saveBinary("quick", bytes, "Quick save") ? "ok" : "fail") << "\n";

    std::vector<std::uint8_t> raw;
    if (saves.loadBinary("quick", raw)) {
        std::cout << "Loaded quick  : " << raw.size() << " bytes, checksum="
                  << nova::SaveManager::checksum(raw) << "\n";
    }

    // ---- saare slots ----
    std::cout << "Slots         : ";
    for (const nova::SaveInfo& entry : saves.list()) {
        std::cout << entry.slot << "(" << (entry.binary ? "bin" : "json") << ") ";
    }
    std::cout << "\n";

    // ---- tamper check: file me data badal do ----
    const std::string path = saves.pathFor("slot1");
    nova::Json envelope = nova::Json::parse(nova::FileSystem::readAll(path));
    envelope["data"]["coins"] = 999999;
    nova::FileSystem::writeAll(path, envelope.dump(2));
    nova::Json tampered;
    std::cout << "Tampered load : " << (saves.loadJson("slot1", tampered) ? "loaded (bad!)" : "rejected")
              << " — " << saves.lastError() << "\n";

    // ---- remove / clear ----
    std::cout << "Remove slot2  : " << (saves.remove("slot2") ? "ok" : "fail") << "\n";
    std::cout << "Clear         : " << saves.clear() << " files\n";
    std::cout << "Exists slot1  : " << (saves.exists("slot1") ? "yes" : "no") << "\n";

    nova::FileSystem::removeAll(dir);
    return 0;
}
