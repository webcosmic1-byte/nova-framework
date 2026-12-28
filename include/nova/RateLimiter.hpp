#pragma once

#include <string>

#include <nova/Cache/Cache.hpp>

namespace nova {

// ============================================================
//  nova::RateLimiter — per-key (IP / user) rate limit, Cache ke upar
//
//  Usage:
//      nova::Cache cache;                       // ya Cache::file("cache")
//      nova::RateLimiter limiter(cache);
//
//      // 60 second me 5 baar allowed
//      nova::RateLimitResult r = limiter.attempt("login:1.2.3.4", 5, 60);
//      if (!r.allowed) {
//          // 429, Retry-After: r.retryAfter
//      }
//
//      limiter.attempts("login:1.2.3.4");       // ab tak kitni baar
//      limiter.remaining("login:1.2.3.4", 5);   // kitni baar aur bacha
//      limiter.availableIn("login:1.2.3.4");    // window reset hone me seconds
//      limiter.tooManyAttempts("login:1.2.3.4", 5);
//      limiter.clear("login:1.2.3.4");          // limit reset
//
//  Fixed window: pehla hit par window shuru, decaySeconds ke baad poora reset.
//  Key ke aage "rl:" lagta hai, isliye aapke normal cache keys se takrata nahi.
// ============================================================

struct RateLimitResult {
    bool allowed = true;
    int limit = 0;        // maxAttempts
    int remaining = 0;    // kitni baar aur allowed
    int retryAfter = 0;   // seconds (blocked hone par > 0)
};

class RateLimiter {
public:
    RateLimiter() = default;                          // apna memory cache
    explicit RateLimiter(Cache cache) : cache_(std::move(cache)) {}

    // ek attempt: allowed ho to count badhta hai, warna retryAfter batata hai
    RateLimitResult attempt(const std::string& key, int maxAttempts, int decaySeconds = 60);

    bool tooManyAttempts(const std::string& key, int maxAttempts);
    int hit(const std::string& key, int decaySeconds = 60);   // count badhao, naya count
    int attempts(const std::string& key);
    int remaining(const std::string& key, int maxAttempts);
    int availableIn(const std::string& key);                  // seconds (-1 = key nahi hai)
    void clear(const std::string& key);

    Cache& cache() { return cache_; }

private:
    static std::string storageKey(const std::string& key);

    Cache cache_;
};

} // namespace nova
