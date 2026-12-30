#include <nova/Cache/FileCache.hpp>

#include <nova/Crypto/Sha256.hpp>
#include <nova/File/Directory.hpp>
#include <nova/File/FileError.hpp>
#include <nova/File/FileSystem.hpp>

#include <atomic>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <string>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

namespace nova {

namespace {

// temp file ka unique naam (do writers ek doosre ki temp file na mitayein)
std::string uniqueSuffix()
{
    static std::atomic<unsigned long long> counter{0};
    return std::to_string(static_cast<unsigned long long>(counter.fetch_add(1)));
}

// Atomic replace: pehle temp file me poora likho, phir rename se target par.
// POSIX par rename() atomic hai; Windows par target pehle se ho to fail hota
// hai, isliye wahan remove + rename fallback.
void writeAtomic(const std::string& path, const std::string& text)
{
    const std::string tmp = path + ".tmp." + uniqueSuffix();
    FileSystem::writeAll(tmp, text);
#if defined(_WIN32)
    if (::MoveFileExA(tmp.c_str(), path.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        return;
    }
    const DWORD error = ::GetLastError();
    std::remove(tmp.c_str());
    throw FileIoError("nova::FileCache: atomic replace failed (Windows error "
                      + std::to_string(error) + "): " + path);
#else
    if (std::rename(tmp.c_str(), path.c_str()) == 0) return;
    const int firstError = errno;
    if (std::remove(path.c_str()) == 0 && std::rename(tmp.c_str(), path.c_str()) == 0) return;
    const int error = errno != 0 ? errno : firstError;
    std::remove(tmp.c_str());
    throw FileIoError("nova::FileCache: atomic replace failed (error "
                      + std::to_string(error) + "): " + path);
#endif
}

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
    std::lock_guard<std::mutex> lock(mutex_);
    return fetchLocked(key, value, expiresAt);
}

bool FileCache::fetchLocked(const std::string& key, Json& value, std::int64_t& expiresAt)
{
    const std::string path = pathFor(key);
    if (!FileSystem::exists(path)) return false;

    Json entry;
    try {
        entry = Json::parse(FileSystem::readAll(path));
    } catch (...) {
        // Pehle yahan file delete hoti thi: writer ki aadhi likhi file padh kar
        // reader usay mita deta tha. Ab sirf miss maano — store() atomic
        // rename se likhta hai, isliye delete ki zaroorat nahi.
        return false;
    }
    if (!entry.isObject() || !entry.contains("value")) return false;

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
    std::lock_guard<std::mutex> lock(mutex_);
    storeLocked(key, value, expiresAt);
}

void FileCache::storeLocked(const std::string& key, const Json& value, std::int64_t expiresAt)
{
    Json entry = Json::object();
    entry["key"] = Json(key);
    entry["expires"] = Json(static_cast<long long>(expiresAt));
    entry["value"] = value;
    writeAtomic(pathFor(key), entry.dump());
}

bool FileCache::storeIfAbsent(const std::string& key, const Json& value, std::int64_t expiresAt)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Json existing;
    std::int64_t existingExpires = 0;
    if (fetchLocked(key, existing, existingExpires)) return false;
    storeLocked(key, value, expiresAt);
    return true;
}

bool FileCache::incrementIfBelow(const std::string& key, long long limit, int decaySeconds,
                                 long long& newValue)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Json value;
    std::int64_t expiresAt = 0;
    long long current = 0;
    const bool found = fetchLocked(key, value, expiresAt);
    if (found && value.isNumber()) current = value.toLong();
    if (found && current >= limit) {
        newValue = current;
        return false;
    }
    newValue = current + 1;
    const std::int64_t nextExpires =
        found ? expiresAt : (decaySeconds > 0 ? nowSeconds() + decaySeconds : 0);
    storeLocked(key, Json(newValue), nextExpires);
    return true;
}

bool FileCache::remove(const std::string& key)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string path = pathFor(key);
    if (!FileSystem::exists(path)) return false;
    FileSystem::remove(path);
    return true;
}

void FileCache::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
