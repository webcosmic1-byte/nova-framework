// ============================================================
//  nova::Duration — implementation
// ============================================================

#include <nova/Time/Duration.hpp>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace nova {

namespace {
const std::int64_t kMicro = 1000;
const std::int64_t kMilli = 1000 * kMicro;
const std::int64_t kSecond = 1000 * kMilli;
const std::int64_t kMinute = 60 * kSecond;
const std::int64_t kHour = 60 * kMinute;
const std::int64_t kDay = 24 * kHour;

// saturated multiply (signed overflow UB se bachao)
std::int64_t satMul(std::int64_t value, std::int64_t factor)
{
    if (value == 0 || factor == 0) return 0;
    const bool neg = (value < 0) != (factor < 0);
    const std::uint64_t a = value < 0 ? static_cast<std::uint64_t>(-(value + 1)) + 1u : static_cast<std::uint64_t>(value);
    const std::uint64_t b = factor < 0 ? static_cast<std::uint64_t>(-(factor + 1)) + 1u : static_cast<std::uint64_t>(factor);
    const std::uint64_t maxPos = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    const std::uint64_t maxNeg = maxPos + 1u;
    if (a > (neg ? maxNeg : maxPos) / b) {
        return neg ? std::numeric_limits<std::int64_t>::min() : std::numeric_limits<std::int64_t>::max();
    }
    const std::uint64_t p = a * b;
    return neg ? -static_cast<std::int64_t>(p) : static_cast<std::int64_t>(p);
}

std::int64_t satAdd(std::int64_t a, std::int64_t b)
{
    if (b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) return std::numeric_limits<std::int64_t>::max();
    if (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b) return std::numeric_limits<std::int64_t>::min();
    return a + b;
}

std::int64_t satSub(std::int64_t a, std::int64_t b)
{
    if (b == std::numeric_limits<std::int64_t>::min()) {
        return a >= 0 ? std::numeric_limits<std::int64_t>::max() : satAdd(a + std::numeric_limits<std::int64_t>::max(), 1);
    }
    return satAdd(a, -b);
}

// double -> int64 nanosecond, range se bahar clamp (static_cast UB tha)
std::int64_t doubleToNs(double v)
{
    if (std::isnan(v)) return 0;
    const double hi = 9223372036854775807.0;
    const double lo = -9223372036854775808.0;
    if (v >= hi) return std::numeric_limits<std::int64_t>::max();
    if (v <= lo) return std::numeric_limits<std::int64_t>::min();
    return static_cast<std::int64_t>(std::llround(v));
}
} // namespace

Duration Duration::nanoseconds(std::int64_t value) { Duration d; d.nanoseconds_ = value; return d; }
Duration Duration::microseconds(std::int64_t value) { return nanoseconds(satMul(value, kMicro)); }
Duration Duration::milliseconds(std::int64_t value) { return nanoseconds(satMul(value, kMilli)); }
Duration Duration::seconds(std::int64_t value) { return nanoseconds(satMul(value, kSecond)); }
Duration Duration::minutes(std::int64_t value) { return nanoseconds(satMul(value, kMinute)); }
Duration Duration::hours(std::int64_t value) { return nanoseconds(satMul(value, kHour)); }
Duration Duration::days(std::int64_t value) { return nanoseconds(satMul(value, kDay)); }

Duration Duration::fromSeconds(double value)
{
    return nanoseconds(doubleToNs(value * 1e9));
}

double Duration::toMicroseconds() const { return static_cast<double>(nanoseconds_) / 1e3; }
double Duration::toMilliseconds() const { return static_cast<double>(nanoseconds_) / 1e6; }
double Duration::toSeconds() const { return static_cast<double>(nanoseconds_) / 1e9; }
double Duration::toMinutes() const { return static_cast<double>(nanoseconds_) / 6e10; }
double Duration::toHours() const { return static_cast<double>(nanoseconds_) / 3.6e12; }

