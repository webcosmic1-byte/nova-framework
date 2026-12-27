#pragma once

#include <chrono>
#include <cstdint>

namespace nova {

// ============================================================
//  nova::Timer — ek chhota stopwatch: start / stop / lap / reset
//
//  Usage:
//      nova::Timer timer;                 // turant start
//      doKaam();
//      timer.elapsedMillis();             // ab tak ka time
//      timer.lap();                       // pichhle lap se ab tak ka time
//      timer.stop();
//      timer.reset();
//
//  Monotonic clock (steady_clock) use karta hai — system time badalne se
//  koi farq nahi padta.
// ============================================================
class Timer {
public:
    Timer();

    void start();
    void stop();
    void reset();               // 0 se dobara (start karta hai)

    bool isRunning() const { return running_; }
    double elapsedSeconds() const;
    std::int64_t elapsedMillis() const;
    double lap();               // last lap (ya start) se ab tak ka time, seconds me

private:
    using Clock = std::chrono::steady_clock;

    Clock::time_point startTime_{};
    Clock::time_point lastLap_{};
    std::chrono::nanoseconds accumulated_{0};
    bool running_ = false;
};

} // namespace nova
