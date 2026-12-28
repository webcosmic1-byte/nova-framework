#include <nova/Cache/FileCache.hpp>

#include <nova/Crypto/Sha256.hpp>
#include <nova/File/Directory.hpp>
#include <nova/File/FileSystem.hpp>

#include <chrono>

namespace nova {

namespace {

std::int64_t nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

} // namespace

FileCache::FileCache(std::string directory) : directory_(std::move(directory))
{
    if (!directory_.empty() && !FileSystem::exists(directory_)) {
        FileSystem::createDirectories(directory_);
    }
}

std::string FileCache::pathFor(const std::string& key) const
{
    // key me / ya .. ho to bhi file ka naam safe rehta hai
    return directory_ + "/" + Sha256::hex(key) + ".json";
}

bool FileCache::fetch(const std::string& key, Json& value, std::int64_t& expiresAt)
{
    const std::string path = pathFor(key);
    if (!FileSystem::exists(path)) return false;

    Json entry;
    try {
        entry = Json::parse(FileSystem::readAll(path));
    } catch (...) {
        FileSystem::remove(path);   // tooti hui file = miss
        return false;
    }
    if (!entry.isObject() || !entry.contains("value")) {
        FileSystem::remove(path);
        return false;
    }

    const std::int64_t expires = entry.contains("expires") && entry["expires"].isNumber()
                                         ? entry["expires"].toLong()
                                         : 0;
    if (expires != 0 && expires <= nowSeconds()) {
        FileSystem::remove(path);
        return false;
    }

    value = entry["value"];
    expiresAt = expires;
    return true;
}

void FileCache::store(const std::string& key, const Json& value, std::int64_t expiresAt)
{
    Json entry = Json::object();
    entry["key"] = Json(key);
    entry["expires"] = Json(static_cast<long long>(expiresAt));
    entry["value"] = value;
    FileSystem::writeAll(pathFor(key), entry.dump());
}

bool FileCache::remove(const std::string& key)
{
    const std::string path = pathFor(key);
    if (!FileSystem::exists(path)) return false;
    FileSystem::remove(path);
    return true;
}

void FileCache::clear()
{
    if (directory_.empty() || !FileSystem::exists(directory_)) return;
    Directory dir(directory_);
    for (const auto& file : dir.files()) {
        if (file.size() >= 5 && file.compare(file.size() - 5, 5, ".json") == 0) {
            FileSystem::remove(file);
        }
    }
}

std::vector<std::string> FileCache::keys()
{
    std::vector<std::string> out;
    if (directory_.empty() || !FileSystem::exists(directory_)) return out;

    Directory dir(directory_);
    for (const auto& file : dir.files()) {
        if (file.size() < 5 || file.compare(file.size() - 5, 5, ".json") != 0) continue;
        try {
            const Json entry = Json::parse(FileSystem::readAll(file));
            if (!entry.isObject() || !entry.contains("key") || !entry["key"].isString()) continue;
            const std::int64_t expires = entry.contains("expires") && entry["expires"].isNumber()
                                                 ? entry["expires"].toLong()
                                                 : 0;
            if (expires != 0 && expires <= nowSeconds()) continue;
            out.push_back(entry["key"].asString());
        } catch (...) {
            continue;
        }
    }
    return out;
}

} // namespace nova
