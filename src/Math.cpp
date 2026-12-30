#include <nova/Math.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace nova {
namespace {

constexpr double kPi      = 3.14159265358979323846;
constexpr double kE       = 2.71828182845904523536;
constexpr double kLn2     = 0.69314718055994530942;
constexpr double kLn10    = 2.30258509299404568402;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

enum class RoundMode { Nearest, Up, Down, TowardZero };

// Rounds `x` to `places` decimal places using the requested mode.
//
// Pehle `x * pow(10, places)` karke round karte the -> 1.005*100 binary me
// 100.4999... banta hai (1.00), aur places > 308 pe pow() inf -> NaN.
// Ab x ka shortest decimal text (to_chars) lete hain aur usko digits par
// round karte hain, phir wapas double me.
double roundToPlaces(double x, int places, RoundMode mode) {
    if (!std::isfinite(x) || x == 0.0) return x;
    if (places > 308) return x;                                  // double ke liye no-op
    if (places < -308) return std::copysign(0.0, x);             // step 10^308 se bada -> 0

    // shortest round-trip decimal text: "1.005", "1e+20", ...
    char buf[64];
    const auto res = std::to_chars(buf, buf + sizeof(buf), x);
    if (res.ec != std::errc()) return x;
    const std::string text(buf, res.ptr);

    std::size_t i = 0;
    bool neg = false;
    if (i < text.size() && (text[i] == '-' || text[i] == '+')) {
        neg = (text[i] == '-');
        ++i;
    }
    std::string digits;
    int exp10 = 0;
    bool seenDot = false;
    for (; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch == '.') { seenDot = true; continue; }
        if (ch == 'e' || ch == 'E') {
            try { exp10 += std::stoi(text.substr(i + 1)); } catch (...) { return x; }
            break;
        }
        digits.push_back(ch);
        if (seenDot) --exp10;
    }
    if (digits.empty()) return x;

    // value = digits * 10^exp10; `places` decimal tak round karna = digits ke
    // aakhri (exp10 + places) digits hataana (agar ye negative ho).
    const int drop = -(exp10 + places);
    if (drop <= 0) return x;                                     // already exact

    std::string kept = digits;
    std::string dropped;
    if (static_cast<std::size_t>(drop) >= kept.size()) {
        dropped = kept;
        kept.assign(kept.size(), '0');
    } else {
        dropped = kept.substr(kept.size() - static_cast<std::size_t>(drop));
        kept.resize(kept.size() - static_cast<std::size_t>(drop));
    }

    bool roundUp = false;
    bool anyDropped = false;
    for (const char ch : dropped) {
        if (ch != '0') { anyDropped = true; break; }
    }
    switch (mode) {
        case RoundMode::Nearest: {
            // half away from zero (std::round jaisa hi)
            if (!dropped.empty()) {
                const char first = dropped[0];
                if (first > '5') roundUp = true;
                else if (first == '5') {
                    bool restNonZero = false;
                    for (std::size_t k = 1; k < dropped.size(); ++k) {
                        if (dropped[k] != '0') { restNonZero = true; break; }
                    }
                    roundUp = true;   // exactly half bhi away from zero jata hai
                    (void)restNonZero;
                }
            }
            break;
        }
        case RoundMode::Up:         roundUp = anyDropped && !neg; break;  // ceil
        case RoundMode::Down:       roundUp = anyDropped && neg;  break;  // floor
        case RoundMode::TowardZero: roundUp = false; break;
    }

    if (roundUp) {
        // kept me 1 add karo (decimal string increment)
        int carry = 1;
        for (std::size_t k = kept.size(); k-- > 0 && carry; ) {
            const int d = (kept[k] - '0') + carry;
            kept[k] = static_cast<char>('0' + (d % 10));
            carry = d / 10;
        }
        if (carry) kept.insert(kept.begin(), '1');
    }

    // kept * 10^(-places) -> wapas double
    std::string out = kept;
    out += 'e';
    out += std::to_string(-places);
    double result = 0.0;
    try { result = std::stod(out); } catch (...) { return x; }
    return neg ? -result : result;
}

// F(0) = 0, F(1) = 1, F(n) = F(n-1) + F(n-2). Negative n -> 0.
// F(1475) is the last one that fits in a double; F(1476) is already inf.
double fibonacciValue(long long n) {
    if (n < 0) return 0.0;
    if (n > 1475) return std::numeric_limits<double>::infinity();
    double a = 0.0, b = 1.0;
    for (long long i = 0; i < n; ++i) {
        const double t = a + b;
        a = b;
        b = t;
    }
    return a;
}

