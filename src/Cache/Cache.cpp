#include <nova/Cache/Cache.hpp>

#include <nova/Cache/FileCache.hpp>
#include <nova/Cache/MemoryCache.hpp>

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

    for (const auto& tag : tags) {
        Json index = Json::array();
        Json existing;
        std::int64_t existingExpires = 0;
        if (driver_->fetch(tagKey(tag), existing, existingExpires) && existing.isArray()) {
            index = existing;
        }

        bool present = false;
        for (const auto& item : index.getArray()) {
            if (item.isString() && item.asString() == key) present = true;
        }
        if (!present) {
            index.pushBack(Json(key));
            driver_->store(tagKey(tag), index, 0);
        }
    }
}

bool Cache::add(const std::string& key, const Json& value, int ttlSeconds)
{
    if (has(key)) return false;
    put(key, value, ttlSeconds);
    return true;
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
    return value.toInt();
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
    Json index;
    std::int64_t expiresAt = 0;
    if (driver_->fetch(indexKey, index, expiresAt) && index.isArray()) {
        for (const auto& item : index.getArray()) {
            if (item.isString()) driver_->remove(item.asString());
        }
    }
    driver_->remove(indexKey);
}

long long Cache::increment(const std::string& key, long long by)
{
    Json value;
    std::int64_t expiresAt = 0;
    long long current = 0;
    if (driver_->fetch(key, value, expiresAt) && value.isNumber()) current = value.toLong();

    const long long next = current + by;
    driver_->store(key, Json(next), expiresAt);   // TTL wahi rehta hai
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
