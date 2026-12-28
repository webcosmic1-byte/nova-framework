// ============================================================
//  nova::EventLoop + nova::Task self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Async.hpp>
#include <nova/Thread.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Async (EventLoop/Task)")

    // ---- Task akela ----
    {
        int x = 0;
        Task t([&x] { x = 7; });
        NOVA_CHECK_TRUE(t.valid());
        NOVA_CHECK_FALSE(t.done());
        t.run();
        NOVA_CHECK_EQ(x, 7);
        NOVA_CHECK_TRUE(t.done());
    }

    // ---- Task cancel ----
    {
        bool ran = false;
        Task t([&ran] { ran = true; });
        t.cancel();
        NOVA_CHECK_TRUE(t.cancelled());
        t.run();
        NOVA_CHECK_FALSE(ran);
    }

    // ---- post + drain ----
    {
        EventLoop loop;
        int count = 0;
        loop.post([&count] { ++count; });
        loop.post([&count] { ++count; });
        NOVA_CHECK_EQ(static_cast<int>(loop.pending()), 2);
        loop.drain();
        NOVA_CHECK_EQ(count, 2);
        NOVA_CHECK_EQ(static_cast<int>(loop.executed()), 2);
        NOVA_CHECK_EQ(static_cast<int>(loop.pending()), 0);
    }

    // ---- post: cancel karne par nahi chalta ----
    {
        EventLoop loop;
        bool ran = false;
        Task t = loop.post([&ran] { ran = true; });
        t.cancel();
        loop.runOnce();
        NOVA_CHECK_FALSE(ran);
        NOVA_CHECK_TRUE(t.cancelled());
        NOVA_CHECK_EQ(static_cast<int>(loop.executed()), 0);
    }

    // ---- runOnce kitne chale, wo return karta hai ----
    {
        EventLoop loop;
        loop.post([] {});
        loop.post([] {});
        NOVA_CHECK_EQ(static_cast<int>(loop.runOnce()), 2);
        NOVA_CHECK_EQ(static_cast<int>(loop.runOnce()), 0);
    }

    // ---- setTimeout: delay ke baad hi ----
    {
        EventLoop loop;
        std::atomic<int> fired{0};
        const auto start = EventLoop::Clock::now();
        loop.setTimeout([&fired] { fired.fetch_add(1); }, std::chrono::milliseconds(30));
        NOVA_CHECK_EQ(static_cast<int>(loop.runOnce()), 0);
        loop.drain();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                EventLoop::Clock::now() - start).count();
        NOVA_CHECK_EQ(fired.load(), 1);
        NOVA_CHECK(ms >= 25);
    }

    // ---- setTimeout cancel ----
    {
        EventLoop loop;
        bool ran = false;
        Task t = loop.setTimeout([&ran] { ran = true; }, std::chrono::milliseconds(10));
        t.cancel();
        loop.drain();
        NOVA_CHECK_FALSE(ran);
    }

    // ---- setInterval: baar baar, phir cancel ----
    {
        EventLoop loop;
        std::atomic<int> ticks{0};
        Task t = loop.setInterval([&ticks] { ticks.fetch_add(1); }, std::chrono::milliseconds(10));
        loop.setTimeout([&t] { t.cancel(); }, std::chrono::milliseconds(55));
        loop.drain();
        NOVA_CHECK(ticks.load() >= 2);
        NOVA_CHECK(ticks.load() <= 6);
    }

    // ---- run() + stop() ----
    {
        EventLoop loop;
        std::atomic<int> ticks{0};
        // Windows par timer granularity ~15ms hoti hai — fixed 30ms me kabhi sirf
        // 1 tick aata tha. Isliye 2 tick hone par khud stop karo (2s safety timeout).
        loop.setInterval([&loop, &ticks] {
            if (ticks.fetch_add(1) + 1 >= 2) { loop.stop(); }
        }, std::chrono::milliseconds(5));
        loop.setTimeout([&loop] { loop.stop(); }, std::chrono::milliseconds(2000));
        loop.run();
        NOVA_CHECK(ticks.load() >= 2);
        NOVA_CHECK_FALSE(loop.running());
        NOVA_CHECK_TRUE(loop.stopped());
    }

    // ---- stop kisi doosre thread se ----
    {
        EventLoop loop;
        std::atomic<int> ticks{0};
        loop.setInterval([&ticks] { ticks.fetch_add(1); }, std::chrono::milliseconds(5));
        Thread stopper([&loop, &ticks] {
            // 2 tick hone tak wait (max 2s) — Windows ke 15ms timer par 30ms ke
            // fixed sleep me kabhi sirf 1 tick aata tha.
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            while (ticks.load() < 2 && std::chrono::steady_clock::now() < deadline) {
                Thread::sleepMillis(1);
            }
            loop.stop();
        });
        loop.run();
        stopper.join();
        NOVA_CHECK(ticks.load() >= 2);
    }

    // ---- doosre thread se post ----
    {
        EventLoop loop;
        std::atomic<int> sum{0};
        Thread producer([&loop, &sum] {
            for (int i = 1; i <= 10; ++i) loop.post([&sum, i] { sum.fetch_add(i); });
            loop.setTimeout([&loop] { loop.stop(); }, std::chrono::milliseconds(20));
        });
        loop.run();
        producer.join();
        NOVA_CHECK_EQ(sum.load(), 55);
    }

    // ---- task ka exception onError par jaata hai, loop nahi rukta ----
    {
        EventLoop loop;
        std::string msg;
        loop.onError([&msg](std::exception_ptr e) {
            try {
                std::rethrow_exception(e);
            } catch (const std::exception& ex) {
                msg = ex.what();
            }
        });
        bool after = false;
        loop.post([] { throw std::runtime_error("boom"); });
        loop.post([&after] { after = true; });
        loop.drain();
        NOVA_CHECK_STR_EQ(msg, "boom");
        NOVA_CHECK_TRUE(after);
    }

    // ---- EventLoop se Future judna: post me promise set ----
    {
        EventLoop loop;
        auto pair = makePromise<int>();
        Future<int> f = std::move(pair.first);
        auto p = std::make_shared<Promise<int>>(std::move(pair.second));
        loop.post([p] { p->setValue(42); });
        loop.runOnce();
        NOVA_CHECK_EQ(f.get(), 42);
    }

NOVA_TEST_END()
