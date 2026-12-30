// ============================================================
//  nova::SaveManager — implementation
// ============================================================

#include <nova/Game/SaveGame.hpp>

#include <algorithm>
#include <ctime>
#include <stdexcept>

#include <nova/File/FileSystem.hpp>

namespace nova {

namespace {

const char kMagic[8] = {'N', 'O', 'V', 'A', 'S', 'A', 'V', 'E'};

std::uint32_t crc32(const std::uint8_t* data, std::size_t size)
{
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

std::int64_t nowSeconds()
{
    return static_cast<std::int64_t>(std::time(nullptr));
}

// ---- little-endian binary helpers ----

void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
}

void appendI64(std::vector<std::uint8_t>& out, std::int64_t value)
{
    const std::uint64_t bits = static_cast<std::uint64_t>(value);
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<std::uint8_t>((bits >> (i * 8)) & 0xFFu));
    }
}

void appendString(std::vector<std::uint8_t>& out, const std::string& text)
{
    appendU32(out, static_cast<std::uint32_t>(text.size()));
    out.insert(out.end(), text.begin(), text.end());
}

bool readU32(const std::vector<std::uint8_t>& in, std::size_t& pos, std::uint32_t& out)
{
    if (pos + 4 > in.size()) { return false; }
    out = static_cast<std::uint32_t>(in[pos])
        | (static_cast<std::uint32_t>(in[pos + 1]) << 8)
        | (static_cast<std::uint32_t>(in[pos + 2]) << 16)
        | (static_cast<std::uint32_t>(in[pos + 3]) << 24);
    pos += 4;
    return true;
}

bool readI64(const std::vector<std::uint8_t>& in, std::size_t& pos, std::int64_t& out)
{
    if (pos + 8 > in.size()) { return false; }
    std::uint64_t bits = 0;
    for (int i = 0; i < 8; ++i) {
        bits |= static_cast<std::uint64_t>(in[pos + static_cast<std::size_t>(i)]) << (i * 8);
    }
    pos += 8;
    out = static_cast<std::int64_t>(bits);
    return true;
}

bool readString(const std::vector<std::uint8_t>& in, std::size_t& pos, std::string& out)
{
    std::uint32_t length = 0;
    if (!readU32(in, pos, length)) { return false; }
    if (pos + length > in.size()) { return false; }
    out.assign(in.begin() + static_cast<std::ptrdiff_t>(pos),
               in.begin() + static_cast<std::ptrdiff_t>(pos + length));
    pos += length;
    return true;
}

bool endsWith(const std::string& text, const std::string& suffix)
{
    return text.size() >= suffix.size()
        && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

} // namespace

// ============================================================
//  SaveManager
// ============================================================

SaveManager::SaveManager(const std::string& directory, const std::string& prefix)
    : directory_(directory), prefix_(prefix)
{
}

void SaveManager::setDirectory(const std::string& directory) { directory_ = directory; }

void SaveManager::setPrefix(const std::string& prefix)
{
    if (!prefix.empty()) { prefix_ = prefix; }
}

void SaveManager::setGameVersion(const std::string& version) { gameVersion_ = version; }

bool SaveManager::validSlot(const std::string& slot) const
{
    if (slot.empty() || slot.size() > 64) { return false; }
    for (char c : slot) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                     || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) { return false; }
    }
    return true;
}

std::string SaveManager::pathFor(const std::string& slot) const
{
    return FileSystem::join(directory_, prefix_ + "_" + slot + ".json");
}

std::string SaveManager::binaryPathFor(const std::string& slot) const
{
    return FileSystem::join(directory_, prefix_ + "_" + slot + ".sav");
}

