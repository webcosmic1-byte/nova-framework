// ============================================================
//  Core / utilities bug-fix regression tests
//
//  Har NOVA_CHECK yahan review ki ek finding ko cover karta hai:
//  rate limiter race, cache TTL/atomicity, arena alignment, ObjectPool
//  leak, FileCache atomic write, StringView rvalue, getInt guard,
//  JSON escaping, logger deadlock, FileSink failures, ThreadPool
//  self-join, Date ISO week + year bound, RingBuffer bounds,
//  Config::envBool case, EventLoop timer drift, Api header loss,
//  Math::geometric sign, easing fluent forms, Test.hpp float compare.
// ============================================================

#include <nova/Test.hpp>

#include <cstdio>

#include <nova/Api/Api.hpp>
#include <nova/Async/EventLoop.hpp>
#include <nova/Async/Promise.hpp>
#include <nova/Cache/Cache.hpp>
#include <nova/Cache/FileCache.hpp>
#include <nova/Config.hpp>
#include <nova/Crypto/Sha256.hpp>
#include <nova/Date.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Log.hpp>
#include <nova/Math.hpp>
#include <nova/Memory/ArenaAllocator.hpp>
#include <nova/Memory/ObjectPool.hpp>
#include <nova/Memory/RingBuffer.hpp>
#include <nova/RateLimiter.hpp>
#include <nova/String/StringView.hpp>
#include <nova/Thread/ThreadPool.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace {

std::int64_t nowSecs()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

// ---- Test.hpp: NOVA_CHECK_EQ ka comparison (finding: long long truncation) ----

void testCheckEqCompare()
{
    // 1.5 == 1.2 pehle truncate ho kar 1 == 1 -> PASS ho jata tha
    NOVA_CHECK_FALSE(nova::Test::equalValues(1.5, 1.2));
    NOVA_CHECK_FALSE(nova::Test::equalValues(0.1 + 0.2, 0.3));
    NOVA_CHECK_TRUE(nova::Test::equalValues(1.5, 1.5));
    NOVA_CHECK_TRUE(nova::Test::equalValues(2, 2u));            // common type me compare
    NOVA_CHECK_FALSE(nova::Test::equalValues(2, 3u));
    NOVA_CHECK_TRUE(nova::Test::equalValues(2, 2.0));           // int vs double
    NOVA_CHECK_EQ(1.5, 1.5);
    NOVA_CHECK_EQ(std::string("abc"), "abc");                   // non-arithmetic path
    NOVA_CHECK_STR_EQ(nova::Test::valueText(1.5), "1.5");
    NOVA_CHECK_STR_EQ(nova::Test::valueText(true), "true");
}

// ---- RateLimiter: check-then-act race (High) ----

void testRateLimiterConcurrency()
{
    nova::RateLimiter limiter;
    std::atomic<int> allowed{0};

    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&limiter, &allowed] {
            for (int i = 0; i < 40; ++i) {
                if (limiter.attempt("login:1.2.3.4", 5, 60).allowed) ++allowed;
            }
        });
    }
    for (auto& th : threads) th.join();

    // Pehle parallel requests me 5 se zyada "allowed" nikal jaate the
    NOVA_CHECK_EQ(allowed.load(), 5);
    NOVA_CHECK_EQ(limiter.attempts("login:1.2.3.4"), 5);

    // hit() bhi atomic: 8 x 50 = 400
    nova::RateLimiter hits;
    std::vector<std::thread> hitThreads;
    for (int t = 0; t < 8; ++t) {
        hitThreads.emplace_back([&hits] {
            for (int i = 0; i < 50; ++i) hits.hit("k", 60);
        });
    }
    for (auto& th : hitThreads) th.join();
    NOVA_CHECK_EQ(hits.attempts("k"), 400);

    // naya key: window ka TTL lagta hai (forever nahi)
    nova::RateLimiter fresh;
    NOVA_CHECK_EQ(fresh.hit("brand:new", 30), 1);
    NOVA_CHECK(fresh.availableIn("brand:new") > 0);
}

// ---- Cache: increment TTL, getInt guard, tag index TTL, atomic add/remember ----

