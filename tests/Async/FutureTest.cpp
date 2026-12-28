// ============================================================
//  nova::Future / Promise / async self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Async.hpp>
#include <nova/Thread.hpp>

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::Async (Future/Promise)")

    // ---- Promise + Future basic ----
    {
        Promise<int> p;
        Future<int> f = p.getFuture();
        NOVA_CHECK_TRUE(f.valid());
        NOVA_CHECK_FALSE(f.isReady());
        p.setValue(42);
        NOVA_CHECK_TRUE(p.isReady());
        NOVA_CHECK_TRUE(f.isReady());
        NOVA_CHECK_EQ(f.get(), 42);
    }

    // ---- Promise do baar set karne par logic_error ----
    {
        Promise<int> p;
        p.setValue(1);
        NOVA_CHECK_THROWS(p.setValue(2));
    }

    // ---- Future invalid hone par logic_error ----
    {
        Future<int> f;
        NOVA_CHECK_FALSE(f.valid());
        NOVA_CHECK_THROWS(f.get());
    }

    // ---- waitFor timeout ----
    {
        Promise<int> p;
        Future<int> f = p.getFuture();
        NOVA_CHECK_FALSE(f.waitFor(std::chrono::milliseconds(5)));
        p.setValue(7);
        NOVA_CHECK_TRUE(f.waitFor(std::chrono::milliseconds(5)));
        NOVA_CHECK_EQ(f.get(), 7);
    }

    // ---- async: naye thread par ----
    {
        auto f = async([] { return 6 * 7; });
        NOVA_CHECK_EQ(f.get(), 42);
    }

    // ---- async: arguments ke saath ----
    {
        auto f = async([](int a, int b) { return a + b; }, 20, 22);
        NOVA_CHECK_EQ(f.get(), 42);
    }

    // ---- async: void return ----
    {
        std::atomic<int> ran{0};
        auto f = async([&ran] { ran.fetch_add(1); });
        f.get();
        NOVA_CHECK_EQ(ran.load(), 1);
    }

    // ---- async: exception future me aata hai ----
    {
        auto f = async([]() -> int { throw std::runtime_error("boom"); });
        NOVA_CHECK_THROWS(f.get());
        NOVA_CHECK_TRUE(f.hasError());
    }

    // ---- then chain ----
    {
        auto f = async([] { return 20; })
                         .then([](int x) { return x + 22; })
                         .then([](int x) { return std::to_string(x); });
        NOVA_CHECK_STR_EQ(f.get(), "42");
    }

    // ---- then: void future se value ----
    {
        Promise<void> p;
        auto f = p.getFuture().then([] { return 99; });
        p.setValue();
        NOVA_CHECK_EQ(f.get(), 99);
    }

    // ---- then: error aage badhta hai ----
    {
        auto f = async([]() -> int { throw std::runtime_error("fail"); })
                         .then([](int x) { return x + 1; });
        NOVA_CHECK_THROWS(f.get());
    }

    // ---- catchError: error se recover ----
    {
        auto f = async([]() -> int { throw std::runtime_error("fail"); })
                         .catchError([](std::exception_ptr) { return -1; });
        NOVA_CHECK_EQ(f.get(), -1);
    }

    // ---- catchError: error na ho to value wahi ----
    {
        auto f = async([] { return 5; }).catchError([](std::exception_ptr) { return -1; });
        NOVA_CHECK_EQ(f.get(), 5);
    }

    // ---- makePromise ----
    {
        auto pair = makePromise<std::string>();
        Future<std::string> f = std::move(pair.first);
        Promise<std::string> p = std::move(pair.second);
        p.setValue("namaste");
        NOVA_CHECK_STR_EQ(f.get(), "namaste");
    }

    // ---- makeReady / makeFailed ----
    {
        NOVA_CHECK_EQ(Future<int>::makeReady(11).get(), 11);
        NOVA_CHECK_THROWS(Future<int>::makeFailed(std::make_exception_ptr(std::runtime_error("x"))).get());
    }

    // ---- whenAll ----
    {
        std::vector<Future<int>> fs;
        for (int i = 0; i < 5; ++i) fs.push_back(async([i] { return i * i; }));
        auto all = whenAll(fs);
        std::vector<int> got = all.get();
        NOVA_CHECK_EQ(static_cast<int>(got.size()), 5);
        int sum = 0;
        for (int v : got) sum += v;
        NOVA_CHECK_EQ(sum, 0 + 1 + 4 + 9 + 16);
    }

    // ---- whenAll: ek fail to sab fail ----
    {
        std::vector<Future<int>> fs;
        fs.push_back(async([] { return 1; }));
        fs.push_back(async([]() -> int { throw std::runtime_error("x"); }));
        NOVA_CHECK_THROWS(whenAll(fs).get());
    }

    // ---- whenAny: jo pehla ----
    {
        Promise<int> slow;
        Promise<int> fast;
        std::vector<Future<int>> fs{slow.getFuture(), fast.getFuture()};
        auto any = whenAny(fs);
        fast.setValue(2);
        NOVA_CHECK_EQ(any.get(), 2);
        slow.setValue(1);
    }

    // ---- whenAll: khaali list ----
    {
        std::vector<Future<int>> none;
        auto all = whenAll(none);
        NOVA_CHECK_EQ(static_cast<int>(all.get().size()), 0);
    }

    // ---- doosre thread se setValue, yahan wait ----
    {
        auto pair = makePromise<int>();
        Future<int> f = std::move(pair.first);
        Promise<int> p = std::move(pair.second);
        Thread t([promise = std::move(p)]() mutable {
            Thread::sleepMillis(10);
            promise.setValue(123);
        });
        NOVA_CHECK_EQ(f.get(), 123);
        t.join();
    }

NOVA_TEST_END()
