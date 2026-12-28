// ============================================================
//  nova::Timer — implementation
// ============================================================

#include <nova/Time/Timer.hpp>

namespace nova {

Timer::Timer() { start(); }

void Timer::start()
{
    if (running_) return;
    startTime_ = Clock::now();
    lastLap_ = startTime_;
    running_ = true;
}

void Timer::stop()
{
    if (!running_) return;
    accumulated_ += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - startTime_);
    running_ = false;
}

void Timer::reset()
{
    accumulated_ = std::chrono::nanoseconds{0};
    running_ = false;
    start();
}

double Timer::elapsedSeconds() const
{
    const auto ns = accumulated_ +
                    (running_ ? std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - startTime_)
                              : std::chrono::nanoseconds{0});
    return std::chrono::duration<double>(ns).count();
}

std::int64_t Timer::elapsedMillis() const
{
    return static_cast<std::int64_t>(elapsedSeconds() * 1000.0);
}

double Timer::lap()
{
    if (!running_) return 0.0;   // ruka hua timer ka lap samay count nahi karta
    const auto now = Clock::now();
    const double seconds = std::chrono::duration<double>(now - lastLap_).count();
    lastLap_ = now;
    return seconds;
}

} // namespace nova