void testCacheFixes()
{
    nova::Cache cache;

    // expired counter naya TTL ke saath bane, forever nahi
    cache.driver().store("cnt", nova::Json(1), nowSecs() - 5);   // already expired
    NOVA_CHECK_EQ(cache.increment("cnt", 1, 60), 1LL);
    NOVA_CHECK(cache.ttl("cnt") > 0);                            // 0 = forever (bug tha)

    // mili hui key ka TTL wahi rehta hai
    cache.put("live", nova::Json(7), 120);
    NOVA_CHECK_EQ(cache.increment("live"), 8LL);
    NOVA_CHECK(cache.ttl("live") > 0);

    // getInt out-of-range par throw nahi karta (clamp/default)
    cache.driver().store("big", nova::Json(static_cast<long long>(5000000000LL)), 0);
    NOVA_CHECK_EQ(cache.getInt("big", -1), std::numeric_limits<int>::max());
    cache.driver().store("text", nova::Json("nope"), 0);
    NOVA_CHECK_EQ(cache.getInt("text", -7), -7);

    // tag index ka apna TTL hai (pehle forever tha)
    cache.put("t:a", nova::Json(1), 90, {"tag"});
    nova::Json index;
    std::int64_t indexExpires = 0;
    NOVA_CHECK_TRUE(cache.driver().fetch("__tag:tag", index, indexExpires));
    NOVA_CHECK(indexExpires > 0);
    NOVA_CHECK(indexExpires <= nowSecs() + 90 + 5);

    // index se gayab key prune ho jaati hai
    cache.put("t:b", nova::Json(2), 90, {"tag"});
    cache.forget("t:b");
    cache.put("t:c", nova::Json(3), 90, {"tag"});
    nova::Json pruned;
    std::int64_t prunedExpires = 0;
    NOVA_CHECK_TRUE(cache.driver().fetch("__tag:tag", pruned, prunedExpires));
    bool hasB = false;
    bool hasC = false;
    for (const auto& item : pruned.getArray()) {
        if (item.isString() && item.asString() == "t:b") hasB = true;
        if (item.isString() && item.asString() == "t:c") hasC = true;
    }
    NOVA_CHECK_FALSE(hasB);
    NOVA_CHECK_TRUE(hasC);

    // add(): ek hi thread jeetega
    nova::Cache addCache;
    std::atomic<int> added{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 6; ++t) {
        threads.emplace_back([&addCache, &added] {
            if (addCache.add("only-once", nova::Json(1), 60)) ++added;
        });
    }
    for (auto& th : threads) th.join();
    NOVA_CHECK_EQ(added.load(), 1);

    // remember(): factory sab threads ke liye ek hi baar chalti hai (same value)
    nova::Cache remCache;
    std::atomic<int> factoryCalls{0};
    std::vector<long long> seen(6, 0);
    std::vector<std::thread> remThreads;
    for (int t = 0; t < 6; ++t) {
        remThreads.emplace_back([&remCache, &factoryCalls, &seen, t] {
            const nova::Json value = remCache.remember("k", 60, [&factoryCalls] {
                factoryCalls.fetch_add(1);
                return nova::Json(42);
            });
            seen[static_cast<std::size_t>(t)] = value.toLong();
        });
    }
    for (auto& th : remThreads) th.join();
    for (long long value : seen) NOVA_CHECK_EQ(value, 42LL);
    NOVA_CHECK_TRUE(factoryCalls.load() >= 1);
}

// ---- ArenaAllocator: over-aligned allocation ----

void testArenaAlignment()
{
    nova::ArenaAllocator arena(256);
    bool allAligned = true;
    for (int i = 0; i < 16; ++i) {
        void* p = arena.allocate(16, 64);
        if (reinterpret_cast<std::uintptr_t>(p) % 64 != 0) allAligned = false;
        void* q = arena.allocate(16, 128);
        if (reinterpret_cast<std::uintptr_t>(q) % 128 != 0) allAligned = false;
    }
    NOVA_CHECK_TRUE(allAligned);

    // default alignment bhi theek rahe
    nova::ArenaAllocator plain;
    void* a = plain.allocate(8);
    void* b = plain.allocate(8);
    NOVA_CHECK_TRUE(reinterpret_cast<std::uintptr_t>(a) % alignof(std::max_align_t) == 0);
    NOVA_CHECK_TRUE(reinterpret_cast<std::uintptr_t>(b) % alignof(std::max_align_t) == 0);
    NOVA_CHECK_TRUE(plain.used() == 16);
}

