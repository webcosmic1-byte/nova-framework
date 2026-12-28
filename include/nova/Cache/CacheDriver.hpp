#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::CacheDriver — cache ka storage interface
//
//  MemoryCache (RAM) aur FileCache (disk) isko implement karte hain.
//  expiresAt = epoch seconds; 0 = kabhi expire nahi hota.
//  fetch() expired entry ko miss (false) batata hai.
// ============================================================
class CacheDriver {
public:
    virtual ~CacheDriver() = default;

    // mila to true + value + expiresAt; nahi mila / expire ho gaya to false
    virtual bool fetch(const std::string& key, Json& value, std::int64_t& expiresAt) = 0;

    // value rakho (expiresAt = 0 -> forever)
    virtual void store(const std::string& key, const Json& value, std::int64_t expiresAt) = 0;

    // true = kuch delete hua
    virtual bool remove(const std::string& key) = 0;

    // sab saaf
    virtual void clear() = 0;

    // abhi maujood keys
    virtual std::vector<std::string> keys() = 0;

    // "memory" / "file"
    virtual std::string name() const = 0;
};

} // namespace nova