// (a * b) % m without overflow, for m < 2^63 (no __int128, so MSVC works too).
unsigned long long mulMod(unsigned long long a, unsigned long long b, unsigned long long m) {
    unsigned long long res = 0;
    a %= m;
    while (b > 0) {
        if (b & 1ULL) res = (res + a) % m;
        a = (a + a) % m;
        b >>= 1;
    }
    return res;
}

unsigned long long powMod(unsigned long long a, unsigned long long e, unsigned long long m) {
    unsigned long long res = 1ULL % m;
    a %= m;
    while (e > 0) {
        if (e & 1ULL) res = mulMod(res, a, m);
        a = mulMod(a, a, m);
        e >>= 1;
    }
    return res;
}

// Deterministic Miller-Rabin: exact for every 64-bit integer, and fast even
// for values like 1e18 where trial division would never finish.
bool isPrimeValue(long long n) {
    if (n < 2) return false;

    static const unsigned long long smallPrimes[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
    for (unsigned long long p : smallPrimes) {
        if (static_cast<unsigned long long>(n) == p) return true;
        if (n % static_cast<long long>(p) == 0) return false;
    }

    const unsigned long long un = static_cast<unsigned long long>(n);
    unsigned long long d = un - 1;
    int s = 0;
    while ((d & 1ULL) == 0) {
        d >>= 1;
        ++s;
    }

    static const unsigned long long bases[] = {2, 325, 9375, 28178, 450775, 9780504, 1795265022};
    for (unsigned long long a : bases) {
        const unsigned long long base = a % un;
        if (base == 0) continue;

        unsigned long long x = powMod(base, d, un);
        if (x == 1ULL || x == un - 1) continue;

        bool composite = true;
        for (int r = 1; r < s; ++r) {
            x = mulMod(x, x, un);
            if (x == un - 1) {
                composite = false;
                break;
            }
        }
        if (composite) return false;
    }
    return true;
}

// Smallest prime strictly greater than n.
double nextPrimeValue(long long n) {
    if (n < 2) return 2.0;
    if (n > LLONG_MAX - 1000000) return 0.0;   // no room left to search safely
    long long p = n + 1;
    if (p > 2 && p % 2 == 0) ++p;
    while (!isPrimeValue(p)) p += 2;
    return static_cast<double>(p);
}

// Largest prime strictly less than n (0 when none exists).
double prevPrimeValue(long long n) {
    if (n <= 2) return 0.0;
    long long p = n - 1;
    if (p > 2 && p % 2 == 0) --p;
    while (p >= 2 && !isPrimeValue(p)) {
        --p;
        if (p > 2 && p % 2 == 0) --p;
    }
    return p >= 2 ? static_cast<double>(p) : 0.0;
}

// Shared random engine: seeded once from the system clock, re-seedable via srand().
std::mt19937& randomEngine() {
    static std::mt19937 engine(static_cast<std::uint32_t>(
        std::chrono::system_clock::now().time_since_epoch().count()));
    return engine;
}

// Deterministic hash-style noise in [0, 1) derived from x.
double valueNoise(double x) {
    if (!std::isfinite(x)) return 0.0;
    const double reduced = std::fmod(x, 256.0);        // keeps x*12.9898 finite for huge x
    const double s = std::sin(reduced * 12.9898) * 43758.5453;
    const double f = s - std::floor(s);
    return (f >= 0.0 && f < 1.0) ? f : 0.0;            // always in [0, 1)
}

// 1-D gradient (Perlin) noise, roughly in [-1, 1].
double fadeCurve(double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }

double gradient1(int hash, double x) { return (hash & 1) ? x : -x; }

double perlinNoise(double x) {
    static const std::vector<int> perm = [] {
        std::vector<int> p(256);
        for (int i = 0; i < 256; ++i) p[i] = i;
        std::mt19937 gen(0xC0FFEEu);
        std::shuffle(p.begin(), p.end(), gen);
        return p;
    }();

    const double xf = x - std::floor(x);
    const int xi = static_cast<int>(std::fmod(std::floor(x), 256.0)) & 255;
    const double n0 = gradient1(perm[xi], xf);
    const double n1 = gradient1(perm[(xi + 1) & 255], xf - 1.0);
    const double u = fadeCurve(xf);
    return n0 + u * (n1 - n0);
}

double bounceOut(double t) {
    const double n1 = 7.5625, d1 = 2.75;
    if (t < 1.0 / d1) {
        return n1 * t * t;
    } else if (t < 2.0 / d1) {
        t -= 1.5 / d1;
        return n1 * t * t + 0.75;
    } else if (t < 2.5 / d1) {
        t -= 2.25 / d1;
        return n1 * t * t + 0.9375;
    }
    t -= 2.625 / d1;
    return n1 * t * t + 0.984375;
}

double elasticOut(double t) {
    if (t == 0.0 || t == 1.0) return t;
    const double c4 = (2.0 * kPi) / 3.0;
    return std::pow(2.0, -10.0 * t) * std::sin((t * 10.0 - 0.75) * c4) + 1.0;
}

double backOut(double t) {
    const double c1 = 1.70158;
    const double c3 = c1 + 1.0;
    const double u = t - 1.0;
    return 1.0 + c3 * u * u * u + c1 * u * u;
}

// double -> long long, without undefined behaviour.
// Out-of-range values are clamped; NaN becomes 0.
// LLONG_MIN is never returned, so std::gcd/std::lcm stay safe.
long long toLongLongSafe(double x) {
    if (std::isnan(x)) return 0;
    const double two63 = 9223372036854775808.0;   // 2^63, exactly representable
    if (x >= two63) return LLONG_MAX;
    if (x <= -two63) return -LLONG_MAX;
    return static_cast<long long>(x);
}

// double -> int, without undefined behaviour (out-of-range values clamped).
int toIntSafe(double x) {
    if (std::isnan(x)) return 0;
    if (x >= 2147483647.0) return 2147483647;
    if (x <= -2147483648.0) return INT_MIN;   // INT_MIN = -2147483648 (pehle -2147483647 par clamp)
    return static_cast<int>(x);
}

} // namespace

