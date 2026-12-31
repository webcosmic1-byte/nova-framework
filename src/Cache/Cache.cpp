#include <nova/Cache/Cache.hpp>

#include <nova/Cache/FileCache.hpp>
#include <nova/Cache/MemoryCache.hpp>

#include <chrono>
#include <limits>

namespace nova {

std::int64_t Cache::nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

Cache::Cache() : driver_(std::make_shared<MemoryCache>()) {}

Cache::Cache(std::shared_ptr<CacheDriver> driver)
    : driver_(driver ? std::move(driver) : std::make_shared<MemoryCache>())
{
}

Cache Cache::memory()
{
    return Cache(std::make_shared<MemoryCache>());
}

Cache Cache::file(const std::string& directory)
{
    return Cache(std::make_shared<FileCache>(directory));
}

std::string Cache::tagKey(const std::string& tag)
{
    return "__tag:" + tag;
}

void Cache::put(const std::string& key, const Json& value, int ttlSeconds,
                const std::vector<std::string>& tags)
{
    const std::int64_t expiresAt = ttlSeconds > 0 ? nowSeconds() + ttlSeconds : 0;
    driver_->store(key, value, expiresAt);

    // poora tag-index update critical section me (fetch -> prune -> store)
    std::lock_guard<std::mutex> tagLock(*tagMutex_);
    for (const auto& tag : tags) {
        Json index = Json::array();
        Json existing;
        std::int64_t existingExpires = 0;
        if (driver_->fetch(tagKey(tag), existing, existingExpires) && existing.isArray()) {
            index = existing;
        }

        // Index ko forever (expiresAt = 0) rakhne se expire hui keys hamesha
        // ke liye usme padi rehti thin. Ab: jo key cache me nahi hai use
        // nikaal do, aur index ka TTL = uske andar ke sabse bade TTL.
        Json pruned = Json::array();
        bool anyForever = false;
        std::int64_t maxExpires = 0;
        bool present = false;
        for (const auto& item : index.getArray()) {
            if (!item.isString()) continue;
            const std::string member = item.asString();
            Json memberValue;
            std::int64_t memberExpires = 0;
            if (!driver_->fetch(member, memberValue, memberExpires)) continue;   // gaya/expire ho gaya
            if (member == key) present = true;
            if (memberExpires == 0) anyForever = true;
            else if (memberExpires > maxExpires) maxExpires = memberExpires;
            pruned.pushBack(item);
        }
        if (!present) pruned.pushBack(Json(key));
        if (expiresAt == 0) anyForever = true;
        else if (expiresAt > maxExpires) maxExpires = expiresAt;
        driver_->store(tagKey(tag), pruned, anyForever ? 0 : maxExpires);
    }
}

bool Cache::add(const std::string& key, const Json& value, int ttlSeconds)
{
    // atomic: check aur store ek hi operation (pehle has() + put() race thi)
    const std::int64_t expiresAt = ttlSeconds > 0 ? nowSeconds() + ttlSeconds : 0;
    return driver_->storeIfAbsent(key, value, expiresAt);
}

Json Cache::get(const std::string& key, const Json& defaultValue)
{
    Json value;
    std::int64_t expiresAt = 0;
    if (!driver_->fetch(key, value, expiresAt)) return defaultValue;
    return value;
}

std::string Cache::getString(const std::string& key, const std::string& defaultValue)
{
    Json value;
    std::int64_t expiresAt = 0;
    if (!driver_->fetch(key, value, expiresAt) || !value.isString()) return defaultValue;
    return value.asString();
}

int Cache::getInt(const std::string& key, int defaultValue)
{
    Json value;
    std::int64_t expiresAt = 0;
    if (!driver_->fetch(key, value, expiresAt) || !value.isNumber()) return defaultValue;
    try {
        return value.toInt();
    } catch (...) {
        // out-of-range / wrong type: getter se exception nahi nikalni chahiye
        try {
            const long long wide = value.toLong();
            if (wide > static_cast<long long>(std::numeric_limits<int>::max()))
                return std::numeric_limits<int>::max();
            if (wide < static_cast<long long>(std::numeric_limits<int>::min()))
                return std::numeric_limits<int>::min();
            return static_cast<int>(wide);
        } catch (...) {
            return defaultValue;
        }
    }
}

bool Cache::has(const std::string& key)
{
    Json value;
    std::int64_t expiresAt = 0;
    return driver_->fetch(key, value, expiresAt);
}

int Cache::ttl(const std::string& key)
{
    Json value;
    std::int64_t expiresAt = 0;
    if (!driver_->fetch(key, value, expiresAt)) return -1;
    if (expiresAt == 0) return 0;   // kabhi expire nahi hoga
    const std::int64_t left = expiresAt - nowSeconds();
    return left > 0 ? static_cast<int>(left) : 0;
}

bool Cache::forget(const std::string& key)
{
    return driver_->remove(key);
}

Json Cache::pull(const std::string& key, const Json& defaultValue)
{
    const Json value = get(key, defaultValue);
    driver_->remove(key);
    return value;
}

void Cache::flush()
{
    driver_->clear();
}

void Cache::flushTag(const std::string& tag)
{
    const std::string indexKey = tagKey(tag);
    // index padhne-se-hatane tak lock, warna concurrent put() ke saath race
    std::lock_guard<std::mutex> tagLock(*tagMutex_);
    Json index;
    std::int64_t expiresAt = 0;
    if (driver_->fetch(indexKey, index, expiresAt) && index.isArray()) {
        for (const auto& item : index.getArray()) {
            if (item.isString()) driver_->remove(item.asString());
        }
    }
    driver_->remove(indexKey);
}

long long Cache::increment(const std::string& key, long long by, int ttlSeconds)
{
    if (by == 1) {
        // atomic (driver ke mutex ke andar) + nayi key ko TTL deta hai
        long long next = 0;
        driver_->incrementIfBelow(key, std::numeric_limits<long long>::max(), ttlSeconds, next);
        return next;
    }

    Json value;
    std::int64_t expiresAt = 0;
    long long current = 0;
    const bool found = driver_->fetch(key, value, expiresAt);
    if (found && value.isNumber()) current = value.toLong();

    const long long next = current + by;
    // Pehle `expiresAt` (0 = forever) ko hi likh deta tha, isliye expire hui key
    // hamesha ke liye zinda ho jaati thi. Ab: mili thi to TTL wahi, nahi mili
    // to ttlSeconds (0 = forever).
    const std::int64_t nextExpires =
        found ? expiresAt : (ttlSeconds > 0 ? nowSeconds() + ttlSeconds : 0);
    driver_->store(key, Json(next), nextExpires);
    return next;
}

long long Cache::decrement(const std::string& key, long long by)
{
    return increment(key, -by);
}

std::vector<std::string> Cache::keys()
{
    return driver_->keys();
}

std::size_t Cache::count()
{
    return driver_->keys().size();
}

} // namespace nova
