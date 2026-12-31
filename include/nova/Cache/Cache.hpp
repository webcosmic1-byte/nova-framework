#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Cache/CacheDriver.hpp>
#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Cache — Laravel jaisa cache (memory ya file driver)
//
//  Usage:
//      nova::Cache cache;                          // memory (RAM)
//      nova::Cache cache = nova::Cache::file("cache");   // disk
//
//      cache.put("name", nova::Json("Nova"), 60);  // 60s TTL (0 = forever)
//      cache.get("name").asString();               // "Nova"
//      cache.has("name");                          // true
//      cache.forget("name");
//
//      cache.remember("price", 300, [] { return nova::Json(42); });  // cache miss par chalao
//      cache.increment("hits");                    // 1, 2, 3 ...
//      cache.pull("name");                         // get + forget
//      cache.add("once", nova::Json(1), 60);       // sirf agar pehle se na ho
//
//      // tags
//      cache.put("user:1", nova::Json(1), 60, {"users"});
//      cache.flushTag("users");                    // us tag ke saare keys saaf
//
//  Value Json hai (string, number, object, array, bool).
//  TTL seconds me hai; expire hone par entry miss ho jaati hai.
// ============================================================
class Cache {
public:
    Cache();                                              // memory driver
    explicit Cache(std::shared_ptr<CacheDriver> driver);

    static Cache memory();
    static Cache file(const std::string& directory);

    // ---- basic ----
    void put(const std::string& key, const Json& value, int ttlSeconds = 0,
             const std::vector<std::string>& tags = {});
    bool add(const std::string& key, const Json& value, int ttlSeconds = 0);   // false = pehle se hai
    Json get(const std::string& key, const Json& defaultValue = Json());
    std::string getString(const std::string& key, const std::string& defaultValue = "");
    int getInt(const std::string& key, int defaultValue = 0);
    bool has(const std::string& key);
    int ttl(const std::string& key);   // bache hue seconds (-1 = key nahi hai, 0 = forever)

    // ---- hatana ----
    bool forget(const std::string& key);
    Json pull(const std::string& key, const Json& defaultValue = Json());   // get + forget
    void flush();                                                           // sab saaf
    void flushTag(const std::string& tag);                                  // us tag ke keys saaf

    // ---- counters ----
    // ttlSeconds sirf NAYI key par lagta hai; purani key ka TTL wahi rehta hai
    // (0 = forever). Pehle expire hui key naye TTL ke saath dobara banti hai.
    long long increment(const std::string& key, long long by = 1, int ttlSeconds = 0);
    long long decrement(const std::string& key, long long by = 1);

    // ---- info ----
    std::vector<std::string> keys();
    std::size_t count();
    std::string driverName() const { return driver_ ? driver_->name() : std::string(); }
    CacheDriver& driver() { return *driver_; }

    // ---- remember: miss par fn chalao, value cache me daal do ----
    template <typename Fn>
    Json remember(const std::string& key, int ttlSeconds, Fn fn)
    {
        Json existing;
        std::int64_t expiresAt = 0;
        if (driver_->fetch(key, existing, expiresAt)) return existing;

        Json value = fn();
        const std::int64_t newExpires = ttlSeconds > 0 ? nowSeconds() + ttlSeconds : 0;
        // atomic: dusra thread isi beech likh de to uski value hi jeetegi
        if (driver_->storeIfAbsent(key, value, newExpires)) return value;
        if (driver_->fetch(key, existing, expiresAt)) return existing;
        return value;
    }

private:
    static std::string tagKey(const std::string& tag);
    static std::int64_t nowSeconds();

    std::shared_ptr<CacheDriver> driver_;
    // tag index read-modify-write hai (fetch -> edit -> store). Bina lock ke
    // do thread ek hi tag par put() karein to ek index entry gum ho jati thi
    // aur flushTag() us key ko kabhi nahi hatata tha. shared_ptr isliye ki
    // Cache copyable rahe (RateLimiter Cache by value leta hai).
    std::shared_ptr<std::mutex> tagMutex_ = std::make_shared<std::mutex>();
};

} // namespace nova
