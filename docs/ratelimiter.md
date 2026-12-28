# Rate limiter

Header: `#include <nova/RateLimiter.hpp>`

`nova::RateLimiter` — per-key (IP / user) rate limit, `nova::Cache` ke upar.
Fixed window: pehla hit par window shuru, `decaySeconds` ke baad poora reset.

```cpp
#include <nova/RateLimiter.hpp>

nova::Cache cache;                          // ya nova::Cache::file("cache")
nova::RateLimiter limiter(cache);

nova::RateLimitResult r = limiter.attempt("login:1.2.3.4", 5, 60);   // 60s me 5 baar
if (!r.allowed) {
    // 429, Retry-After: r.retryAfter
}
```

## Result

| Field | Matlab |
|---|---|
| `allowed` | is attempt ki ijazat hai? |
| `limit` | `maxAttempts` |
| `remaining` | kitni baar aur allowed |
| `retryAfter` | seconds (blocked hone par > 0) |

## Methods

| Method | Kya karta hai |
|---|---|
| `attempt(key, maxAttempts, decaySeconds = 60)` | ek attempt; allowed ho to count badhta hai |
| `hit(key, decaySeconds = 60)` | count badhao, naya count wapas |
| `attempts(key)` | ab tak kitne attempts |
| `remaining(key, maxAttempts)` | kitne aur bache |
| `tooManyAttempts(key, maxAttempts)` | limit paar ho gayi? |
| `availableIn(key)` | window reset hone me seconds (`-1` = key nahi hai) |
| `clear(key)` | limit reset |
| `cache()` | andar wala `Cache&` |

Key ke aage `rl:` prefix lagta hai (`rl:login:1.2.3.4`), isliye aapke normal cache
keys se nahi takrata.

## HTTP middleware (Api)

```cpp
#include <nova/Api/Api.hpp>

router.post("/login", [](const nova::Http::Request&, nova::Http::Response& res) {
    res = nova::Api::ok({{"ok", true}});
}).middleware("throttle");   // ya router.use("throttle", Api::rateLimit(5, 60));

router.use("throttle", nova::Api::rateLimit(60, 60));   // 60 req/min per IP
```

- Limit paar hone par `429` JSON + `Retry-After` header
- Har response par `X-RateLimit-Limit` aur `X-RateLimit-Remaining`
- Key = `Request::remoteAddress()` (khali ho to `"global"`)
- `Api::rateLimit(max, decay, limiter)` me apna `std::shared_ptr<RateLimiter>` de sakte ho
  (warna ek shared internal limiter — memory cache — use hota hai)

```cpp
auto limiter = std::make_shared<nova::RateLimiter>(nova::Cache::file("cache"));
router.use("throttle", nova::Api::rateLimit(100, 60, limiter));
```

Example: `examples/ratelimiter_example.cpp`
