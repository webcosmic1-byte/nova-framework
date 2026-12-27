#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>

namespace nova {

// ============================================================
//  nova::Semaphore — counting semaphore (permit ka counter)
//
//  Usage:
//      nova::Semaphore sem(2);      // 2 permit
//
//      sem.acquire();               // ek permit lo (na ho to wait)
//      // ... kaam ...
//      sem.release();               // permit wapas do
//
//      sem.tryAcquire();            // turant mile to true
//      sem.tryAcquireFor(std::chrono::milliseconds(50));
//      sem.count();                 // abhi kitne permit bache hain
//
//  Connection pool / resource limit jaisi jagah ke liye.
// ============================================================
class Semaphore {
public:
    explicit Semaphore(std::size_t count = 0);
    ~Semaphore() = default;

    Semaphore(const Semaphore&) = delete;
    Semaphore& operator=(const Semaphore&) = delete;

    void acquire();
    bool tryAcquire();

    template <typename Rep, typename Period>
    bool tryAcquireFor(const std::chrono::duration<Rep, Period>& timeout);

    void release(std::size_t count = 1);
    std::size_t count() const;

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::size_t count_;
};

template <typename Rep, typename Period>
bool Semaphore::tryAcquireFor(const std::chrono::duration<Rep, Period>& timeout)
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (!cv_.wait_for(lock, timeout, [this] { return count_ > 0; })) return false;
    --count_;
    return true;
}

} // namespace nova
