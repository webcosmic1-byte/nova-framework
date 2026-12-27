#pragma once

#include <cstdint>

namespace nova {

// ============================================================
//  nova::Clock — time lene ka darwaza (real ya mock)
//
//  Usage:
//      nova::Clock real;                  // system clock
//      real.nowMillis();                  // epoch ms (1970 se)
//
//      nova::Clock mock(true);            // mock clock, 0 se shuru
//      mock.advance(1000);                // 1 second aage
//      mock.nowMillis();                  // 1000
//      mock.set(5000);                    // seedha set
//
//  Code me Clock pass karo to test me mock de sakte ho — sleep ki zarurat nahi.
// ============================================================
class Clock {
public:
    explicit Clock(bool mock = false);

    std::int64_t nowMillis() const;        // epoch milliseconds
    std::int64_t nowSeconds() const;       // epoch seconds
    std::int64_t monotonicMillis() const;  // badhta hua (system time badle to bhi)

    // ---- mock clock ke liye ----
    void advance(std::int64_t millis);
    void set(std::int64_t millis);
    bool isMock() const { return mock_; }

    // ---- static shortcuts (system clock) ----
    static std::int64_t systemMillis();
    static std::int64_t systemSeconds();
    static std::int64_t monotonic();

private:
    bool mock_ = false;
    std::int64_t mockMillis_ = 0;
};

} // namespace nova
