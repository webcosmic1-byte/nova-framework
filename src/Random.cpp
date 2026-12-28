// ============================================================
//  nova::Random — implementation
// ============================================================

#include <nova/Random.hpp>

#include <limits>
#include <mutex>
#include <random>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#if defined(_MSC_VER)
#pragma comment(lib, "bcrypt.lib")
#endif
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace nova {

namespace {

// OS ka CSPRNG se bytes. True = bhar gaya.
bool osRandomBytes(std::uint8_t* out, std::size_t n)
{
    if (n == 0) return true;
#if defined(_WIN32)
    return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, out, static_cast<ULONG>(n),
                                          BCRYPT_USE_SYSTEM_PREFERRED_RNG)) != 0;
#else
    const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    std::size_t got = 0;
    while (got < n) {
        const ssize_t r = ::read(fd, out + got, n - got);
        if (r <= 0) {
            ::close(fd);
            return false;
        }
        got += static_cast<std::size_t>(r);
    }
    ::close(fd);
    return true;
#endif
}

// last resort: std::random_device (libstdc++ / MSVC dono OS entropy dete hain)
void fillFallback(std::uint8_t* out, std::size_t n)
{
    std::random_device rd;
    for (std::size_t i = 0; i < n; ++i) out[i] = static_cast<std::uint8_t>(rd() & 0xFFu);
}

void fillEntropy(std::uint8_t* out, std::size_t n)
{
    if (osRandomBytes(out, n)) return;
    fillFallback(out, n);
}

// engine ko 8 random words (256 bit) se seed karo
std::seed_seq makeSeedSeq()
{
    std::uint32_t words[8];
    fillEntropy(reinterpret_cast<std::uint8_t*>(words), sizeof(words));
    return std::seed_seq(words, words + 8);
}

const char kHexLower[] = "0123456789abcdef";

} // namespace

// ============================================================
//  construction / seeding
// ============================================================

Random::Random()
{
    std::seed_seq seq = makeSeedSeq();
    engine_.seed(seq);
}

Random::Random(std::uint64_t seedValue) { engine_.seed(seedValue); }

void Random::seed(std::uint64_t value) { engine_.seed(value); }

void Random::reseed()
{
    std::seed_seq seq = makeSeedSeq();
    engine_.seed(seq);
}

// ============================================================
//  static helpers
// ============================================================

std::string_view Random::defaultAlphabet() { return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"; }

void Random::secureFill(void* buffer, std::size_t count)
{
    if (count == 0 || buffer == nullptr) return;
    fillEntropy(static_cast<std::uint8_t*>(buffer), count);
}

std::vector<std::uint8_t> Random::secureBytes(std::size_t count)
{
    std::vector<std::uint8_t> out(count);
    secureFill(out.data(), count);
    return out;
}

Random& Random::shared()
{
    // Per-thread instance, C++11 thread-safe init. Pehle `new Random()` kabhi
    // delete nahi hota tha (leak) aur instance/lock dead the.
    static thread_local Random instance;
    return instance;
}

// ============================================================
//  raw bits
// ============================================================

std::uint64_t Random::next() { return engine_(); }

std::uint32_t Random::next32() { return static_cast<std::uint32_t>(engine_() >> 32); }

std::uint8_t Random::nextByte() { return static_cast<std::uint8_t>(engine_() >> 56); }

bool Random::nextBool() { return (engine_() >> 63) != 0; }

bool Random::chance(double probability)
{
    if (probability <= 0.0) return false;
    if (probability >= 1.0) return true;
    return nextDouble() < probability;
}

// ============================================================
//  numbers
// ============================================================

std::uint64_t Random::nextBounded(std::uint64_t bound)
{
    if (bound == 0) return 0;
    if (bound == 1) return 0;

    // Modulo bias hatao: 2^64 % bound wale values ko reject karo.
    // (0 - bound) % bound == 2^64 % bound, unsigned arithmetic me.
    const std::uint64_t threshold = static_cast<std::uint64_t>(0) - bound;
    const std::uint64_t acceptBelow = threshold % bound;

    std::uint64_t r = engine_();
    while (r < acceptBelow) r = engine_();
    return r % bound;
}

std::int64_t Random::nextInt(std::int64_t min, std::int64_t max)
{
    if (min > max) throw std::invalid_argument("Random::nextInt: min > max");
    const std::uint64_t span =
        static_cast<std::uint64_t>(max) - static_cast<std::uint64_t>(min) + 1u;
    if (span == 0) return static_cast<std::int64_t>(engine_());   // poora 64-bit range
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(min) + nextBounded(span));
}

