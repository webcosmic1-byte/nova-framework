// ============================================================
//  nova::Thread — chhota example (Thread, ThreadPool, sync)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_thread_example
// ============================================================

#include <nova/Thread.hpp>

#include <iostream>
#include <string>
#include <vector>

int main()
{
    // ---- Thread ----
    {
        nova::Thread t([]{ std::cout << "  thread se: namaste!\n"; });
        t.join();
    }
    std::cout << "hardwareConcurrency : " << nova::Thread::hardwareConcurrency() << "\n";

    // ---- ThreadPool ----
    {
        nova::ThreadPool pool(2);
        std::future<int> f = pool.submit([] { return 6 * 7; });
        std::cout << "pool submit        : " << f.get() << "\n";

        auto f2 = pool.submit([](int a, int b) { return a + b; }, 3, 4);
        std::cout << "pool submit(a,b)   : " << f2.get() << "\n";
        std::cout << "pool size          : " << pool.size() << "\n";
    }

    // ---- Mutex + Lock ----
    {
        nova::Mutex mutex;
        int counter = 0;
        std::vector<nova::Thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&] {
                for (int k = 0; k < 100; ++k) {
                    nova::Lock lock(mutex);
                    ++counter;
                }
            });
        }
        for (auto& t : threads) t.join();
        std::cout << "mutex counter      : " << counter << "\n";
    }

    // ---- Atomic ----
    {
        nova::Atomic<int> counter(0);
        std::vector<nova::Thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&] {
                for (int k = 0; k < 100; ++k) counter.increment();
            });
        }
        for (auto& t : threads) t.join();
        std::cout << "atomic counter     : " << counter.load() << "\n";
    }

    // ---- ConditionVariable ----
    {
        nova::Mutex mutex;
        nova::ConditionVariable cv;
        bool ready = false;

        nova::Thread waiter([&] {
            nova::Lock lock(mutex);
            cv.wait(mutex, [&] { return ready; });
            std::cout << "cv waiter          : ready mil gaya\n";
        });

        nova::Thread::sleepMillis(20);
        {
            nova::Lock lock(mutex);
            ready = true;
        }
        cv.notifyOne();
        waiter.join();
    }

    // ---- Semaphore ----
    {
        nova::Semaphore sem(2);
        sem.acquire();
        sem.release();
        std::cout << "semaphore count    : " << sem.count() << "\n";
    }

    // ---- Latch ----
    {
        nova::Latch latch(2);
        std::vector<nova::Thread> threads;
        for (int i = 0; i < 2; ++i) {
            threads.emplace_back([&latch] {
                nova::Thread::sleepMillis(10);
                latch.countDown();
            });
        }
        latch.wait();
        for (auto& t : threads) t.join();
        std::cout << "latch              : sab kaam khatam\n";
    }

    // ---- Barrier ----
    {
        nova::Barrier barrier(2);
        std::vector<nova::Thread> threads;
        for (int i = 0; i < 2; ++i) {
            threads.emplace_back([&barrier] { barrier.arriveAndWait(); });
        }
        for (auto& t : threads) t.join();
        std::cout << "barrier            : dono threads mile\n";
    }

    // ---- Once ----
    {
        nova::Once once;
        int count = 0;
        std::vector<nova::Thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&] { once.call([&] { ++count; }); });
        }
        for (auto& t : threads) t.join();
        std::cout << "once count         : " << count << "\n";
    }

    return 0;
}