// ------------------------------------------------------------
//  1-50   Arithmetic, roots, logs, trig, rounding, percentages
// ------------------------------------------------------------

Math& Math::add(double v) {
    value += v;
    return *this;
}

Math& Math::subtract(double v) {
    value -= v;
    return *this;
}

Math& Math::multiply(double v) {
    value *= v;
    return *this;
}

Math& Math::divide(double v) {
    if (v == 0.0) throw std::domain_error("nova::Math::divide: division by zero");
    value /= v;
    return *this;
}

Math& Math::power(double exp) {
    value = std::pow(value, exp);
    return *this;
}

Math& Math::sqrt() {
    value = std::sqrt(value);
    return *this;
}

Math& Math::cbrt() {
    value = std::cbrt(value);
    return *this;
}

Math& Math::abs() {
    value = std::fabs(value);
    return *this;
}

Math& Math::fabs() {
    value = std::fabs(value);
    return *this;
}

Math& Math::floor() {
    value = std::floor(value);
    return *this;
}

Math& Math::ceil() {
    value = std::ceil(value);
    return *this;
}

Math& Math::round() {
    value = std::round(value);
    return *this;
}

Math& Math::trunc() {
    value = std::trunc(value);
    return *this;
}

Math& Math::exp() {
    value = std::exp(value);
    return *this;
}

Math& Math::log() {
    value = std::log(value);
    return *this;
}

Math& Math::log10() {
    value = std::log10(value);
    return *this;
}

Math& Math::log2() {
    value = std::log2(value);
    return *this;
}

Math& Math::log(double base) {
    if (base <= 0.0 || base == 1.0)
        throw std::domain_error("nova::Math::log: base must be > 0 and != 1");
    value = std::log(value) / std::log(base);
    return *this;
}

Math& Math::sin() {
    value = std::sin(value);
    return *this;
}

Math& Math::cos() {
    value = std::cos(value);
    return *this;
}

Math& Math::tan() {
    value = std::tan(value);
    return *this;
}

Math& Math::asin() {
    value = std::asin(value);
    return *this;
}

Math& Math::acos() {
    value = std::acos(value);
    return *this;
}

Math& Math::atan() {
    value = std::atan(value);
    return *this;
}

Math& Math::atan2(double y) {
    value = std::atan2(value, y);
    return *this;
}

Math& Math::sinh() {
    value = std::sinh(value);
    return *this;
}

Math& Math::cosh() {
    value = std::cosh(value);
    return *this;
}

Math& Math::tanh() {
    value = std::tanh(value);
    return *this;
}

Math& Math::asinh() {
    value = std::asinh(value);
    return *this;
}

Math& Math::acosh() {
    value = std::acosh(value);
    return *this;
}

Math& Math::atanh() {
    value = std::atanh(value);
    return *this;
}

Math& Math::hypot(double y) {
    value = std::hypot(value, y);
    return *this;
}

Math& Math::fmod(double y) {
    if (y == 0.0) throw std::domain_error("nova::Math::fmod: division by zero");
    value = std::fmod(value, y);
    return *this;
}

Math& Math::remainder(double y) {
    if (y == 0.0) throw std::domain_error("nova::Math::remainder: division by zero");
    value = std::remainder(value, y);
    return *this;
}

Math& Math::fmax(double v) {
    value = std::fmax(value, v);
    return *this;
}

Math& Math::fmin(double v) {
    value = std::fmin(value, v);
    return *this;
}

Math& Math::square() {
    value *= value;
    return *this;
}

