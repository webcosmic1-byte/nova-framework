#include <nova/RateLimiter.hpp>

#include <algorithm>
#include <limits>

namespace nova {

namespace {

int safeDecay(int decaySeconds)
{
    return decaySeconds > 0 ? decaySeconds : 60;
}

} // namespace

std::string RateLimiter::storageKey(const std::string& key)
{
    return "rl:" + key;
}

int RateLimiter::hit(const std::string& key, int decaySeconds)
{
    const std::string k = storageKey(key);
    // Atomic: has() + put() / increment() alag-alag the, isliye parallel
    // requests ek hi count par ruk jaati thin. Ab driver ke andar ek hi
    // critical section me counter badhta hai (nayi key ko TTL bhi milta hai).
    long long next = 0;
    cache_.driver().incrementIfBelow(k, std::numeric_limits<long long>::max(),
                                     safeDecay(decaySeconds), next);
    return static_cast<int>(next);
}

int RateLimiter::attempts(const std::string& key)
{
    return cache_.getInt(storageKey(key), 0);
}

bool RateLimiter::tooManyAttempts(const std::string& key, int maxAttempts)
{
    if (maxAttempts <= 0) return true;
    return attempts(key) >= maxAttempts;
}

int RateLimiter::remaining(const std::string& key, int maxAttempts)
{
    const int left = maxAttempts - attempts(key);
    return left > 0 ? left : 0;
}

int RateLimiter::availableIn(const std::string& key)
{
    return cache_.ttl(storageKey(key));   // -1 = key nahi hai, 0 = forever
}

void RateLimiter::clear(const std::string& key)
{
    cache_.forget(storageKey(key));
}

RateLimitResult RateLimiter::attempt(const std::string& key, int maxAttempts, int decaySeconds)
{
    RateLimitResult result;
    result.limit = maxAttempts;

    if (maxAttempts <= 0) {
        result.allowed = false;
        result.remaining = 0;
        result.retryAfter = 1;
        return result;
    }

    // Allow/deny ka faisla atomic increment ke result se hota hai (pehle
    // tooManyAttempts() aur hit() do alag calls thi — beech me race).
    long long count = 0;
    const bool allowed = cache_.driver().incrementIfBelow(storageKey(key), maxAttempts,
                                                          safeDecay(decaySeconds), count);
    if (!allowed) {
        result.allowed = false;
        result.remaining = 0;
        result.retryAfter = std::max(1, availableIn(key));
        return result;
    }

    result.allowed = true;
    result.remaining = std::max(0, maxAttempts - static_cast<int>(count));
    result.retryAfter = 0;
    return result;
}

} // namespace nova
