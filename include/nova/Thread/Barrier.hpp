#pragma once

#include <condition_variable>
#include <cstddef>
#include <mutex>

namespace nova {

// ============================================================
//  nova::Barrier — sab threads ka ek point par milna (reusable)
//
//  Usage:
//      nova::Barrier barrier(4);      // 4 threads
//
//      // har thread:
//      kaamKaPehlaHissa();
//      barrier.arriveAndWait();       // sab aane tak wait
//      kaamKaDoosraHissa();
//
//  Latch se farq: Barrier har round ke baad reset ho jata hai —
//  dobara use kar sakte ho. Latch sirf ek baar khulta hai.
// ============================================================
class Barrier {
public:
    explicit Barrier(std::size_t count);
    ~Barrier() = default;

    Barrier(const Barrier&) = delete;
    Barrier& operator=(const Barrier&) = delete;

    void arriveAndWait();
    std::size_t count() const;

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::size_t count_;
    std::size_t arrived_;
    std::size_t generation_;
};

} // namespace nova