std::int64_t Random::nextIntBelow(std::int64_t bound)
{
    if (bound <= 0) throw std::invalid_argument("Random::nextIntBelow: bound must be > 0");
    return static_cast<std::int64_t>(nextBounded(static_cast<std::uint64_t>(bound)));
}

double Random::nextDouble()
{
    // 53 bits -> [0, 1) — double ki poori precision
    return static_cast<double>(engine_() >> 11) * (1.0 / 9007199254740992.0);
}

float Random::nextFloat() { return static_cast<float>(nextDouble()); }

double Random::uniform(double min, double max)
{
    if (min > max) throw std::invalid_argument("Random::uniform: min > max");
    // (max - min) overflow karta hai bade range par (e.g. -1e308..1e308)
    const double t = nextDouble();
    return min * (1.0 - t) + max * t;
}

// ============================================================
//  bytes / strings
// ============================================================

void Random::fill(void* buffer, std::size_t count)
{
    if (count == 0 || buffer == nullptr) return;
    auto* out = static_cast<std::uint8_t*>(buffer);
    for (std::size_t i = 0; i < count; ++i) out[i] = nextByte();
}

std::vector<std::uint8_t> Random::bytes(std::size_t count)
{
    std::vector<std::uint8_t> out(count);
    fill(out.data(), count);
    return out;
}

std::string Random::hex(std::size_t byteCount)
{
    std::string out;
    out.reserve(byteCount * 2);
    for (std::size_t i = 0; i < byteCount; ++i) {
        const std::uint8_t b = nextByte();
        out += kHexLower[b >> 4];
        out += kHexLower[b & 0x0Fu];
    }
    return out;
}

std::string Random::token(std::size_t length, std::string_view alphabet)
{
    if (alphabet.empty()) throw std::invalid_argument("Random::token: alphabet is empty");
    std::string out;
    out.reserve(length);
    const std::size_t size = alphabet.size();
    if (size > 256) {
        // bade alphabet ke liye engine-based draw (ye secrets ke liye nahi)
        for (std::size_t i = 0; i < length; ++i) out += alphabet[static_cast<std::size_t>(nextBounded(size))];
        return out;
    }
    // token/digits OTP jaise secrets ke liye — OS CSPRNG + rejection sampling (modulo bias nahi)
    const unsigned limit = static_cast<unsigned>(256 - (256 % size));
    std::uint8_t buf[64];
    std::size_t have = 0;
    std::size_t at = 0;
    for (std::size_t i = 0; i < length; ++i) {
        for (;;) {
            if (at >= have) {
                secureFill(buf, sizeof(buf));
                have = sizeof(buf);
                at = 0;
            }
            const unsigned b = buf[at++];
            if (b < limit) {
                out += alphabet[b % size];
                break;
            }
        }
    }
    return out;
}

std::string Random::digits(std::size_t length) { return token(length, "0123456789"); }

std::string Random::alphanumeric(std::size_t length) { return token(length, defaultAlphabet()); }

Uuid Random::uuid()
{
    // 16 random bytes -> v4 bits (version 4, variant RFC 4122) -> text -> Uuid
    // OS CSPRNG (mt19937_64 predictable hai — UUID session id / CSRF me use hota hai)
    std::array<std::uint8_t, 16> raw{};
    secureFill(raw.data(), raw.size());
    raw[6] = static_cast<std::uint8_t>((raw[6] & 0x0Fu) | 0x40u);   // version 4
    raw[8] = static_cast<std::uint8_t>((raw[8] & 0x3Fu) | 0x80u);   // variant RFC 4122

    std::string text;
    text.reserve(36);
    for (std::size_t i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) text += '-';
        text += kHexLower[raw[i] >> 4];
        text += kHexLower[raw[i] & 0x0Fu];
    }
    return Uuid::fromString(text);
}

} // namespace nova