Math& Math::cube() {
    value = value * value * value;
    return *this;
}

Math& Math::reciprocal() {
    if (value == 0.0) throw std::domain_error("nova::Math::reciprocal: division by zero");
    value = 1.0 / value;
    return *this;
}

Math& Math::negate() {
    value = -value;
    return *this;
}

Math& Math::positive() {
    value = std::fabs(value);
    return *this;
}

Math& Math::mod(double v) {
    if (v == 0.0) throw std::domain_error("nova::Math::mod: division by zero");
    value = std::fmod(value, v);
    return *this;
}

Math& Math::addInt(int v) {
    value += static_cast<double>(v);
    return *this;
}

Math& Math::subtractInt(int v) {
    value -= static_cast<double>(v);
    return *this;
}

Math& Math::multiplyInt(int v) {
    value *= static_cast<double>(v);
    return *this;
}

Math& Math::divideInt(int v) {
    if (v == 0) throw std::domain_error("nova::Math::divideInt: division by zero");
    value /= static_cast<double>(v);
    return *this;
}

Math& Math::percent(double p) {
    value = value * p / 100.0;
    return *this;
}

Math& Math::percentageOf(double total) {
    value = (total == 0.0) ? 0.0 : value / total * 100.0;
    return *this;
}

Math& Math::percentChange(double oldV) {
    value = (oldV == 0.0) ? 0.0 : (value - oldV) / oldV * 100.0;
    return *this;
}

Math& Math::increase(double p) {
    value *= 1.0 + p / 100.0;
    return *this;
}

// ------------------------------------------------------------
//  51-100  Clamping, interpolation, angle/unit conversion, gamma & error fns
// ------------------------------------------------------------

Math& Math::decrease(double p) {
    value *= 1.0 - p / 100.0;
    return *this;
}

Math& Math::clamp(double min, double max) {
    if (min > max) std::swap(min, max);
    value = std::clamp(value, min, max);
    return *this;
}

Math& Math::min(double v) {
    value = std::min(value, v);
    return *this;
}

Math& Math::max(double v) {
    value = std::max(value, v);
    return *this;
}

Math& Math::lerp(double target, double t) {
    value = value + (target - value) * t;
    return *this;
}

Math& Math::inverseLerp(double a, double b) {
    value = (b == a) ? 0.0 : (value - a) / (b - a);
    return *this;
}

Math& Math::map(double inMin, double inMax, double outMin, double outMax) {
    if (inMax == inMin) value = outMin;
    else value = outMin + (value - inMin) * (outMax - outMin) / (inMax - inMin);
    return *this;
}

Math& Math::remap(double inMin, double inMax, double outMin, double outMax) {
    if (inMax == inMin) value = outMin;
    else value = outMin + (value - inMin) * (outMax - outMin) / (inMax - inMin);
    return *this;
}

Math& Math::smoothstep(double edge0, double edge1) {
    if (edge1 == edge0) value = (value < edge0) ? 0.0 : 1.0;
    else {
        const double t = std::clamp((value - edge0) / (edge1 - edge0), 0.0, 1.0);
        value = t * t * (3.0 - 2.0 * t);
    }
    return *this;
}

Math& Math::normalize(double min, double max) {
    value = (max == min) ? 0.0 : (value - min) / (max - min);
    return *this;
}

Math& Math::sign() {
    value = (value > 0.0) ? 1.0 : ((value < 0.0) ? -1.0 : 0.0);
    return *this;
}

Math& Math::signum() {
    value = (value > 0.0) ? 1.0 : ((value < 0.0) ? -1.0 : 0.0);
    return *this;
}

Math& Math::isPositive() {
    value = (value > 0.0) ? 1.0 : 0.0;
    return *this;
}

Math& Math::isNegative() {
    value = (value < 0.0) ? 1.0 : 0.0;
    return *this;
}

Math& Math::isZero() {
    value = (value == 0.0) ? 1.0 : 0.0;
    return *this;
}

Math& Math::isEven() {
    const bool whole = std::isfinite(value) && std::floor(value) == value;
    value = (whole && std::fmod(value, 2.0) == 0.0) ? 1.0 : 0.0;
    return *this;
}

Math& Math::isOdd() {
    const bool whole = std::isfinite(value) && std::floor(value) == value;
    value = (whole && std::fmod(value, 2.0) != 0.0) ? 1.0 : 0.0;
    return *this;
}

Math& Math::isInteger() {
    value = (std::isfinite(value) && std::floor(value) == value) ? 1.0 : 0.0;
    return *this;
}

Math& Math::toRadians() {
    value *= kDegToRad;
    return *this;
}

Math& Math::toDegrees() {
    value *= kRadToDeg;
    return *this;
}

Math& Math::deg2rad() {
    value *= kDegToRad;
    return *this;
}

