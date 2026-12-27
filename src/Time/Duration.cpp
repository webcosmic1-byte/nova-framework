// ============================================================
//  nova::Duration — implementation
// ============================================================

#include <nova/Time/Duration.hpp>

#include <cctype>
#include <cmath>
#include <stdexcept>

namespace nova {

namespace {
const std::int64_t kMicro = 1000;
const std::int64_t kMilli = 1000 * kMicro;
const std::int64_t kSecond = 1000 * kMilli;
const std::int64_t kMinute = 60 * kSecond;
const std::int64_t kHour = 60 * kMinute;
const std::int64_t kDay = 24 * kHour;
} // namespace

Duration Duration::nanoseconds(std::int64_t value) { Duration d; d.nanoseconds_ = value; return d; }
Duration Duration::microseconds(std::int64_t value) { return nanoseconds(value * kMicro); }
Duration Duration::milliseconds(std::int64_t value) { return nanoseconds(value * kMilli); }
Duration Duration::seconds(std::int64_t value) { return nanoseconds(value * kSecond); }
Duration Duration::minutes(std::int64_t value) { return nanoseconds(value * kMinute); }
Duration Duration::hours(std::int64_t value) { return nanoseconds(value * kHour); }
Duration Duration::days(std::int64_t value) { return nanoseconds(value * kDay); }

Duration Duration::fromSeconds(double value)
{
    return nanoseconds(static_cast<std::int64_t>(std::llround(value * 1e9)));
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
        while (i < text.size() && (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.')) ++i;
        if (i == numStart) throw std::invalid_argument("Duration::parse: number expected");

        const double value = std::stod(text.substr(numStart, i - numStart));

        const std::size_t unitStart = i;
        while (i < text.size() && std::isalpha(static_cast<unsigned char>(text[i]))) ++i;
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

        total += static_cast<std::int64_t>(std::llround(value * multiplier));
        any = true;
    }

    if (!any) throw std::invalid_argument("Duration::parse: khaali text");
    return nanoseconds(negative ? -total : total);
}

std::string Duration::toString() const
{
    if (nanoseconds_ == 0) return "0s";

    const bool negative = nanoseconds_ < 0;
    std::int64_t rest = negative ? -nanoseconds_ : nanoseconds_;

    if (rest < kMicro) return std::to_string(negative ? -rest : rest) + "ns";
    if (rest < kMilli) {
        return std::to_string(negative ? -rest / kMicro : rest / kMicro) + "us";
    }
    if (rest < kSecond) {
        return std::to_string(negative ? -rest / kMilli : rest / kMilli) + "ms";
    }

    std::string out;
    const std::int64_t days = rest / kDay;
    rest %= kDay;
    const std::int64_t hours = rest / kHour;
    rest %= kHour;
    const std::int64_t minutes = rest / kMinute;
    rest %= kMinute;
    const std::int64_t seconds = rest / kSecond;

    if (days > 0) out += std::to_string(days) + "d ";
    if (hours > 0) out += std::to_string(hours) + "h ";
    if (minutes > 0) out += std::to_string(minutes) + "m ";
    if (seconds > 0) out += std::to_string(seconds) + "s ";
    if (!out.empty() && out.back() == ' ') out.pop_back();
    if (out.empty()) out = "0s";
    return negative ? "-" + out : out;
}

Duration Duration::operator+(const Duration& other) const { return nanoseconds(nanoseconds_ + other.nanoseconds_); }
Duration Duration::operator-(const Duration& other) const { return nanoseconds(nanoseconds_ - other.nanoseconds_); }
Duration Duration::operator*(double factor) const
{
    return nanoseconds(static_cast<std::int64_t>(std::llround(static_cast<double>(nanoseconds_) * factor)));
}
Duration& Duration::operator+=(const Duration& other) { nanoseconds_ += other.nanoseconds_; return *this; }
Duration& Duration::operator-=(const Duration& other) { nanoseconds_ -= other.nanoseconds_; return *this; }

} // namespace nova
