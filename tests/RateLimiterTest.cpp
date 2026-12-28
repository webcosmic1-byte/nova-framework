// ============================================================
//  nova::RateLimiter self-check (Cache ke upar + Api middleware)
// ============================================================

#include <nova/Test.hpp>
#include <nova/Api/Api.hpp>
#include <nova/RateLimiter.hpp>
#include <nova/Thread.hpp>

#include <memory>
#include <string>

using namespace nova;
using namespace nova::Http;

NOVA_TEST_MAIN("nova::RateLimiter")

    // ---- attempt: allowed, remaining ghata ----
    {
        RateLimiter limiter;
        RateLimitResult r1 = limiter.attempt("login:1.2.3.4", 3, 60);
        NOVA_CHECK_TRUE(r1.allowed);
        NOVA_CHECK_EQ(r1.limit, 3);
        NOVA_CHECK_EQ(r1.remaining, 2);
        NOVA_CHECK_EQ(r1.retryAfter, 0);

        RateLimitResult r2 = limiter.attempt("login:1.2.3.4", 3, 60);
        NOVA_CHECK_TRUE(r2.allowed);
        NOVA_CHECK_EQ(r2.remaining, 1);

        RateLimitResult r3 = limiter.attempt("login:1.2.3.4", 3, 60);
        NOVA_CHECK_TRUE(r3.allowed);
        NOVA_CHECK_EQ(r3.remaining, 0);

        // chauthi baar block
        RateLimitResult r4 = limiter.attempt("login:1.2.3.4", 3, 60);
        NOVA_CHECK_FALSE(r4.allowed);
        NOVA_CHECK_EQ(r4.remaining, 0);
        NOVA_CHECK_GT(r4.retryAfter, 0);
    }

    // ---- alag keys alag count ----
    {
        RateLimiter limiter;
        limiter.attempt("a", 1, 60);
        NOVA_CHECK_FALSE(limiter.attempt("a", 1, 60).allowed);
        NOVA_CHECK_TRUE(limiter.attempt("b", 1, 60).allowed);
    }

    // ---- hit / attempts / remaining / tooManyAttempts ----
    {
        RateLimiter limiter;
        NOVA_CHECK_EQ(limiter.attempts("k"), 0);
        NOVA_CHECK_EQ(limiter.remaining("k", 5), 5);
        NOVA_CHECK_FALSE(limiter.tooManyAttempts("k", 5));

        NOVA_CHECK_EQ(limiter.hit("k", 60), 1);
        NOVA_CHECK_EQ(limiter.hit("k", 60), 2);
        NOVA_CHECK_EQ(limiter.attempts("k"), 2);
        NOVA_CHECK_EQ(limiter.remaining("k", 5), 3);

        limiter.hit("k", 60);
        limiter.hit("k", 60);
        limiter.hit("k", 60);
        NOVA_CHECK_TRUE(limiter.tooManyAttempts("k", 5));
        NOVA_CHECK_EQ(limiter.remaining("k", 5), 0);
    }

    // ---- availableIn: window ka bacha time ----
    {
        RateLimiter limiter;
        NOVA_CHECK_EQ(limiter.availableIn("nope"), -1);
        limiter.hit("k", 60);
        const int left = limiter.availableIn("k");
        NOVA_CHECK_GT(left, 0);
        NOVA_CHECK_LE(left, 60);
    }

    // ---- clear: limit reset ----
    {
        RateLimiter limiter;
        limiter.hit("k", 60);
        limiter.hit("k", 60);
        NOVA_CHECK_EQ(limiter.attempts("k"), 2);
        limiter.clear("k");
        NOVA_CHECK_EQ(limiter.attempts("k"), 0);
        NOVA_CHECK_TRUE(limiter.attempt("k", 1, 60).allowed);
    }

    // ---- window expire hone par phir allowed ----
    {
        RateLimiter limiter;
        NOVA_CHECK_TRUE(limiter.attempt("k", 1, 1).allowed);
        NOVA_CHECK_FALSE(limiter.attempt("k", 1, 1).allowed);
        Thread::sleepMillis(1100);
        NOVA_CHECK_TRUE(limiter.attempt("k", 1, 1).allowed);
    }

    // ---- apna cache pass karna (file driver) ----
    {
        Cache disk = Cache::memory();
        RateLimiter limiter(disk);
        limiter.hit("x", 60);
        NOVA_CHECK_EQ(limiter.attempts("x"), 1);
        // cache me "rl:" prefix ke saath pada hai
        NOVA_CHECK_TRUE(disk.has("rl:x"));
    }

    // ---- Api::rateLimit middleware ----
    {
        auto limiter = std::make_shared<RateLimiter>();
        const RouteMiddleware mw = Api::rateLimit(2, 60, limiter);

        Request req = Request::create("GET", "/api/x");
        req.setRemoteAddress("1.2.3.4");

        Response res1;
        NOVA_CHECK_TRUE(mw(req, res1));
        NOVA_CHECK_STR_EQ(res1.header("X-RateLimit-Limit"), "2");
        NOVA_CHECK_STR_EQ(res1.header("X-RateLimit-Remaining"), "1");

        Response res2;
        NOVA_CHECK_TRUE(mw(req, res2));
        NOVA_CHECK_STR_EQ(res2.header("X-RateLimit-Remaining"), "0");

        Response res3;
        NOVA_CHECK_FALSE(mw(req, res3));
        NOVA_CHECK_EQ(res3.status(), 429);
        NOVA_CHECK_TRUE(res3.header("Retry-After") != "");

        // doosre IP par alag limit
        Request other = Request::create("GET", "/api/x");
        other.setRemoteAddress("5.6.7.8");
        Response res4;
        NOVA_CHECK_TRUE(mw(other, res4));
    }

    // ---- middleware: default (shared) limiter bhi chalta hai ----
    {
        const RouteMiddleware mw = Api::rateLimit(1, 60);
        Request req = Request::create("GET", "/api/y");
        req.setRemoteAddress("9.9.9.9");

        Response res1;
        NOVA_CHECK_TRUE(mw(req, res1));

        Response res2;
        NOVA_CHECK_FALSE(mw(req, res2));
        NOVA_CHECK_EQ(res2.status(), 429);
    }

NOVA_TEST_END()
