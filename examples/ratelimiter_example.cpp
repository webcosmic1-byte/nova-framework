// ============================================================
//  nova::RateLimiter — chhota example (Cache ke upar)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_ratelimiter_example
// ============================================================

#include <nova/RateLimiter.hpp>

#include <iostream>

int main()
{
    nova::RateLimiter limiter;   // apna memory cache

    // 60 second me 3 baar allowed
    for (int i = 1; i <= 5; ++i) {
        const nova::RateLimitResult r = limiter.attempt("login:1.2.3.4", 3, 60);
        std::cout << "attempt " << i << ": " << (r.allowed ? "allowed" : "blocked")
                  << " (remaining " << r.remaining << ")";
        if (!r.allowed) std::cout << " retry after " << r.retryAfter << "s";
        std::cout << "\n";
    }

    std::cout << "attempts   : " << limiter.attempts("login:1.2.3.4") << "\n";
    std::cout << "availableIn: " << limiter.availableIn("login:1.2.3.4") << "s\n";

    limiter.clear("login:1.2.3.4");
    std::cout << "after clear: " << limiter.attempts("login:1.2.3.4") << "\n";

    return 0;
}