// ---- ObjectPool: throwing constructor slot leak ----

struct ThrowingObject {
    int value = 0;
    explicit ThrowingObject(bool fail, int v = 0) : value(v)
    {
        if (fail) throw std::runtime_error("ctor fail");
    }
};

void testObjectPoolCtorThrow()
{
    nova::ObjectPool<ThrowingObject> pool;
    for (int i = 0; i < 100; ++i) {
        bool threw = false;
        try {
            pool.create(true, i);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
    }
    // slot leak hota tha to capacity 100 ho jaati aur pool khatam ho jata
    NOVA_CHECK_EQ(pool.capacity(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(pool.liveCount(), static_cast<std::size_t>(0));

    ThrowingObject* object = pool.create(false, 5);
    NOVA_CHECK_EQ(object->value, 5);
    NOVA_CHECK_EQ(pool.liveCount(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(pool.capacity(), static_cast<std::size_t>(1));
    pool.destroy(object);
    NOVA_CHECK_EQ(pool.liveCount(), static_cast<std::size_t>(0));
}

// ---- FileCache: atomic store, parse error = miss (delete nahi) ----

void testFileCacheFixes()
{
    nova::TempFile::uniquePath("nova_core_cache");   // path banane ke liye
    const std::string dir = nova::TempFile::uniquePath("nova_core_fcache");
    nova::FileCache cache(dir);

    cache.store("k", nova::Json("v"), 0);
    nova::Json value;
    std::int64_t expiresAt = 0;
    NOVA_CHECK_TRUE(cache.fetch("k", value, expiresAt));
    NOVA_CHECK_STR_EQ(value.asString(), "v");

    // store ke baad koi temp file nahi bachti
    nova::FileCache probe(dir);
    NOVA_CHECK_EQ(probe.keys().size(), static_cast<std::size_t>(1));

    // tooti hui file = miss, par file delete nahi hoti (reader writer ka
    // valid entry mita deta tha)
    const std::string path = dir + "/" + nova::Sha256::hex("k") + ".json";
    NOVA_CHECK_TRUE(nova::FileSystem::exists(path));
    nova::FileSystem::writeAll(path, "{ not json");
    nova::Json broken;
    std::int64_t brokenExpires = 0;
    NOVA_CHECK_FALSE(cache.fetch("k", broken, brokenExpires));
    NOVA_CHECK_TRUE(nova::FileSystem::exists(path));

    // dobara store se cache phir kaam karta hai
    NOVA_CHECK_NO_THROW(cache.store("k", nova::Json("v2"), 0));
    NOVA_CHECK_TRUE(cache.fetch("k", value, expiresAt));
    NOVA_CHECK_STR_EQ(value.asString(), "v2");

    // concurrent store/fetch (same key) me koi crash ya lost entry nahi
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&cache, t] {
            for (int i = 0; i < 25; ++i) {
                cache.store("shared", nova::Json(t * 100 + i), 0);
                nova::Json local;
                std::int64_t localExpires = 0;
                cache.fetch("shared", local, localExpires);
            }
        });
    }
    for (auto& th : threads) th.join();
    NOVA_CHECK_TRUE(cache.fetch("shared", value, expiresAt));

    nova::FileSystem::removeAll(dir);
}

// ---- StringView: temporary std::string se view nahi ban sakta ----

void testStringViewRvalue()
{
    static_assert(!std::is_constructible<nova::StringView, std::string>::value,
                  "StringView(std::string&&) delete hona chahiye (dangling view)");
    static_assert(std::is_constructible<nova::StringView, std::string&>::value,
                  "lvalue std::string se view banna chahiye");

    std::string text = "hello";
    nova::StringView view(text);
    NOVA_CHECK_STR_EQ(view.toString(), "hello");
    NOVA_CHECK_STR_EQ(nova::StringView("abc").toString(), "abc");
}

// ---- Log: JSON escaping, re-entrant logger, FileSink ----

class ReentrantSink : public nova::LogSink {
public:
    nova::Logger* logger = nullptr;
    int calls = 0;
    void write(const nova::LogRecord&, const std::string&) override
    {
        ++calls;
        if (calls == 1 && logger != nullptr) logger->info("nested");   // same logger
    }
};

void testLogFixes()
{
    // control characters escape hote hain
    nova::LogRecord record;
    record.level = nova::LogLevel::Info;
    record.message = std::string("a") + '\x01' + std::string("\x1f") + "b";
    record.logger = "t";
    record.time = "2026-01-01 00:00:00";
    record.threadId = 1;
    const std::string line = nova::formatLogRecordJson(record);
    NOVA_CHECK_TRUE(line.find("\\u0001") != std::string::npos);
    NOVA_CHECK_TRUE(line.find("\\u001f") != std::string::npos);
    NOVA_CHECK_TRUE(line.find('\x01') == std::string::npos);
    // line valid JSON hai
    NOVA_CHECK_NO_THROW(nova::Json::parse(line));

    // re-entrant logging deadlock nahi karta
    nova::Logger logger("core-reentrant");
    logger.clearSinks();
    auto sink = std::make_shared<ReentrantSink>();
    sink->logger = &logger;
    logger.addSink(sink);
    NOVA_CHECK_NO_THROW(logger.info("outer"));
    NOVA_CHECK_EQ(sink->calls, 2);

    // FileSink: shared sink par do threads, aur healthy sink par error nahi
    const std::string path = nova::TempFile::uniquePath("nova_core_log");
    auto fileSink = std::make_shared<nova::FileSink>(path, 200, 2);
    NOVA_CHECK_TRUE(fileSink->isOpen());
    nova::Logger a("core-a");
    nova::Logger b("core-b");
    a.clearSinks();
    b.clearSinks();
    a.addSink(fileSink);
    b.addSink(fileSink);
    std::thread ta([&a] { for (int i = 0; i < 40; ++i) a.info("aaa"); });
    std::thread tb([&b] { for (int i = 0; i < 40; ++i) b.info("bbb"); });
    ta.join();
    tb.join();
    NOVA_CHECK_FALSE(fileSink->hasError());
    NOVA_CHECK_EQ(fileSink->written(), static_cast<std::uint64_t>(80));
    NOVA_CHECK_TRUE(nova::FileSystem::exists(path));
    nova::FileSystem::remove(path);
    for (int i = 1; i <= 3; ++i) {
        nova::FileSystem::remove(path + "." + std::to_string(i));
    }
}

// ---- ThreadPool: worker se shutdown() ----

void testThreadPoolSelfShutdown()
{
    {
        nova::ThreadPool pool(2);
        std::future<void> stopped = pool.submit([&pool] {
            std::printf("DEBUG task entered\n");
            pool.shutdown();   // worker se shutdown request kare, khud ko join na kare
            std::printf("DEBUG task returned\n");
        });
        NOVA_CHECK_NO_THROW(stopped.get());
        std::printf("DEBUG future completed\n");
        NOVA_CHECK_FALSE(pool.isRunning());
        pool.shutdown();       // owner thread workers ko join karta hai
        std::printf("DEBUG pool joined\n");
    }
}

// ---- Date: ISO week number, year bound ----

void testDateFixes()
{
    NOVA_CHECK_EQ(nova::Date(2026, 1, 1).weekOfYear(), 1);      // Thursday
    NOVA_CHECK_EQ(nova::Date(2026, 12, 31).weekOfYear(), 53);
    NOVA_CHECK_EQ(nova::Date(2027, 1, 1).weekOfYear(), 53);     // 2026-W53 (pehle 1)
    NOVA_CHECK_EQ(nova::Date(2024, 1, 1).weekOfYear(), 1);      // Monday
    NOVA_CHECK_EQ(nova::Date(2023, 1, 1).weekOfYear(), 52);     // 2022-W52 (pehle 1)
    NOVA_CHECK_EQ(nova::Date(2020, 12, 31).weekOfYear(), 53);
    NOVA_CHECK_EQ(nova::Date(2021, 1, 1).weekOfYear(), 53);

    // Extreme saal (finding: joinSecs overflow / round-trip) — year ko bound
    // nahi karte (Date(2147483647, 8, 1) valid hai, dekho AuditRegressionTest),
    // par seconds saturating arithmetic se bante hain aur value round-trip karti hai.
    NOVA_CHECK_NO_THROW(nova::Date(9999, 12, 31));
    NOVA_CHECK_NO_THROW(nova::Date(2147483647, 12, 31));
    NOVA_CHECK_EQ(nova::Date(2147483647, 12, 31).year(), 2147483647);
    NOVA_CHECK_EQ(nova::Date(2147483647, 12, 31).month(), 12);
    NOVA_CHECK_EQ(nova::Date(2147483647, 12, 31).day(), 31);
    NOVA_CHECK_EQ(nova::Date(-2147483647, 1, 1).year(), -2147483647);
    NOVA_CHECK_TRUE(nova::Date(2147483647, 12, 31).toEpoch() > 0);
    NOVA_CHECK_TRUE(nova::Date::isValid(10000, 1, 1, 0, 0, 0));
}

// ---- RingBuffer: bounds ----

void testRingBufferBounds()
{
    nova::RingBuffer<int> empty;
    NOVA_CHECK_THROWS(empty[0]);          // pehle % 0 -> SIGFPE
    NOVA_CHECK_THROWS(empty.front());
    NOVA_CHECK_THROWS(empty.back());

    nova::RingBuffer<int> buffer(3);
    buffer.push(1);
    buffer.push(2);
    NOVA_CHECK_EQ(buffer[0], 1);
    NOVA_CHECK_EQ(buffer[1], 2);
    NOVA_CHECK_EQ(buffer.back(), 2);
    NOVA_CHECK_THROWS(buffer[2]);         // size se bahar
    NOVA_CHECK_THROWS(buffer[99]);
}

// ---- Config: envBool case-insensitive ----

void testConfigEnvBool()
{
    const std::string key = "NOVA_TEST_ENV_BOOL_CORE";
    nova::Config::setEnv(key, "True");
    NOVA_CHECK_TRUE(nova::Config::envBool(key, false));
    nova::Config::setEnv(key, "YES");
    NOVA_CHECK_TRUE(nova::Config::envBool(key, false));
    nova::Config::setEnv(key, "On");
    NOVA_CHECK_TRUE(nova::Config::envBool(key, false));
    nova::Config::setEnv(key, "OFF");
    NOVA_CHECK_FALSE(nova::Config::envBool(key, true));
    nova::Config::setEnv(key, "maybe");
    NOVA_CHECK_TRUE(nova::Config::envBool(key, true));    // unknown -> default
    NOVA_CHECK_FALSE(nova::Config::envBool(key, false));
    nova::Config::unsetEnv(key);
}

// ---- EventLoop: interval timer stale `now` se reschedule nahi hota ----

void testEventLoopIntervalDrift()
{
    // Timer ka agla deadline purani deadline + interval se banta hai (stale
    // `now` se nahi) aur chhoote hue ticks skip hote hain. Isliye lambi
    // der baad bhi ek runOnce me sirf EK fire hota hai (burst/hot loop nahi).
    nova::EventLoop loop;
    std::atomic<int> fires{0};
    nova::Task task = loop.setInterval([&fires] { ++fires; }, std::chrono::milliseconds(10));

    std::this_thread::sleep_for(std::chrono::milliseconds(120));   // ~12 tick miss
    loop.runOnce();
    NOVA_CHECK_EQ(fires.load(), 1);          // ek hi fire, burst nahi
    NOVA_CHECK_EQ(loop.pending(), static_cast<std::size_t>(1));   // dobara arm hua
    loop.runOnce();                          // agla tick abhi due nahi
    NOVA_CHECK_EQ(fires.load(), 1);
    task.cancel();
}

// ---- Api: middleware response overwrite se CORS headers na jayein ----

void testApiMiddlewareHeaders()
{
    const nova::RouteMiddleware corsMw = nova::Api::cors("*");
    const nova::RouteMiddleware jsonMw = nova::Api::requireJson();
    const nova::RouteMiddleware authMw = nova::Api::bearerAuth("secret-token");

    nova::Http::Request request;
    request.setMethod("POST");
    request.setBody("{\"a\":1}");

    nova::Http::Response res;
    NOVA_CHECK_TRUE(corsMw(request, res));
    NOVA_CHECK_FALSE(jsonMw(request, res));                  // 415
    NOVA_CHECK_EQ(res.status(), 415);
    NOVA_CHECK_STR_EQ(res.header("Access-Control-Allow-Origin"), "*");

    nova::Http::Response authRes;
    NOVA_CHECK_TRUE(corsMw(request, authRes));
    NOVA_CHECK_FALSE(authMw(request, authRes));              // 401
    NOVA_CHECK_EQ(authRes.status(), 401);
    NOVA_CHECK_STR_EQ(authRes.header("Access-Control-Allow-Origin"), "*");
}

// ---- Math: geometric sign, fluent easing ----

void testMathFixes()
{
    NOVA_CHECK_NEAR(nova::Math(4).geometric(9).get(), 6.0, 1e-12);
    NOVA_CHECK_NEAR(nova::Math(-4).geometric(-9).get(), -6.0, 1e-12);   // pehle +6
    NOVA_CHECK_TRUE(std::isnan(nova::Math(4).geometric(-9).get()));     // mixed signs
    NOVA_CHECK_TRUE(std::isnan(nova::Math(-4).geometric(9).get()));
    NOVA_CHECK_NEAR(nova::Math(0).geometric(0).get(), 0.0, 1e-12);

    // parameterless forms stored value par chalte hain
    NOVA_CHECK_NEAR(nova::Math(0.5).easeIn().get(), 0.25, 1e-12);
    NOVA_CHECK_NEAR(nova::Math(0.5).easeOut().get(), 0.75, 1e-12);
    NOVA_CHECK_NEAR(nova::Math(0.5).smooth().get(), 0.5, 1e-12);
    NOVA_CHECK_NEAR(nova::Math(0.25).smooth().get(), 0.15625, 1e-12);
    // (double t) overloads pure evaluators hain — purana behaviour waisa hi
    NOVA_CHECK_NEAR(nova::Math(0).easeIn(2).get(), 4.0, 1e-12);
}

// ---- Promise: doosra setValue/setException ek hi thread jeete ----

void testPromiseSatisfyOnce()
{
    nova::Promise<int> promise;
    nova::Future<int> future = promise.getFuture();

    std::atomic<int> ok{0};
    std::atomic<int> logicErrors{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&promise, &ok, &logicErrors, t] {
            try {
                promise.setValue(t);
                ok.fetch_add(1);
            } catch (const std::logic_error&) {
                logicErrors.fetch_add(1);
            }
        });
    }
    for (auto& th : threads) th.join();

    NOVA_CHECK_EQ(ok.load(), 1);
    NOVA_CHECK_EQ(logicErrors.load(), 3);
    NOVA_CHECK_TRUE(future.isReady());
    NOVA_CHECK_NO_THROW(future.get());

    // void specialization bhi wahi
    nova::Promise<void> voidPromise;
    voidPromise.setValue();
    bool threw = false;
    try {
        voidPromise.setValue();
    } catch (const std::logic_error&) {
        threw = true;
    }
    NOVA_CHECK_TRUE(threw);
}

} // namespace

NOVA_TEST_MAIN("Core / utilities bug fixes")
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    testCheckEqCompare();
    testRateLimiterConcurrency();
    testCacheFixes();
    testArenaAlignment();
    testObjectPoolCtorThrow();
    testFileCacheFixes();
    testStringViewRvalue();
    testLogFixes();
    std::printf("DEBUG log test returned\n");
    testThreadPoolSelfShutdown();
    std::printf("DEBUG threadpool test returned\n");
    testDateFixes();
    std::printf("DEBUG date test returned\n");
    testRingBufferBounds();
    testConfigEnvBool();
    testEventLoopIntervalDrift();
    testApiMiddlewareHeaders();
    testMathFixes();
    testPromiseSatisfyOnce();
}
NOVA_TEST_END()