std::uint32_t SaveManager::checksum(const std::string& data)
{
    return crc32(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
}

std::uint32_t SaveManager::checksum(const std::vector<std::uint8_t>& bytes)
{
    return crc32(bytes.data(), bytes.size());
}

bool SaveManager::saveJson(const std::string& slot, const Json& data, const std::string& label)
{
    if (!validSlot(slot)) {
        lastError_ = "invalid slot name (only A-Z, a-z, 0-9, _ and - allowed): " + slot;
        return false;
    }

    const std::string payload = data.dump();
    const std::int64_t timestamp = nowSeconds();

    Json envelope = Json::object();
    envelope["format"] = Json(kFormatVersion);
    envelope["slot"] = Json(slot);
    envelope["label"] = Json(label);
    envelope["gameVersion"] = Json(gameVersion_);
    envelope["timestamp"] = Json(static_cast<long long>(timestamp));
    envelope["checksum"] = Json(static_cast<unsigned long long>(checksum(payload)));
    // payload ka exact text bhi rakh lo — checksum isi string par verify hota hai,
    // isliye load karte waqt dumper ke canonical hone par depend nahi karna padta
    envelope["payload"] = Json(payload);
    envelope["data"] = data;

    try {
        FileSystem::createDirectories(directory_);
        FileSystem::writeAll(pathFor(slot), envelope.dump(2));
        // ek slot ya JSON ya binary — purani doosri file hata do
        const std::string other = binaryPathFor(slot);
        if (FileSystem::exists(other)) { FileSystem::remove(other); }
    } catch (const std::exception& e) {
        lastError_ = e.what();
        return false;
    }
    return true;
}

bool SaveManager::saveBinary(const std::string& slot, const std::vector<std::uint8_t>& bytes,
                             const std::string& label)
{
    if (!validSlot(slot)) {
        lastError_ = "invalid slot name (only A-Z, a-z, 0-9, _ and - allowed): " + slot;
        return false;
    }

    std::vector<std::uint8_t> out;
    out.insert(out.end(), kMagic, kMagic + sizeof(kMagic));
    appendU32(out, static_cast<std::uint32_t>(kFormatVersion));
    appendU32(out, checksum(bytes));
    appendI64(out, nowSeconds());
    appendString(out, slot);
    appendString(out, label);
    appendString(out, gameVersion_);
    appendU32(out, static_cast<std::uint32_t>(bytes.size()));
    out.insert(out.end(), bytes.begin(), bytes.end());

    try {
        FileSystem::createDirectories(directory_);
        FileSystem::writeBytes(binaryPathFor(slot), out);
        const std::string other = pathFor(slot);
        if (FileSystem::exists(other)) { FileSystem::remove(other); }
    } catch (const std::exception& e) {
        lastError_ = e.what();
        return false;
    }
    return true;
}

bool SaveManager::readJsonFile(const std::string& path, SaveInfo& info, Json& data) const
{
    std::string text;
    try {
        text = FileSystem::readAll(path);
    } catch (const std::exception&) {
        return false;
    }

    Json envelope;
    try {
        envelope = Json::parse(text);
    } catch (const std::exception&) {
        return false;
    }
    if (!envelope.isObject() || !envelope.contains("format") || !envelope.contains("data")
        || !envelope.contains("checksum")) {
        return false;
    }

    info = SaveInfo();
    info.binary = false;
    info.formatVersion = envelope["format"].toInt();
    info.slot = envelope.contains("slot") ? envelope["slot"].asString() : std::string();
    info.label = envelope.contains("label") ? envelope["label"].asString() : std::string();
    info.gameVersion = envelope.contains("gameVersion") ? envelope["gameVersion"].asString() : std::string();
    info.timestamp = envelope.contains("timestamp")
                         ? static_cast<std::int64_t>(envelope["timestamp"].toDouble())
                         : 0;
    info.checksum = static_cast<std::uint32_t>(envelope["checksum"].toDouble());

    // naya format: payload ka exact string — checksum usi par (data.dump() dobara
    // karke compare karne se number formatting/key order badalne par galat
    // "corrupt save" aa jaata tha)
    if (envelope.contains("payload") && envelope["payload"].isString()) {
        const std::string payload = envelope["payload"].asString();
        info.size = payload.size();
        if (checksum(payload) != info.checksum) { return false; }   // file me ched-chaad
        Json parsed;
        try {
            parsed = Json::parse(payload);
        } catch (const std::exception&) {
            return false;
        }
        // "data" bhi payload se match karna chahiye (koi usme ched-chaad na kare)
        if (envelope.contains("data") && envelope["data"].dump() != parsed.dump()) {
            return false;
        }
        data = parsed;
        return true;
    }

    // purani file (payload field nahi) — waise hi verify karo
    data = envelope["data"];
    const std::string payload = data.dump();
    info.size = payload.size();

    if (checksum(payload) != info.checksum) { return false; }   // file me ched-chaad
    return true;
}

bool SaveManager::readBinaryFile(const std::string& path, SaveInfo& info,
                                 std::vector<std::uint8_t>& bytes) const
{
    std::vector<std::uint8_t> raw;
    try {
        raw = FileSystem::readBytes(path);
    } catch (const std::exception&) {
        return false;
    }

    if (raw.size() < sizeof(kMagic) || !std::equal(kMagic, kMagic + sizeof(kMagic), raw.begin())) {
        return false;
    }

    std::size_t pos = sizeof(kMagic);
    std::uint32_t format = 0;
    std::uint32_t storedChecksum = 0;
    std::int64_t timestamp = 0;
    std::string slot;
    std::string label;
    std::string version;
    std::uint32_t payloadSize = 0;

    if (!readU32(raw, pos, format) || !readU32(raw, pos, storedChecksum)
        || !readI64(raw, pos, timestamp) || !readString(raw, pos, slot)
        || !readString(raw, pos, label) || !readString(raw, pos, version)
        || !readU32(raw, pos, payloadSize)) {
        return false;
    }
    if (pos + payloadSize > raw.size()) { return false; }

    bytes.assign(raw.begin() + static_cast<std::ptrdiff_t>(pos),
                 raw.begin() + static_cast<std::ptrdiff_t>(pos + payloadSize));
    if (checksum(bytes) != storedChecksum) { return false; }

    info = SaveInfo();
    info.binary = true;
    info.formatVersion = static_cast<int>(format);
    info.slot = slot;
    info.label = label;
    info.gameVersion = version;
    info.timestamp = timestamp;
    info.checksum = storedChecksum;
    info.size = bytes.size();
    return true;
}

bool SaveManager::loadJson(const std::string& slot, Json& out)
{
    if (!validSlot(slot)) {
        lastError_ = "invalid slot name: " + slot;
        return false;
    }
    const std::string path = pathFor(slot);
    if (!FileSystem::exists(path)) {
        lastError_ = "save not found: " + slot;
        return false;
    }

    SaveInfo info;
    Json data;
    if (!readJsonFile(path, info, data)) {
        lastError_ = "corrupt save (checksum mismatch or bad format): " + slot;
        return false;
    }
    if (info.formatVersion != kFormatVersion) {
        lastError_ = "unsupported save format version: " + std::to_string(info.formatVersion);
        return false;
    }

    out = data;
    return true;
}

bool SaveManager::loadBinary(const std::string& slot, std::vector<std::uint8_t>& out)
{
    if (!validSlot(slot)) {
        lastError_ = "invalid slot name: " + slot;
        return false;
    }
    const std::string path = binaryPathFor(slot);
    if (!FileSystem::exists(path)) {
        lastError_ = "save not found: " + slot;
        return false;
    }

    SaveInfo info;
    std::vector<std::uint8_t> bytes;
    if (!readBinaryFile(path, info, bytes)) {
        lastError_ = "corrupt save (checksum mismatch or bad format): " + slot;
        return false;
    }
    if (info.formatVersion != kFormatVersion) {
        lastError_ = "unsupported save format version: " + std::to_string(info.formatVersion);
        return false;
    }

    out = bytes;
    return true;
}

bool SaveManager::exists(const std::string& slot) const
{
    if (!validSlot(slot)) { return false; }
    return FileSystem::exists(pathFor(slot)) || FileSystem::exists(binaryPathFor(slot));
}

bool SaveManager::remove(const std::string& slot)
{
    if (!validSlot(slot)) {
        lastError_ = "invalid slot name: " + slot;
        return false;
    }
    bool removed = false;
    try {
        const std::string jsonPath = pathFor(slot);
        if (FileSystem::exists(jsonPath)) {
            FileSystem::remove(jsonPath);
            removed = true;
        }
        const std::string binPath = binaryPathFor(slot);
        if (FileSystem::exists(binPath)) {
            FileSystem::remove(binPath);
            removed = true;
        }
    } catch (const std::exception& e) {
        lastError_ = e.what();
        return false;
    }
    return removed;
}

int SaveManager::clear()
{
    int removed = 0;
    try {
        if (!FileSystem::isDirectory(directory_)) { return 0; }
        const std::string jsonStart = prefix_ + "_";
        for (const std::string& path : FileSystem::listFiles(directory_)) {
            const std::string name = FileSystem::fileName(path);
            if (name.compare(0, jsonStart.size(), jsonStart) != 0) { continue; }
            if (!endsWith(name, ".json") && !endsWith(name, ".sav")) { continue; }
            FileSystem::remove(path);
            ++removed;
        }
    } catch (const std::exception& e) {
        lastError_ = e.what();
    }
    return removed;
}

bool SaveManager::info(const std::string& slot, SaveInfo& out) const
{
    if (!validSlot(slot)) { return false; }

    const std::string jsonPath = pathFor(slot);
    if (FileSystem::exists(jsonPath)) {
        Json data;
        if (readJsonFile(jsonPath, out, data)) { return true; }
    }
    const std::string binPath = binaryPathFor(slot);
    if (FileSystem::exists(binPath)) {
        std::vector<std::uint8_t> bytes;
        if (readBinaryFile(binPath, out, bytes)) { return true; }
    }
    return false;
}

std::vector<SaveInfo> SaveManager::list() const
{
    std::vector<SaveInfo> saves;
    try {
        if (!FileSystem::isDirectory(directory_)) { return saves; }

        const std::string start = prefix_ + "_";
        for (const std::string& path : FileSystem::listFiles(directory_)) {
            const std::string name = FileSystem::fileName(path);
            if (name.compare(0, start.size(), start) != 0) { continue; }

            SaveInfo entry;
            if (endsWith(name, ".json")) {
                Json data;
                if (!readJsonFile(path, entry, data)) { continue; }
                if (entry.slot.empty()) {
                    entry.slot = name.substr(start.size(), name.size() - start.size() - 5);
                }
            } else if (endsWith(name, ".sav")) {
                std::vector<std::uint8_t> bytes;
                if (!readBinaryFile(path, entry, bytes)) { continue; }
                if (entry.slot.empty()) {
                    entry.slot = name.substr(start.size(), name.size() - start.size() - 4);
                }
            } else {
                continue;
            }
            saves.push_back(entry);
        }
    } catch (const std::exception&) {
        return saves;
    }

    std::sort(saves.begin(), saves.end(), [](const SaveInfo& a, const SaveInfo& b) {
        if (a.timestamp != b.timestamp) { return a.timestamp > b.timestamp; }   // naya pehle
        return a.slot < b.slot;
    });
    return saves;
}

} // namespace nova
