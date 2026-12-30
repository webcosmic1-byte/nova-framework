#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Cache/CacheDriver.hpp>

namespace nova {

// ============================================================
//  nova::MemoryCache — RAM cache (process ke andar)
//
//  Usage:
//      nova::MemoryCache mem;
//      mem.store("a", nova::Json(1), 0);
//      nova::Json v; std::int64_t exp = 0;
//      mem.fetch("a", v, exp);      // true, v = 1
// ============================================================
class MemoryCache : public CacheDriver {
public:
    MemoryCache() = default;

    bool fetch(const std::string& key, Json& value, std::int64_t& expiresAt) override;
    void store(const std::string& key, const Json& value, std::int64_t expiresAt) override;
    bool remove(const std::string& key) override;
    void clear() override;
    std::vector<std::string> keys() override;
    std::string name() const override { return "memory"; }

    // atomic: poora read-modify-write mutex_ ke andar
    bool storeIfAbsent(const std::string& key, const Json& value, std::int64_t expiresAt) override;
    bool incrementIfBelow(const std::string& key, long long limit, int decaySeconds,
                          long long& newValue) override;

    std::size_t size() const;

private:
    struct Entry {
        Json value;
        std::int64_t expiresAt = 0;
    };

    mutable std::mutex mutex_;
    std::map<std::string, Entry> entries_;
};

} // namespace nova
