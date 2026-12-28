#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Game save game — SaveManager (JSON + binary, slots, checksum)
//
//  Usage:
//      nova::SaveManager saves("saves");              // folder
//      saves.setGameVersion("0.2.2");
//
//      // JSON save (poore khel ka state ek Json me)
//      nova::Json state = nova::Json::object();
//      state["level"] = 3;
//      state["coins"] = 250;
//      saves.saveJson("slot1", state, "Chapter 2");
//
//      nova::Json loaded;
//      if (saves.loadJson("slot1", loaded)) { loaded["level"].toInt(); }
//
//      // binary save (apna byte format)
//      saves.saveBinary("quick", bytes);
//      std::vector<std::uint8_t> raw;
//      saves.loadBinary("quick", raw);
//
//      // slots
//      saves.exists("slot1");
//      saves.list();                 // vector<SaveInfo> — slot, label, time, checksum
//      saves.info("slot1", info);
//      saves.remove("slot1");
//      saves.clear();
//
//  File: <dir>/<prefix>_<slot>.json  aur  <dir>/<prefix>_<slot>.sav
//  Har save me CRC32 checksum hota hai — file me kuch badla to load fail
//  hota hai ("checksum mismatch"). Slot naam me sirf [A-Za-z0-9_-] chalte hain.
// ============================================================

struct SaveInfo {
    std::string slot;
    std::string label;          // player ka diya naam ("Chapter 2")
    std::string gameVersion;    // kis version me save hua
    int formatVersion = 1;      // save format ka version
    std::int64_t timestamp = 0; // epoch seconds
    std::uint32_t checksum = 0; // payload ka CRC32
    std::size_t size = 0;       // payload kitne byte ka
    bool binary = false;        // binary save (.sav) hai ya JSON (.json)
};

class SaveManager {
public:
    static constexpr int kFormatVersion = 1;

    explicit SaveManager(const std::string& directory = "saves",
                         const std::string& prefix = "save");

    void setDirectory(const std::string& directory);
    const std::string& directory() const { return directory_; }

    void setPrefix(const std::string& prefix);
    const std::string& prefix() const { return prefix_; }

    void setGameVersion(const std::string& version);
    const std::string& gameVersion() const { return gameVersion_; }

    // ---- save ----
    bool saveJson(const std::string& slot, const Json& data, const std::string& label = "");
    bool saveBinary(const std::string& slot, const std::vector<std::uint8_t>& bytes,
                    const std::string& label = "");

    // ---- load ----
    bool loadJson(const std::string& slot, Json& out);
    bool loadBinary(const std::string& slot, std::vector<std::uint8_t>& out);

    // ---- slots ----
    bool exists(const std::string& slot) const;
    bool remove(const std::string& slot);
    int clear();                                    // kitne files hatae
    std::vector<SaveInfo> list() const;             // saare saves (timestamp order me)
    bool info(const std::string& slot, SaveInfo& out) const;

    std::string pathFor(const std::string& slot) const;        // JSON file
    std::string binaryPathFor(const std::string& slot) const;  // binary file

    // ---- checksum ----
    static std::uint32_t checksum(const std::string& data);
    static std::uint32_t checksum(const std::vector<std::uint8_t>& bytes);

    const std::string& lastError() const { return lastError_; }

private:
    bool validSlot(const std::string& slot) const;
    bool readJsonFile(const std::string& path, SaveInfo& info, Json& data) const;
    bool readBinaryFile(const std::string& path, SaveInfo& info, std::vector<std::uint8_t>& bytes) const;

    std::string directory_;
    std::string prefix_ = "save";
    std::string gameVersion_ = "1.0.0";
    std::string lastError_;
};

} // namespace nova
