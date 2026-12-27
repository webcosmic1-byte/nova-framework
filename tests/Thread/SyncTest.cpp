// ============================================================
//  nova::Mutex / Lock / RWLock / ConditionVariable / Semaphore /
//  Latch / Barrier / Once / Atomic self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Thread.hpp>

#include <atomic>
#include <chrono>
#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::Thread sync primitives")

    // ================= Mutex + Lock =================
    {
        Mutex mutex;
        int counter = 0;
        std::vector<Thread> threads;
        for (int i = 0; i < 8; ++i) {
            threads.emplace_back([&] {
                for (int k = 0; k < 500; ++k) {
                    Lock lock(mutex);
                    ++counter;
                }
            });
        }
        for (auto& t : threads) t.join();
        NOVA_CHECK_EQ(counter, 8 * 500);
    }

    {
        Mutex mutex;
        NOVA_CHECK_TRUE(mutex.tryLock());     // free hai -> mil gaya
        NOVA_CHECK_FALSE(mutex.tryLock());    // already locked
        mutex.unlock();
        NOVA_CHECK_TRUE(mutex.tryLock());
        mutex.unlock();
    }

    {
        Mutex mutex;
        {
            Lock lock(mutex);
            NOVA_CHECK_TRUE(lock.ownsLock());
            lock.unlock();
            NOVA_CHECK_FALSE(lock.ownsLock());
        }
        NOVA_CHECK_TRUE(mutex.tryLock());   // scope ke baad free
        mutex.unlock();
    }

    // ================= RWLock =================
    {
        RWLock lock;
        int value = 0;
        {
            WriteLock write(lock);
            value = 5;
        }
        {
            ReadLock read(lock);
            NOVA_CHECK_EQ(value, 5);
        }
        // manual API
        lock.lockShared();
        NOVA_CHECK_TRUE(lock.tryLockShared());   // shared dobara milta hai
        lock.unlockShared();
        lock.unlockShared();
        NOVA_CHECK_TRUE(lock.tryLockExclusive());
        lock.unlockExclusive();
    }

    {
        RWLock lock;
        std::vector<int> data = {1, 2, 3};
        std::atomic<int> readSum{0};

        std::vector<Thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&] {
                for (int k = 0; k < 50; ++k) {
                    ReadLock read(lock);
                    readSum.fetch_add(data[0] + data[1] + data[2]);
                }
            });
        }
        Thread writer([&] {
            for (int k = 0; k < 50; ++k) {
                WriteLock write(lock);
                data[0] = 1;
            }
        });

        for (auto& t : threads) t.join();
        writer.join();
        NOVA_CHECK_EQ(readSum.load(), 4 * 50 * 6);
    }

    // ================= ConditionVariable =================
    {
        Mutex mutex;
        ConditionVariable cv;
        bool ready = false;
        int waited = 0;

        Thread waiter([&] {
            Lock lock(mutex);
            cv.wait(mutex, [&] { return ready; });
            waited = 1;
        });

        Thread::sleepMillis(20);
        {
            Lock lock(mutex);
            ready = true;
        }
        cv.notifyOne();
        waiter.join();
        NOVA_CHECK_EQ(waited, 1);
    }

    // waitFor timeout
    {
        Mutex mutex;
        ConditionVariable cv;
        Lock lock(mutex);
        NOVA_CHECK_FALSE(cv.waitFor(mutex, std::chrono::milliseconds(10)));
        lock.unlock();
    }

    // ================= Semaphore =================
    {
        Semaphore sem(2);
        NOVA_CHECK_EQ(sem.count(), 2u);
        sem.acquire();
        sem.acquire();
        NOVA_CHECK_EQ(sem.count(), 0u);
        NOVA_CHECK_FALSE(sem.tryAcquire());
        NOVA_CHECK_FALSE(sem.tryAcquireFor(std::chrono::milliseconds(10)));
        sem.release();
        NOVA_CHECK_EQ(sem.count(), 1u);
        NOVA_CHECK_TRUE(sem.tryAcquire());
        sem.release(5);
        NOVA_CHECK_EQ(sem.count(), 5u);
    }

    {
        Semaphore sem(1);
        int inCritical = 0;
        int maxSeen = 0;
        std::atomic<int> done{0};

        std::vector<Thread> threads;
        for (int i = 0; i < 6; ++i) {
            threads.emplace_back([&] {
                for (int k = 0; k < 20; ++k) {
                    sem.acquire();
                    ++inCritical;
                    if (inCritical > maxSeen) maxSeen = inCritical;
                    Thread::yield();
                    --inCritical;
                    sem.release();
                }
                done.fetch_add(1);
            });
        }
        for (auto& t : threads) t.join();
        NOVA_CHECK_EQ(done.load(), 6);
        NOVA_CHECK_EQ(maxSeen, 1);   // ek saath sirf ek
    }

    // ================= Latch =================
    {
        Latch latch(3);
        NOVA_CHECK_EQ(latch.count(), 3u);
        std::atomic<int> ready{0};

        std::vector<Thread> threads;
        for (int i = 0; i < 3; ++i) {
            threads.emplace_back([&] {
                Thread::sleepMillis(5);
                ready.fetch_add(1);
                latch.countDown();
            });
        }
        latch.wait();
        NOVA_CHECK_EQ(ready.load(), 3);
        NOVA_CHECK_EQ(latch.count(), 0u);

        for (auto& t : threads) t.join();
        NOVA_CHECK_TRUE(latch.waitFor(std::chrono::milliseconds(10)));   // pehle se khula
    }

    // ================= Barrier =================
    {
        Barrier barrier(4);
        NOVA_CHECK_EQ(barrier.count(), 4u);
        std::atomic<int> phase1{0};
        std::atomic<int> phase2{0};
        std::atomic<int> orderOk{1};

        std::vector<Thread> threads;
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&] {
                phase1.fetch_add(1);
                barrier.arriveAndWait();
                if (phase1.load() != 4) orderOk.store(0);   // sab aane ke baad hi aage
                phase2.fetch_add(1);
                barrier.arriveAndWait();
            });
        }
        for (auto& t : threads) t.join();
        NOVA_CHECK_EQ(phase1.load(), 4);
        NOVA_CHECK_EQ(phase2.load(), 4);
        NOVA_CHECK_EQ(orderOk.load(), 1);
    }

    NOVA_CHECK_THROWS(Barrier(0));

    // ================= Once =================
    {
        Once once;
        std::atomic<int> count{0};
        std::vector<Thread> threads;
        for (int i = 0; i < 8; ++i) {
            threads.emplace_back([&] { once.call([&] { count.fetch_add(1); }); });
        }
        for (auto& t : threads) t.join();
        NOVA_CHECK_EQ(count.load(), 1);    // sirf ek baar

        once.call([&] { count.fetch_add(1); });
        NOVA_CHECK_EQ(count.load(), 1);    // dobara nahi
    }

    // ================= Atomic =================
    {
        Atomic<int> counter(0);
        NOVA_CHECK_EQ(counter.load(), 0);
        counter.store(10);
        NOVA_CHECK_EQ(counter.load(), 10);
        NOVA_CHECK_EQ(counter.exchange(20), 10);
        NOVA_CHECK_EQ(counter.load(), 20);
        NOVA_CHECK_EQ(counter.fetchAdd(5), 20);
        NOVA_CHECK_EQ(counter.load(), 25);
        NOVA_CHECK_EQ(counter.fetchSub(5), 25);
        NOVA_CHECK_EQ(counter.load(), 20);

        NOVA_CHECK_EQ(counter.increment(), 21);
        NOVA_CHECK_EQ(counter.decrement(), 20);
        NOVA_CHECK_EQ(++counter, 21);
        NOVA_CHECK_EQ(counter++, 21);
        NOVA_CHECK_EQ(counter.load(), 22);
        counter += 8;
        NOVA_CHECK_EQ(counter.load(), 30);
        counter -= 10;
        NOVA_CHECK_EQ(counter.load(), 20);

        int expected = 20;
        NOVA_CHECK_TRUE(counter.compareExchange(expected, 99));
        NOVA_CHECK_EQ(counter.load(), 99);
        expected = 1;                               // galat expected
        NOVA_CHECK_FALSE(counter.compareExchange(expected, 5));
        NOVA_CHECK_EQ(expected, 99);                // actual value expected me aa jata hai
        NOVA_CHECK_EQ(counter.load(), 99);
    }

    // atomic se multi-thread counter
    {
        Atomic<int> counter(0);
        std::vector<Thread> threads;
        for (int i = 0; i < 8; ++i) {
            threads.emplace_back([&] {
                for (int k = 0; k < 500; ++k) counter.increment();
            });
        }
        for (auto& t : threads) t.join();
        NOVA_CHECK_EQ(counter.load(), 8 * 500);
    }

    // atomic memory order overload
    {
        Atomic<int> a(1);
        a.store(5, std::memory_order_relaxed);
        NOVA_CHECK_EQ(a.load(std::memory_order_relaxed), 5);
        NOVA_CHECK_TRUE(isAtomicLockFree<int>());
    }

NOVA_TEST_END()