Math& Math::rad2deg() {
    value *= kRadToDeg;
    return *this;
}

Math& Math::factorial() {
    if (value < 0.0 || std::floor(value) != value)
        throw std::domain_error("nova::Math::factorial: requires a non-negative integer");
    if (value > 170.0) {                       // 171! no longer fits in a double
        value = std::numeric_limits<double>::infinity();
        return *this;
    }
    const int n = static_cast<int>(value);
    double r = 1.0;
    for (int i = 2; i <= n; ++i) r *= static_cast<double>(i);
    value = r;
    return *this;
}

Math& Math::gamma() {
    value = std::tgamma(value);
    return *this;
}

Math& Math::tgamma() {
    value = std::tgamma(value);
    return *this;
}

Math& Math::lgamma() {
    value = std::lgamma(value);
    return *this;
}

Math& Math::erf() {
    value = std::erf(value);
    return *this;
}

Math& Math::erfc() {
    value = std::erfc(value);
    return *this;
}

Math& Math::exp2() {
    value = std::exp2(value);
    return *this;
}

Math& Math::exp10() {
    value = std::pow(10.0, value);
    return *this;
}

Math& Math::expm1() {
    value = std::expm1(value);
    return *this;
}

Math& Math::log1p() {
    value = std::log1p(value);
    return *this;
}

Math& Math::logb() {
    value = std::logb(value);
    return *this;
}

Math& Math::cbrtRoot() {
    value = std::cbrt(value);
    return *this;
}

Math& Math::root(double n) {
    if (n == 0.0) throw std::domain_error("nova::Math::root: root degree cannot be 0");
    value = std::pow(value, 1.0 / n);
    return *this;
}

Math& Math::nthRoot(double n) {
    if (n == 0.0) throw std::domain_error("nova::Math::nthRoot: root degree cannot be 0");
    value = std::pow(value, 1.0 / n);
    return *this;
}

Math& Math::pow10(double exp) {
    value = std::pow(10.0, exp);
    return *this;
}

Math& Math::pow2() {
    value = value * value;
    return *this;
}

Math& Math::pow3() {
    value = value * value * value;
    return *this;
}

Math& Math::powN(int n) {
    value = std::pow(value, static_cast<double>(n));
    return *this;
}

Math& Math::sqrtAbs() {
    value = std::sqrt(std::fabs(value));
    return *this;
}

Math& Math::ln() {
    value = std::log(value);
    return *this;
}

Math& Math::logBase(double base) {
    if (base <= 0.0 || base == 1.0)
        throw std::domain_error("nova::Math::logBase: base must be > 0 and != 1");
    value = std::log(value) / std::log(base);
    return *this;
}

Math& Math::antilog(double base) {
    value = std::pow(base, value);
    return *this;
}

Math& Math::gcd(double v) {
    const long long a = toLongLongSafe(std::round(value));
    const long long b = toLongLongSafe(std::round(v));
    value = static_cast<double>(std::gcd(a, b));
    return *this;
}

Math& Math::lcm(double v) {
    const long long a = toLongLongSafe(std::round(value));
    const long long b = toLongLongSafe(std::round(v));
    if (a == 0 || b == 0) {
        value = 0.0;
        return *this;
    }
    const long long g = std::gcd(a, b);
    const long long absB = (b < 0) ? -b : b;
    const long long q = a / g;
    const long long absQ = (q < 0) ? -q : q;   // a negative a must not skip the guard
    if (absQ > LLONG_MAX / absB) {             // would overflow: std::lcm would be UB
        value = std::numeric_limits<double>::infinity();
        return *this;
    }
    value = static_cast<double>(std::lcm(a, b));
    return *this;
}

Math& Math::average(double v) {
    value = (value + v) / 2.0;
    return *this;
}

Math& Math::sum(double v) {
    value += v;
    return *this;
}

Math& Math::product(double v) {
    value *= v;
    return *this;
}

Math& Math::diff(double v) {
    value -= v;
    return *this;
}

// ------------------------------------------------------------
//  101-150  Percent helpers, rounding to places, inverses, constants, C99 extras
// ------------------------------------------------------------

Math& Math::addPercent(double p) {
    value *= 1.0 + p / 100.0;
    return *this;
}

Math& Math::subPercent(double p) {
    value *= 1.0 - p / 100.0;
    return *this;
}

Math& Math::mulPercent(double p) {
    value = value * p / 100.0;
    return *this;
}

Math& Math::divPercent(double p) {
    if (p == 0.0) throw std::domain_error("nova::Math::divPercent: division by zero");
    value = value / (p / 100.0);
    return *this;
}

Math& Math::roundTo(int places) {
    value = roundToPlaces(value, places, RoundMode::Nearest);
    return *this;
}