Duration Duration::parse(const std::string& text)
{
    std::size_t i = 0;
    std::int64_t total = 0;
    bool any = false;
    bool negative = false;

    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    if (i < text.size() && text[i] == '-') {
        negative = true;
        ++i;
    }

    while (i < text.size()) {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
        if (i >= text.size()) break;

        const std::size_t numStart = i;
        int dots = 0;
        while (i < text.size() && (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.')) {
            if (text[i] == '.' && ++dots > 1) throw std::invalid_argument("Duration::parse: galat number");
            ++i;
        }
        if (i == numStart) throw std::invalid_argument("Duration::parse: number expected");

        const std::string numText = text.substr(numStart, i - numStart);
        double value = 0.0;
        try {
            std::size_t used = 0;
            value = std::stod(numText, &used);
            if (used != numText.size()) throw std::invalid_argument("Duration::parse: galat number");
        } catch (const std::invalid_argument&) {
            throw;
        } catch (...) {
            throw std::invalid_argument("Duration::parse: galat number");
        }

        // unit: ascii letters + UTF-8 bytes (µ = C2 B5)
        const std::size_t unitStart = i;
        while (i < text.size()) {
            const unsigned char uc = static_cast<unsigned char>(text[i]);
            if (!std::isalpha(uc) && uc < 0x80) break;
            ++i;
        }
        const std::string unit = text.substr(unitStart, i - unitStart);

        double multiplier = 1e9;   // default: seconds
        if (unit == "ns") multiplier = 1.0;
        else if (unit == "us" || unit == "\xc2\xb5s") multiplier = 1e3;
        else if (unit == "ms") multiplier = 1e6;
        else if (unit == "s" || unit == "sec" || unit.empty()) multiplier = 1e9;
        else if (unit == "m" || unit == "min") multiplier = 60e9;
        else if (unit == "h" || unit == "hr") multiplier = 3600e9;
        else if (unit == "d" || unit == "day") multiplier = 86400e9;
        else throw std::invalid_argument("Duration::parse: galat unit: " + unit);

        total = satAdd(total, doubleToNs(value * multiplier));
        any = true;
    }

    if (!any) throw std::invalid_argument("Duration::parse: khaali text");
    if (negative && total != std::numeric_limits<std::int64_t>::min()) total = -total;
    return nanoseconds(total);
}

std::string Duration::toString() const
{
    if (nanoseconds_ == 0) return "0s";

    const bool negative = nanoseconds_ < 0;
    // INT64_MIN ka negation UB tha — magnitude unsigned me nikaalo
    const std::uint64_t mag = negative
                                  ? static_cast<std::uint64_t>(-(nanoseconds_ + 1)) + 1u
                                  : static_cast<std::uint64_t>(nanoseconds_);

    if (mag < static_cast<std::uint64_t>(kMicro)) return std::to_string(negative ? -static_cast<std::int64_t>(mag) : static_cast<std::int64_t>(mag)) + "ns";
    if (mag < static_cast<std::uint64_t>(kMilli)) {
        const std::int64_t v = static_cast<std::int64_t>(mag / kMicro);
        return std::to_string(negative ? -v : v) + "us";
    }
    if (mag < static_cast<std::uint64_t>(kSecond)) {
        const std::int64_t v = static_cast<std::int64_t>(mag / kMilli);
        return std::to_string(negative ? -v : v) + "ms";
    }

    std::string out;
    std::uint64_t rest = mag;
    const std::uint64_t days = rest / static_cast<std::uint64_t>(kDay);
    rest %= static_cast<std::uint64_t>(kDay);
    const std::uint64_t hours = rest / static_cast<std::uint64_t>(kHour);
    rest %= static_cast<std::uint64_t>(kHour);
    const std::uint64_t minutes = rest / static_cast<std::uint64_t>(kMinute);
    rest %= static_cast<std::uint64_t>(kMinute);
    const std::uint64_t seconds = rest / static_cast<std::uint64_t>(kSecond);
    const std::uint64_t subNs = rest % static_cast<std::uint64_t>(kSecond);

    if (days > 0) out += std::to_string(days) + "d ";
    if (hours > 0) out += std::to_string(hours) + "h ";
    if (minutes > 0) out += std::to_string(minutes) + "m ";
    if (seconds > 0) out += std::to_string(seconds) + "s";
    if (subNs > 0) {
        // pehle >= 1s par sub-second hissa chupchap ud jata tha (1500ms -> "1s")
        if (!out.empty()) out += " ";
        if (subNs % static_cast<std::uint64_t>(kMilli) == 0) out += std::to_string(subNs / static_cast<std::uint64_t>(kMilli)) + "ms";
        else if (subNs % static_cast<std::uint64_t>(kMicro) == 0) out += std::to_string(subNs / static_cast<std::uint64_t>(kMicro)) + "us";
        else out += std::to_string(subNs) + "ns";
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    if (out.empty()) out = "0s";
    return negative ? "-" + out : out;
}

Duration Duration::operator+(const Duration& other) const { return nanoseconds(satAdd(nanoseconds_, other.nanoseconds_)); }
Duration Duration::operator-(const Duration& other) const { return nanoseconds(satSub(nanoseconds_, other.nanoseconds_)); }
Duration Duration::operator*(double factor) const
{
    if (std::isnan(factor)) return nanoseconds(0);
    return nanoseconds(doubleToNs(static_cast<double>(nanoseconds_) * factor));
}
Duration& Duration::operator+=(const Duration& other) { nanoseconds_ = satAdd(nanoseconds_, other.nanoseconds_); return *this; }
Duration& Duration::operator-=(const Duration& other) { nanoseconds_ = satSub(nanoseconds_, other.nanoseconds_); return *this; }

} // namespace nova
