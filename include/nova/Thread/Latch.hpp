#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>

namespace nova {

// ============================================================
//  nova::Latch — countdown latch (ek baar khulta hai)
//
//  Usage:
//      nova::Latch latch(3);          // 3 threads ka intezaar
//
//      // har worker ka kaam khatam hone par:
//      latch.countDown();
//
//      // main thread:
//      latch.wait();                  // count 0 hone tak wait
//
//  count 0 hone ke baad wait() turant laut aata hai (dobara use ho sakta hai).
// ============================================================
class Latch {
public:
    explicit Latch(std::size_t count);
    ~Latch() = default;

    Latch(const Latch&) = delete;
    Latch& operator=(const Latch&) = delete;

    void countDown();
    void wait();

    template <typename Rep, typename Period>
    bool waitFor(const std::chrono::duration<Rep, Period>& timeout);

    std::size_t count() const;

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::size_t count_;
};

template <typename Rep, typename Period>
bool Latch::waitFor(const std::chrono::duration<Rep, Period>& timeout)
{
    std::unique_lock<std::mutex> lock(mutex_);
    return cv_.wait_for(lock, timeout, [this] { return count_ == 0; });
}

} // namespace nova