Math& Math::ceilTo(int places) {
    value = roundToPlaces(value, places, RoundMode::Up);
    return *this;
}

Math& Math::floorTo(int places) {
    value = roundToPlaces(value, places, RoundMode::Down);
    return *this;
}

Math& Math::truncTo(int places) {
    value = roundToPlaces(value, places, RoundMode::TowardZero);
    return *this;
}

Math& Math::snap(double step) {
    if (step != 0.0) value = std::round(value / step) * step;
    return *this;
}

Math& Math::wrap(double min, double max) {
    if (min > max) std::swap(min, max);
    const double range = max - min;
    if (range == 0.0) {
        value = min;
    } else {
        double r = std::fmod(value - min, range);
        if (r < 0.0) r += range;
        value = min + r;
    }
    return *this;
}

Math& Math::angleWrap() {
    const double twoPi = 2.0 * kPi;
    value = std::fmod(value + kPi, twoPi);
    if (value < 0.0) value += twoPi;
    value -= kPi;
    return *this;
}

Math& Math::distanceTo(double v) {
    value = std::fabs(value - v);
    return *this;
}

Math& Math::absDiff(double v) {
    value = std::fabs(value - v);
    return *this;
}

Math& Math::squared() {
    value *= value;
    return *this;
}

Math& Math::cubed() {
    value = value * value * value;
    return *this;
}

Math& Math::inv() {
    if (value == 0.0) throw std::domain_error("nova::Math::inv: division by zero");
    value = 1.0 / value;
    return *this;
}

Math& Math::invSquare() {
    if (value == 0.0) throw std::domain_error("nova::Math::invSquare: division by zero");
    value = 1.0 / (value * value);
    return *this;
}

Math& Math::invCube() {
    if (value == 0.0) throw std::domain_error("nova::Math::invCube: division by zero");
    value = 1.0 / (value * value * value);
    return *this;
}

Math& Math::expNeg() {
    value = std::exp(-value);
    return *this;
}

Math& Math::logNeg() {
    value = std::log(-value);
    return *this;
}

Math& Math::sinDeg() {
    value = std::sin(value * kDegToRad);
    return *this;
}

Math& Math::cosDeg() {
    value = std::cos(value * kDegToRad);
    return *this;
}

Math& Math::tanDeg() {
    value = std::tan(value * kDegToRad);
    return *this;
}

Math& Math::asinDeg() {
    value = std::asin(value) * kRadToDeg;
    return *this;
}

Math& Math::acosDeg() {
    value = std::acos(value) * kRadToDeg;
    return *this;
}

Math& Math::atanDeg() {
    value = std::atan(value) * kRadToDeg;
    return *this;
}

Math& Math::sinhDeg() {
    value = std::sinh(value * kDegToRad);
    return *this;
}

Math& Math::coshDeg() {
    value = std::cosh(value * kDegToRad);
    return *this;
}

Math& Math::degrees() {
    value *= kRadToDeg;
    return *this;
}

Math& Math::radians() {
    value *= kDegToRad;
    return *this;
}

Math& Math::pi() {
    value = kPi;
    return *this;
}

Math& Math::e() {
    value = kE;
    return *this;
}

Math& Math::tau() {
    value = 2.0 * kPi;
    return *this;
}

Math& Math::phi() {
    value = (1.0 + std::sqrt(5.0)) / 2.0;
    return *this;
}

Math& Math::ln2() {
    value = kLn2;
    return *this;
}

Math& Math::log10e() {
    value = std::log10(kE);
    return *this;
}

Math& Math::ln10() {
    value = kLn10;
    return *this;
}

Math& Math::hypot3(double y, double z) {
    value = std::hypot(value, y, z);
    return *this;
}

Math& Math::hypotN(double y, double z, double w) {
    // square karne se 1e154 se bade values pe +inf aa jata tha; std::hypot chain karo
    value = std::hypot(std::hypot(std::hypot(value, y), z), w);
    return *this;
}

Math& Math::fdim(double v) {
    value = std::fdim(value, v);
    return *this;
}

Math& Math::fma(double y, double z) {
    value = std::fma(value, y, z);
    return *this;
}

Math& Math::scalb(double n) {
    value = std::scalbn(value, toIntSafe(n));
    return *this;
}

Math& Math::scalbn(int n) {
    value = std::scalbn(value, n);
    return *this;
}

Math& Math::nextafter(double v) {
    value = std::nextafter(value, v);
    return *this;
}

Math& Math::copysign(double v) {
    value = std::copysign(value, v);
    return *this;
}

Math& Math::isnanCheck() {
    value = std::isnan(value) ? 1.0 : 0.0;
    return *this;
}

