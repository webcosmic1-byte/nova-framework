#pragma once

#include <chrono>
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

    // ------------------------------------------------------------
    //  atomic operations
    //
    //  Ye do operations check-then-act race ko khatam karte hain.
    //  Default implementation fetch/store ke through hai (purane custom
    //  drivers bhi chalte rahenge); MemoryCache/FileCache inhe apne
    //  mutex ke andar override karte hain.
    // ------------------------------------------------------------

    // key pehle se na ho (ya expire ho gayi ho) to hi value rakho.
    // true = rakha gaya (yaani key pehle se nahi thi), false = pehle se hai.
    virtual bool storeIfAbsent(const std::string& key, const Json& value, std::int64_t expiresAt)
    {
        Json existing;
        std::int64_t existingExpires = 0;
        if (fetch(key, existing, existingExpires)) return false;
        store(key, value, expiresAt);
        return true;
    }

    // counter ek se badhao, lekin sirf jab wo limit se neeche ho.
    // Naya key: count 1, TTL = decaySeconds (0 = forever).
    // Purani key: TTL wahi rehta hai (window reset nahi hota).
    // true = badha (newValue me naya count); false = limit par pahunch gaya.
    virtual bool incrementIfBelow(const std::string& key, long long limit, int decaySeconds,
                                  long long& newValue)
    {
        Json value;
        std::int64_t expiresAt = 0;
        long long current = 0;
        const bool found = fetch(key, value, expiresAt);
        if (found && value.isNumber()) current = value.toLong();
        if (found && current >= limit) {
            newValue = current;
            return false;
        }
        newValue = current + 1;
        std::int64_t nextExpires = expiresAt;
        if (!found) {
            if (decaySeconds > 0) {
                nextExpires = std::chrono::duration_cast<std::chrono::seconds>(
                                      std::chrono::system_clock::now().time_since_epoch())
                                      .count() +
                              decaySeconds;
            } else {
                nextExpires = 0;   // forever
            }
        }
        store(key, Json(newValue), nextExpires);
        return true;
    }
};

} // namespace nova
