// ============================================================
//  nova::AssetManager — implementation
// ============================================================

#include <nova/Game/Assets.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>

#include <nova/File/FileSystem.hpp>

namespace nova {

// ============================================================
//  file stamp helpers (hot reload)
// ============================================================

std::int64_t fileModifiedTime(const std::string& path)
{
    std::error_code ec;
    const auto time = std::filesystem::last_write_time(path, ec);
    if (ec) { return 0; }
    return static_cast<std::int64_t>(time.time_since_epoch().count());
}

std::uintmax_t fileSize(const std::string& path)
{
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(path, ec);
    return ec ? 0 : size;
}

namespace {

bool readWholeFile(const std::string& path, std::string& out, std::string& error)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        error = "cannot open file: " + path;
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    if (stream.bad()) {
        error = "read failed: " + path;
        return false;
    }
    return true;
}

bool loadTextFile(const std::string& path, std::string& out, std::string& error)
{
    return readWholeFile(path, out, error);
}

bool loadJsonFile(const std::string& path, Json& out, std::string& error)
{
    std::string text;
    if (!readWholeFile(path, text, error)) { return false; }
    try {
        out = Json::parse(text);
    } catch (const std::exception& e) {
        error = std::string("json parse error: ") + e.what();
        return false;
    }
    return true;
}

bool loadBinaryFile(const std::string& path, std::vector<std::uint8_t>& out, std::string& error)
{
    std::string text;
    if (!readWholeFile(path, text, error)) { return false; }
    out.assign(text.begin(), text.end());
    return true;
}

} // namespace

// ============================================================
//  AssetManager
// ============================================================

AssetManager::AssetManager(const std::string& root) : root_(root)
{
    setLoader<std::string>(loadTextFile);
    setLoader<Json>(loadJsonFile);
    setLoader<std::vector<std::uint8_t>>(loadBinaryFile);
}

void AssetManager::setRoot(const std::string& root) { root_ = root; }

void AssetManager::setManifestEntry(const std::string& name, const std::string& path)
{
    for (auto& entry : manifest_) {
        if (entry.first == name) {
            entry.second = path;
            return;
        }
    }
    manifest_.emplace_back(name, path);
}

bool AssetManager::hasName(const std::string& name) const
{
    for (const auto& entry : manifest_) {
        if (entry.first == name) { return true; }
    }
    return false;
}

std::vector<std::string> AssetManager::manifestNames() const
{
    std::vector<std::string> names;
    names.reserve(manifest_.size());
    for (const auto& entry : manifest_) { names.push_back(entry.first); }
    return names;
}

std::string AssetManager::resolve(const std::string& name) const
{
    std::string path = name;
    for (const auto& entry : manifest_) {
        if (entry.first == name) {
            path = entry.second;
            break;
        }
    }

    if (path.empty()) { return path; }
    if (FileSystem::isAbsolutePath(path)) { return path; }
    if (root_.empty() || root_ == ".") { return path; }
    return FileSystem::join(root_, path);
}

bool AssetManager::loadManifest(const std::string& manifestPath)
{
    std::string path = manifestPath;
    if (!FileSystem::exists(path)) {
        const std::string underRoot = resolve(manifestPath);
        if (FileSystem::exists(underRoot)) { path = underRoot; }
    }

    std::string text;
    std::string error;
    if (!readWholeFile(path, text, error)) {
        lastError_ = error;
        return false;
    }

    Json json;
    try {
        json = Json::parse(text);
    } catch (const std::exception& e) {
        lastError_ = std::string("manifest json error: ") + e.what();
        return false;
    }

    if (!json.isObject()) {
        lastError_ = "manifest must be a JSON object (name -> path)";
        return false;
    }

    for (const auto& item : json.items()) {
        if (item.second.isString()) {
            setManifestEntry(item.first, item.second.asString());
        }
    }
    return true;
}

AssetHandle<std::string> AssetManager::loadText(const std::string& name)
{
    return load<std::string>(name);
}

AssetHandle<Json> AssetManager::loadJson(const std::string& name)
{
    return load<Json>(name);
}

AssetHandle<std::vector<std::uint8_t>> AssetManager::loadBinary(const std::string& name)
{
    return load<std::vector<std::uint8_t>>(name);
}

int AssetManager::reloadChanged()
{
    // hot reload off hai to flag ko izzat do — kuch bhi reload nahi karte
    if (!hotReload_) { return 0; }

    int changed = 0;
    for (auto& perType : cache_) {
        for (auto& entry : perType.second) {
            if (entry.second->reloadIfChanged()) { ++changed; }
        }
    }
    return changed;
}

void AssetManager::unload(const std::string& name)
{
    const std::string path = resolve(name);
    for (auto& perType : cache_) {
        perType.second.erase(path);
    }
}

void AssetManager::clear()
{
    cache_.clear();
    lastError_.clear();
}

std::size_t AssetManager::count() const
{
    std::size_t total = 0;
    for (const auto& perType : cache_) { total += perType.second.size(); }
    return total;
}

std::vector<std::string> AssetManager::loaded() const
{
    std::vector<std::string> paths;
    for (const auto& perType : cache_) {
        for (const auto& entry : perType.second) { paths.push_back(entry.first); }
    }
    return paths;
}

} // namespace nova