Math& Math::isinfCheck() {
    value = std::isinf(value) ? 1.0 : 0.0;
    return *this;
}

Math& Math::isfiniteCheck() {
    value = std::isfinite(value) ? 1.0 : 0.0;
    return *this;
}

Math& Math::finite() {
    value = std::isfinite(value) ? 1.0 : 0.0;
    return *this;
}

Math& Math::ceilDiv(double v) {
    if (v == 0.0) throw std::domain_error("nova::Math::ceilDiv: division by zero");
    value = std::ceil(value / v);
    return *this;
}

// ------------------------------------------------------------
//  151-200  Division/mod helpers, statistics, distributions, primes, easing, misc
// ------------------------------------------------------------

Math& Math::floorDiv(double v) {
    if (v == 0.0) throw std::domain_error("nova::Math::floorDiv: division by zero");
    value = std::floor(value / v);
    return *this;
}

Math& Math::modPositive(double v) {
    if (v == 0.0) throw std::domain_error("nova::Math::modPositive: division by zero");
    double r = std::fmod(value, v);
    if (r < 0.0) r += std::fabs(v);
    value = r;
    return *this;
}

Math& Math::euclideanMod(double v) {
    if (v == 0.0) throw std::domain_error("nova::Math::euclideanMod: division by zero");
    double r = std::fmod(value, v);
    if (r < 0.0) r += std::fabs(v);
    value = r;
    return *this;
}

Math& Math::harmonic(double v) {
    // 2*a*b/(a+b) bade operands par overflow karta tha -> reciprocal form
    if (value == 0.0 || v == 0.0) { value = 0.0; return *this; }
    const double inv = 1.0 / value + 1.0 / v;
    value = (inv == 0.0) ? 0.0 : 2.0 / inv;
    return *this;
}

Math& Math::geometric(double v) {
    // sqrt(a*b) overflow -> sqrt(|a|)*sqrt(|b|). fabs dono par lagane se sign
    // ud jaata tha: (-4).geometric(-9) 6 deta tha jabki sahi jawab -6 hai, aur
    // mixed signs ka koi real geometric mean nahi hota (NaN).
    const double magnitude = std::sqrt(std::fabs(value)) * std::sqrt(std::fabs(v));
    if ((value < 0.0) != (v < 0.0)) {
        value = std::numeric_limits<double>::quiet_NaN();
    } else if (value < 0.0) {
        value = -magnitude;      // dono negative
    } else {
        value = magnitude;
    }
    return *this;
}

Math& Math::quadratic(double a, double b) {
    value = a * value * value + b * value;
    return *this;
}

Math& Math::cubic(double a, double b, double c) {
    value = a * value * value * value + b * value * value + c * value;
    return *this;
}

Math& Math::sigmoid() {
    value = 1.0 / (1.0 + std::exp(-value));
    return *this;
}

Math& Math::softplus() {
    if (value > 0.0) value = value + std::log1p(std::exp(-value));
    else value = std::log1p(std::exp(value));
    return *this;
}

Math& Math::softsign() {
    value = value / (1.0 + std::fabs(value));
    return *this;
}

Math& Math::tanhInv() {
    value = std::atanh(value);
    return *this;
}

Math& Math::logistic(double k) {
    value = 1.0 / (1.0 + std::exp(-k * value));
    return *this;
}

Math& Math::gaussian(double mu, double sigma) {
    if (sigma == 0.0) throw std::domain_error("nova::Math::gaussian: sigma cannot be 0");
    {
        const double z = (value - mu) / sigma;
        value = std::exp(-0.5 * z * z) / (sigma * std::sqrt(2.0 * kPi));
    }
    return *this;
}

Math& Math::bellCurve(double mu, double sigma) {
    if (sigma == 0.0) throw std::domain_error("nova::Math::bellCurve: sigma cannot be 0");
    {
        const double z = (value - mu) / sigma;
        value = std::exp(-0.5 * z * z) / (sigma * std::sqrt(2.0 * kPi));
    }
    return *this;
}

Math& Math::poisson(double lambda) {
    if (lambda < 0.0) throw std::domain_error("nova::Math::poisson: lambda cannot be negative");
    if (lambda == 0.0) value = (value == 0.0) ? 1.0 : 0.0;
    else value = std::exp(-lambda + value * std::log(lambda) - std::lgamma(value + 1.0));
    return *this;
}

Math& Math::binomial(double n, double k) {
    // tgamma(n+1) n >= 171 pe +inf -> inf/inf = NaN. lgamma se log-space me karo.
    value = (n < 0.0 || k < 0.0 || k > n)
                ? 0.0
                : std::exp(std::lgamma(n + 1.0) - std::lgamma(k + 1.0) - std::lgamma(n - k + 1.0));
    return *this;
}

