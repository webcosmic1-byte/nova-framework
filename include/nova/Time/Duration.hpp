#pragma once

#include <cstdint>
#include <string>

namespace nova {

// ============================================================
//  nova::Duration — time ka ek chhota value type (nanoseconds me)
//
//  Usage:
//      nova::Duration d = nova::Duration::seconds(90);
//      d.toMinutes();        // 1.5
//      d.toString();         // "1m 30s"
//
//      auto d2 = nova::Duration::milliseconds(1500);
//      auto d3 = d + d2;     // add
//      auto d4 = d - d2;     // sub
//      d3 > d;               // compare
//
//      nova::Duration::parse("1h 30m");   // 1 hour 30 minutes
// ============================================================
class Duration {
public:
    Duration() = default;

    static Duration nanoseconds(std::int64_t value);
    static Duration microseconds(std::int64_t value);
    static Duration milliseconds(std::int64_t value);
    static Duration seconds(std::int64_t value);
    static Duration minutes(std::int64_t value);
    static Duration hours(std::int64_t value);
    static Duration days(std::int64_t value);
    static Duration fromSeconds(double value);     // fractional seconds

    static Duration parse(const std::string& text);   // "1h 30m", "500ms", "2s"

    std::int64_t asNanoseconds() const { return nanoseconds_; }
    double toMicroseconds() const;
    double toMilliseconds() const;
    double toSeconds() const;
    double toMinutes() const;
    double toHours() const;

    bool isZero() const { return nanoseconds_ == 0; }
    bool isNegative() const { return nanoseconds_ < 0; }

    std::string toString() const;   // "1h 30m", "500ms", "0s"

    Duration operator+(const Duration& other) const;
    Duration operator-(const Duration& other) const;
    Duration operator*(double factor) const;
    Duration& operator+=(const Duration& other);
    Duration& operator-=(const Duration& other);

    bool operator==(const Duration& other) const { return nanoseconds_ == other.nanoseconds_; }
    bool operator!=(const Duration& other) const { return nanoseconds_ != other.nanoseconds_; }
    bool operator<(const Duration& other) const { return nanoseconds_ < other.nanoseconds_; }
    bool operator<=(const Duration& other) const { return nanoseconds_ <= other.nanoseconds_; }
    bool operator>(const Duration& other) const { return nanoseconds_ > other.nanoseconds_; }
    bool operator>=(const Duration& other) const { return nanoseconds_ >= other.nanoseconds_; }

private:
    std::int64_t nanoseconds_ = 0;
};

} // namespace nova
