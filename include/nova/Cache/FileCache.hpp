#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Cache/CacheDriver.hpp>

namespace nova {

// ============================================================
//  nova::FileCache — disk cache (ek file per key)
//
//  Usage:
//      nova::FileCache disk("cache_dir");     // folder na ho to ban jaata hai
//      disk.store("a", nova::Json("hello"), 0);
//      nova::Json v; std::int64_t exp = 0;
//      disk.fetch("a", v, exp);               // true, v = "hello"
//
//  File ka naam = sha256(key) + ".json"  (key me / ya .. ho to bhi safe)
//  File ke andar: {"key": "...", "expires": 0, "value": ...}
// ============================================================
class FileCache : public CacheDriver {
public:
    explicit FileCache(std::string directory);

    bool fetch(const std::string& key, Json& value, std::int64_t& expiresAt) override;
    void store(const std::string& key, const Json& value, std::int64_t expiresAt) override;
    bool remove(const std::string& key) override;
    void clear() override;
    std::vector<std::string> keys() override;
    std::string name() const override { return "file"; }

    // atomic (mutex ke andar), default fallback se better
    bool storeIfAbsent(const std::string& key, const Json& value, std::int64_t expiresAt) override;
    bool incrementIfBelow(const std::string& key, long long limit, int decaySeconds,
                          long long& newValue) override;

    const std::string& directory() const noexcept { return directory_; }

private:
    std::string pathFor(const std::string& key) const;

    // mutex ke andar chalne wale (locking nahi karte) helpers
    bool fetchLocked(const std::string& key, Json& value, std::int64_t& expiresAt);
    void storeLocked(const std::string& key, const Json& value, std::int64_t expiresAt);

    std::string directory_;
    mutable std::mutex mutex_;
};

} // namespace nova