Math& Math::permute(double n, double r) {
    value = (n < 0.0 || r < 0.0 || r > n)
                ? 0.0
                : std::exp(std::lgamma(n + 1.0) - std::lgamma(n - r + 1.0));
    return *this;
}

Math& Math::combine(double n, double r) {
    value = (n < 0.0 || r < 0.0 || r > n)
                ? 0.0
                : std::exp(std::lgamma(n + 1.0) - std::lgamma(r + 1.0) - std::lgamma(n - r + 1.0));
    return *this;
}

Math& Math::fib() {
    value = fibonacciValue(toLongLongSafe(std::round(value)));
    return *this;
}

Math& Math::fibonacci(int n) {
    value = fibonacciValue(n);
    return *this;
}

Math& Math::primeCheck() {
    value = isPrimeValue(toLongLongSafe(std::round(value))) ? 1.0 : 0.0;
    return *this;
}

Math& Math::isPrime() {
    value = isPrimeValue(toLongLongSafe(std::round(value))) ? 1.0 : 0.0;
    return *this;
}

Math& Math::nextPrime() {
    value = nextPrimeValue(toLongLongSafe(std::round(value)));
    return *this;
}

Math& Math::prevPrime() {
    value = prevPrimeValue(toLongLongSafe(std::round(value)));
    return *this;
}

Math& Math::random(double min, double max) {
    if (min > max) std::swap(min, max);
    std::uniform_real_distribution<double> dist(min, max);
    value = dist(randomEngine());
    return *this;
}

Math& Math::rand() {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    value = dist(randomEngine());
    return *this;
}

Math& Math::srand(unsigned int seed) {
    randomEngine().seed(seed);
    return *this;
}

Math& Math::noise() {
    value = valueNoise(value);
    return *this;
}

Math& Math::perlin(double x) {
    value = perlinNoise(x);
    return *this;
}

Math& Math::smooth(double t) {
    value = t * t * (3.0 - 2.0 * t);
    return *this;
}

Math& Math::smootherstep(double e0, double e1) {
    if (e1 == e0) value = (value < e0) ? 0.0 : 1.0;
    else {
        const double t = std::clamp((value - e0) / (e1 - e0), 0.0, 1.0);
        value = t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
    }
    return *this;
}

Math& Math::easeIn(double t) {
    value = t * t;
    return *this;
}

Math& Math::easeOut(double t) {
    value = 1.0 - (1.0 - t) * (1.0 - t);
    return *this;
}

Math& Math::easeInOut(double t) {
    value = (t < 0.5) ? 2.0 * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
    return *this;
}

Math& Math::bounce(double t) {
    value = bounceOut(t);
    return *this;
}

Math& Math::elastic(double t) {
    value = elasticOut(t);
    return *this;
}

Math& Math::back(double t) {
    value = backOut(t);
    return *this;
}

Math& Math::smooth() {
    value = value * value * (3.0 - 2.0 * value);
    return *this;
}

Math& Math::easeIn() {
    value = value * value;
    return *this;
}

Math& Math::easeOut() {
    value = 1.0 - (1.0 - value) * (1.0 - value);
    return *this;
}

Math& Math::easeInOut() {
    const double t = value;
    value = (t < 0.5) ? 2.0 * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
    return *this;
}

Math& Math::bounce() {
    value = bounceOut(value);
    return *this;
}

Math& Math::elastic() {
    value = elasticOut(value);
    return *this;
}

Math& Math::back() {
    value = backOut(value);
    return *this;
}

Math& Math::clamp01() {
    value = std::clamp(value, 0.0, 1.0);
    return *this;
}

Math& Math::saturate() {
    value = std::clamp(value, 0.0, 1.0);
    return *this;
}

Math& Math::fract() {
    value = value - std::floor(value);
    return *this;
}

Math& Math::integerPart() {
    value = std::trunc(value);
    return *this;
}

Math& Math::fractionalPart() {
    value = value - std::trunc(value);
    return *this;
}

Math& Math::toInt() {
    value = static_cast<double>(toLongLongSafe(std::trunc(value)));
    return *this;
}

Math& Math::toFloat() {
    value = static_cast<double>(static_cast<float>(value));
    return *this;
}

Math& Math::toPercent() {
    value *= 100.0;
    return *this;
}

Math& Math::toBasisPoints() {
    value *= 10000.0;
    return *this;
}

Math& Math::chainAdd(double v) {
    value += v;
    return *this;
}

Math& Math::chainSub(double v) {
    value -= v;
    return *this;
}

Math& Math::chainMul(double v) {
    value *= v;
    return *this;
}

Math& Math::chainDiv(double v) {
    if (v == 0.0) throw std::domain_error("nova::Math::chainDiv: division by zero");
    value /= v;
    return *this;
}

} // namespace nova
