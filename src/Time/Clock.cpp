// ============================================================
//  nova::Clock — implementation
// ============================================================

#include <nova/Time/Clock.hpp>

#include <chrono>

namespace nova {

Clock::Clock(bool mock) : mock_(mock) {}

std::int64_t Clock::systemMillis()
{
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

std::int64_t Clock::systemSeconds()
{
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::seconds>(now).count();
}

std::int64_t Clock::monotonic()
{
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

std::int64_t Clock::nowMillis() const { return mock_ ? mockMillis_ : systemMillis(); }

std::int64_t Clock::nowSeconds() const
{
    // truncation toward zero ki jagah floor (pre-1970 / mock negative millis)
    const std::int64_t ms = nowMillis();
    return ms >= 0 ? ms / 1000 : (ms - 999) / 1000;
}

std::int64_t Clock::monotonicMillis() const { return mock_ ? mockMillis_ : monotonic(); }

void Clock::advance(std::int64_t millis)
{
    if (mock_) mockMillis_ += millis;
}

void Clock::set(std::int64_t millis)
{
    if (mock_) mockMillis_ = millis;
}

} // namespace nova
