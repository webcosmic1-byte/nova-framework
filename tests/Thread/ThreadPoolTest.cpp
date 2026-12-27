// ============================================================
//  nova::ThreadPool self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Thread.hpp>

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::ThreadPool")

    // ---- basic submit + future ----
    {
        ThreadPool pool(2);
        std::future<int> f = pool.submit([] { return 6 * 7; });
        NOVA_CHECK_EQ(f.get(), 42);
        NOVA_CHECK_EQ(pool.size(), 2u);
        NOVA_CHECK_TRUE(pool.isRunning());
    }

    // ---- arguments ----
    {
        ThreadPool pool(1);
        auto f = pool.submit([](int a, int b) { return a + b; }, 3, 4);
        NOVA_CHECK_EQ(f.get(), 7);

        auto s = pool.submit([](const std::string& text) { return text + "!"; }, std::string("hi"));
        NOVA_CHECK_STR_EQ(s.get(), "hi!");
    }

    // ---- default threads = hardware concurrency (kam se kam 1) ----
    {
        ThreadPool pool;
        NOVA_CHECK_GE(pool.size(), 1u);
        NOVA_CHECK_EQ(pool.size(), static_cast<std::size_t>(Thread::hardwareConcurrency()));
    }

    // ---- bahut saare kaam, sab poore ----
    {
        ThreadPool pool(4);
        std::atomic<int> counter{0};
        std::vector<std::future<int>> futures;
        for (int i = 0; i < 100; ++i) {
            futures.push_back(pool.submit([&counter, i] {
                counter.fetch_add(1);
                return i;
            }));
        }

        int sum = 0;
        for (auto& f : futures) sum += f.get();
        NOVA_CHECK_EQ(sum, 4950);          // 0+1+...+99
        NOVA_CHECK_EQ(counter.load(), 100);
        NOVA_CHECK_EQ(pool.pending(), 0u);
    }

    // ---- exception future ke andar aata hai ----
    {
        ThreadPool pool(1);
        auto f = pool.submit([]() -> int { throw std::runtime_error("boom"); });
        bool threw = false;
        try {
            (void)f.get();
        } catch (const std::runtime_error& e) {
            threw = std::string(e.what()) == "boom";
        }
        NOVA_CHECK(threw);

        // exception ke baad bhi pool chalta rehta hai
        NOVA_CHECK_EQ(pool.submit([] { return 5; }).get(), 5);
    }

    // ---- waitAll ----
    {
        ThreadPool pool(2);
        std::atomic<int> counter{0};
        for (int i = 0; i < 20; ++i) pool.submit([&counter] {
            Thread::sleepMillis(1);
            counter.fetch_add(1);
        });
        pool.waitAll();
        NOVA_CHECK_EQ(counter.load(), 20);
        NOVA_CHECK_EQ(pool.pending(), 0u);
        NOVA_CHECK_FALSE(pool.isBusy());
    }

    // ---- shutdown ke baad submit -> runtime_error ----
    {
        ThreadPool pool(1);
        NOVA_CHECK_EQ(pool.submit([] { return 1; }).get(), 1);
        pool.shutdown();
        NOVA_CHECK_FALSE(pool.isRunning());
        NOVA_CHECK_THROWS(pool.submit([] { return 2; }));
    }

    // ---- destructor bhi shutdown karta hai (pending kaam poore) ----
    {
        std::atomic<int> counter{0};
        {
            ThreadPool pool(2);
            for (int i = 0; i < 10; ++i) pool.submit([&counter] { counter.fetch_add(1); });
        }
        NOVA_CHECK_EQ(counter.load(), 10);
    }

    // ---- async / deferred future bhi chalte hain ----
    {
        ThreadPool pool(1);
        std::future<int> f = std::async(std::launch::async, [] { return 11; });
        NOVA_CHECK_EQ(f.get(), 11);
    }

NOVA_TEST_END()
