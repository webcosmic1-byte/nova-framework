#include <nova/RateLimiter.hpp>

#include <algorithm>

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
    if (!cache_.has(k)) {
        cache_.put(k, Json(1), safeDecay(decaySeconds));
        return 1;
    }
    // increment TTL ko wahi rakhta hai (window reset nahi hota)
    return static_cast<int>(cache_.increment(k));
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

    if (tooManyAttempts(key, maxAttempts)) {
        result.allowed = false;
        result.remaining = 0;
        result.retryAfter = std::max(1, availableIn(key));
        return result;
    }

    const int count = hit(key, decaySeconds);
    result.allowed = true;
    result.remaining = std::max(0, maxAttempts - count);
    result.retryAfter = 0;
    return result;
}

} // namespace nova
