// ============================================================
//  nova::Thread self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Thread.hpp>

#include <atomic>
#include <chrono>
#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Thread")

    // ---- basic: thread chalta hai, join kaam karta hai ----
    {
        std::atomic<int> counter{0};
        Thread t([&counter] { counter.fetch_add(1); });
        NOVA_CHECK_TRUE(t.joinable());
        t.join();
        NOVA_CHECK_EQ(counter.load(), 1);
        NOVA_CHECK_FALSE(t.joinable());
    }

    // ---- argument pass ----
    {
        std::atomic<int> sum{0};
        Thread t([&sum](int a, int b) { sum.store(a + b); }, 20, 22);
        t.join();
        NOVA_CHECK_EQ(sum.load(), 42);
    }

    // ---- id / currentId ----
    {
        std::thread::id childId{};
        Thread t([&childId] { childId = Thread::currentId(); });
        const std::thread::id parentId = Thread::currentId();
        t.join();
        NOVA_CHECK(childId != parentId);
        NOVA_CHECK(childId != std::thread::id());
    }

    // ---- hardwareConcurrency ----
    NOVA_CHECK_GE(Thread::hardwareConcurrency(), 1u);

    // ---- sleepMillis ----
    {
        const auto start = std::chrono::steady_clock::now();
        Thread::sleepMillis(30);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - start).count();
        NOVA_CHECK(elapsed >= 25);
    }

    // ---- sleepFor (duration template) ----
    {
        const auto start = std::chrono::steady_clock::now();
        Thread::sleepFor(std::chrono::milliseconds(20));
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - start).count();
        NOVA_CHECK(elapsed >= 15);
    }

    // ---- move semantics ----
    {
        std::atomic<int> counter{0};
        Thread a([&counter] { counter.fetch_add(1); });
        Thread b(std::move(a));
        NOVA_CHECK_FALSE(a.joinable());
        NOVA_CHECK_TRUE(b.joinable());
        b.join();
        NOVA_CHECK_EQ(counter.load(), 1);
    }

    // ---- destructor join kar deta hai ----
    {
        std::atomic<int> counter{0};
        {
            Thread t([&counter] {
                Thread::sleepMillis(10);
                counter.fetch_add(1);
            });
        }
        NOVA_CHECK_EQ(counter.load(), 1);
    }

    // ---- detach: thread apna kaam karta rehta hai ----
    {
        std::atomic<int> counter{0};
        Thread t([&counter] {
            Thread::sleepMillis(20);
            counter.fetch_add(1);
        });
        t.detach();
        NOVA_CHECK_FALSE(t.joinable());
        // detached thread khatam hone ka wait
        for (int i = 0; i < 200 && counter.load() == 0; ++i) Thread::sleepMillis(5);
        NOVA_CHECK_EQ(counter.load(), 1);
    }

    // ---- kai threads ek saath ----
    {
        std::atomic<int> counter{0};
        std::vector<Thread> threads;
        for (int i = 0; i < 8; ++i) threads.emplace_back([&counter] { counter.fetch_add(1); });
        for (auto& t : threads) t.join();
        NOVA_CHECK_EQ(counter.load(), 8);
    }

NOVA_TEST_END()
