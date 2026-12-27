// ============================================================
//  nova::Uuid — implementation (v3 MD5, v4 random, v5 SHA-1)
// ============================================================

#include <nova/Uuid.hpp>

#include <cctype>
#include <cstring>
#include <istream>
#include <ostream>
#include <random>
#include <vector>

#if defined(_WIN32)
// windows.h ke min/max macros Uuid::max() aur std::numeric_limits<...>::max()
// ko tod dete hain -> pehle NOMINMAX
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

// ---- hex helpers ----

int hexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

char hexDigit(unsigned value)
{
    static const char digits[] = "0123456789abcdef";
    return digits[value & 0x0F];
}

std::string toLowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// Parse any accepted text form into 16 bytes. Returns false on bad text.
bool parseText(const std::string& text, std::array<std::uint8_t, 16>& out)
{
    // trim spaces around the text
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    std::string s = text.substr(begin, end - begin);

    // "urn:uuid:" prefix (any case)
    if (s.size() >= 9 && toLowerCopy(s.substr(0, 9)) == "urn:uuid:") {
        s = s.substr(9);
    }

    // "{...}" braces
    if (s.size() >= 2 && s.front() == '{' && s.back() == '}') {
        s = s.substr(1, s.size() - 2);
    }

    // now either 32 hex digits, or 36 chars with hyphens at 8, 13, 18, 23
    std::string hex;
    hex.reserve(32);
    if (s.size() == 36) {
        for (std::size_t i = 0; i < s.size(); ++i) {
            const bool wantHyphen = (i == 8 || i == 13 || i == 18 || i == 23);
            if (wantHyphen) {
                if (s[i] != '-') return false;
            } else {
                if (s[i] == '-') return false;
                hex += s[i];
            }
        }
    } else if (s.size() == 32) {
        hex = s;
    } else {
        return false;
    }

    for (std::size_t i = 0; i < 16; ++i) {
        const int hi = hexValue(hex[i * 2]);
        const int lo = hexValue(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    return true;
}

// ---- MD5 (RFC 1321) ----

std::uint32_t rotl32(std::uint32_t x, int c)
{
    return (x << c) | (x >> (32 - c));
}

void md5(const std::uint8_t* data, std::size_t len, std::uint8_t out[16])
{
    static const std::uint32_t k[64] = {
        0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu,
        0xf57c0fafu, 0x4787c62au, 0xa8304613u, 0xfd469501u,
        0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu,
        0x6b901122u, 0xfd987193u, 0xa679438eu, 0x49b40821u,
        0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau,
        0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u,
        0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu,
        0xa9e3e905u, 0xfcefa3f8u, 0x676f02d9u, 0x8d2a4c8au,
        0xfffa3942u, 0x8771f681u, 0x6d9d6122u, 0xfde5380cu,
        0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u,
        0x289b7ec6u, 0xeaa127fau, 0xd4ef3085u, 0x04881d05u,
        0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u,
        0xf4292244u, 0x432aff97u, 0xab9423a7u, 0xfc93a039u,
        0x655b59c3u, 0x8f0ccc92u, 0xffeff47du, 0x85845dd1u,
        0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u,
        0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u
    };
    static const int s[64] = {
        7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
        5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
        4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
        6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
    };

    std::uint32_t a0 = 0x67452301u;
    std::uint32_t b0 = 0xefcdab89u;
    std::uint32_t c0 = 0x98badcfeu;
    std::uint32_t d0 = 0x10325476u;

    // pad: 0x80, zeros, then the bit length (little-endian, 8 bytes)
    std::size_t newLen = ((len + 8) / 64 + 1) * 64;
    std::vector<std::uint8_t> msg(newLen, 0);
    if (len > 0) std::memcpy(msg.data(), data, len);
    msg[len] = 0x80;
    const std::uint64_t bitLen = static_cast<std::uint64_t>(len) * 8u;
    for (int i = 0; i < 8; ++i) {
        msg[newLen - 8 + static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>((bitLen >> (8 * i)) & 0xFFu);
    }

    for (std::size_t chunk = 0; chunk < newLen; chunk += 64) {
        std::uint32_t m[16];
        for (int i = 0; i < 16; ++i) {
            const std::size_t p = chunk + static_cast<std::size_t>(i) * 4;
            m[i] = static_cast<std::uint32_t>(msg[p])
                 | (static_cast<std::uint32_t>(msg[p + 1]) << 8)
                 | (static_cast<std::uint32_t>(msg[p + 2]) << 16)
                 | (static_cast<std::uint32_t>(msg[p + 3]) << 24);
        }

        std::uint32_t a = a0, b = b0, c = c0, d = d0;
        for (int i = 0; i < 64; ++i) {
            std::uint32_t f;
            int g;
            if (i < 16) {
                f = (b & c) | (~b & d);
                g = i;
            } else if (i < 32) {
                f = (d & b) | (~d & c);
                g = (5 * i + 1) % 16;
            } else if (i < 48) {
                f = b ^ c ^ d;
                g = (3 * i + 5) % 16;
            } else {
                f = c ^ (b | ~d);
                g = (7 * i) % 16;
            }
            const std::uint32_t tmp = d;
            d = c;
            c = b;
            b = b + rotl32(a + f + k[i] + m[g], s[i]);
            a = tmp;
        }
        a0 += a;
        b0 += b;
        c0 += c;
        d0 += d;
    }

    const std::uint32_t words[4] = {a0, b0, c0, d0};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            out[i * 4 + j] = static_cast<std::uint8_t>((words[i] >> (8 * j)) & 0xFFu);
        }
    }
}

// ---- SHA-1 (FIPS 180-4) ----

void sha1(const std::uint8_t* data, std::size_t len, std::uint8_t out[20])
{
    std::uint32_t h[5] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u};

    std::size_t newLen = ((len + 8) / 64 + 1) * 64;
    std::vector<std::uint8_t> msg(newLen, 0);
    if (len > 0) std::memcpy(msg.data(), data, len);
    msg[len] = 0x80;
    const std::uint64_t bitLen = static_cast<std::uint64_t>(len) * 8u;
    for (int i = 0; i < 8; ++i) {
        msg[newLen - 1 - static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>((bitLen >> (8 * i)) & 0xFFu);
    }

    for (std::size_t chunk = 0; chunk < newLen; chunk += 64) {
        std::uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            const std::size_t p = chunk + static_cast<std::size_t>(i) * 4;
            w[i] = (static_cast<std::uint32_t>(msg[p]) << 24)
                 | (static_cast<std::uint32_t>(msg[p + 1]) << 16)
                 | (static_cast<std::uint32_t>(msg[p + 2]) << 8)
                 | static_cast<std::uint32_t>(msg[p + 3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            std::uint32_t f, k;
            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5a827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ed9eba1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8f1bbcdcu;
            } else {
                f = b ^ c ^ d;
                k = 0xca62c1d6u;
            }
            const std::uint32_t temp = rotl32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30);
            b = a;
            a = temp;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }

    for (int i = 0; i < 5; ++i) {
        out[i * 4 + 0] = static_cast<std::uint8_t>((h[i] >> 24) & 0xFFu);
        out[i * 4 + 1] = static_cast<std::uint8_t>((h[i] >> 16) & 0xFFu);
        out[i * 4 + 2] = static_cast<std::uint8_t>((h[i] >> 8) & 0xFFu);
        out[i * 4 + 3] = static_cast<std::uint8_t>(h[i] & 0xFFu);
    }
}

// ---- random source ----

// CSPRNG se bytes bharo. Pehle mt19937_64 tha (predictable) — UUID v4
// session id / CSRF token ke liye use hota hai, isliye OS ka CSPRNG chahiye.
bool fillCryptoRandom(std::uint8_t* out, std::size_t n)
{
#if defined(_WIN32)
    if (BCRYPT_SUCCESS(BCryptGenRandom(nullptr, out, static_cast<ULONG>(n),
                                      BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
        return true;
    }
    return false;
#else
    const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    std::size_t got = 0;
    while (got < n) {
        const ssize_t r = ::read(fd, out + got, n - got);
        if (r <= 0) { ::close(fd); return false; }
        got += static_cast<std::size_t>(r);
    }
    ::close(fd);
    return true;
#endif
}

void fillRandomBytes(std::uint8_t* out, std::size_t n)
{
    if (fillCryptoRandom(out, n)) return;
    // last resort: std::random_device (MSVC / libstdc++ me bhi OS entropy)
    std::random_device rd;
    for (std::size_t i = 0; i < n; ++i) out[i] = static_cast<std::uint8_t>(rd() & 0xFFu);
}

} // namespace

// ============================================================
//  construction
// ============================================================

Uuid::Uuid() = default;

Uuid::Uuid(const std::string& text)
{
    if (!parseText(text, bytes_)) {
        throw UuidError("Uuid: invalid UUID text \"" + text + "\"");
    }
}

Uuid::Uuid(const std::array<std::uint8_t, 16>& bytes) : bytes_(bytes) {}

Uuid::Uuid(const std::uint8_t* data, std::size_t length)
{
    if (data == nullptr || length != 16) {
        throw UuidError("Uuid: needs exactly 16 bytes");
    }
    std::memcpy(bytes_.data(), data, 16);
}

Uuid Uuid::fromVersionedBytes(std::array<std::uint8_t, 16> raw, int version)
{
    raw[6] = static_cast<std::uint8_t>((raw[6] & 0x0Fu) | ((version & 0x0F) << 4));
    raw[8] = static_cast<std::uint8_t>((raw[8] & 0x3Fu) | 0x80u);
    return Uuid(raw);
}

// ============================================================
//  factories
// ============================================================

Uuid Uuid::nil()
{
    return Uuid();
}

Uuid Uuid::max()
{
    std::array<std::uint8_t, 16> bytes;
    bytes.fill(0xFF);
    return Uuid(bytes);
}

Uuid Uuid::random()
{
    return v4();
}

Uuid Uuid::v4()
{
    std::array<std::uint8_t, 16> raw{};
    fillRandomBytes(raw.data(), raw.size());
    return fromVersionedBytes(raw, 4);
}

Uuid Uuid::v3(const Uuid& ns, const std::string& name)
{
    std::vector<std::uint8_t> buf(16 + name.size());
    std::memcpy(buf.data(), ns.bytes_.data(), 16);
    if (!name.empty()) std::memcpy(buf.data() + 16, name.data(), name.size());

    std::uint8_t digest[16];
    md5(buf.data(), buf.size(), digest);

    std::array<std::uint8_t, 16> raw{};
    std::memcpy(raw.data(), digest, 16);
    return fromVersionedBytes(raw, 3);
}

Uuid Uuid::v3(const std::string& ns, const std::string& name)
{
    return v3(Uuid(ns), name);
}

Uuid Uuid::v5(const Uuid& ns, const std::string& name)
{
    std::vector<std::uint8_t> buf(16 + name.size());
    std::memcpy(buf.data(), ns.bytes_.data(), 16);
    if (!name.empty()) std::memcpy(buf.data() + 16, name.data(), name.size());

    std::uint8_t digest[20];
    sha1(buf.data(), buf.size(), digest);

    std::array<std::uint8_t, 16> raw{};
    std::memcpy(raw.data(), digest, 16);
    return fromVersionedBytes(raw, 5);
}

Uuid Uuid::v5(const std::string& ns, const std::string& name)
{
    return v5(Uuid(ns), name);
}

Uuid Uuid::dns()
{
    return Uuid(std::array<std::uint8_t, 16>{
        0x6b, 0xa7, 0xb8, 0x10, 0x9d, 0xad, 0x11, 0xd1,
        0x80, 0xb4, 0x00, 0xc0, 0x4f, 0xd4, 0x30, 0xc8
    });
}

Uuid Uuid::url()
{
    return Uuid(std::array<std::uint8_t, 16>{
        0x6b, 0xa7, 0xb8, 0x11, 0x9d, 0xad, 0x11, 0xd1,
        0x80, 0xb4, 0x00, 0xc0, 0x4f, 0xd4, 0x30, 0xc8
    });
}

Uuid Uuid::oid()
{
    return Uuid(std::array<std::uint8_t, 16>{
        0x6b, 0xa7, 0xb8, 0x12, 0x9d, 0xad, 0x11, 0xd1,
        0x80, 0xb4, 0x00, 0xc0, 0x4f, 0xd4, 0x30, 0xc8
    });
}

Uuid Uuid::x500()
{
    return Uuid(std::array<std::uint8_t, 16>{
        0x6b, 0xa7, 0xb8, 0x14, 0x9d, 0xad, 0x11, 0xd1,
        0x80, 0xb4, 0x00, 0xc0, 0x4f, 0xd4, 0x30, 0xc8
    });
}

// ============================================================
//  parsing
// ============================================================

Uuid Uuid::fromString(const std::string& text)
{
    return Uuid(text);
}

bool Uuid::tryParse(const std::string& text, Uuid& out)
{
    std::array<std::uint8_t, 16> bytes{};
    if (!parseText(text, bytes)) return false;
    out = Uuid(bytes);
    return true;
}

bool Uuid::isValid(const std::string& text)
{
    std::array<std::uint8_t, 16> bytes{};
    return parseText(text, bytes);
}

// ============================================================
//  bytes / fields
// ============================================================

std::array<std::uint8_t, 16> Uuid::toBytes() const
{
    return bytes_;
}

std::uint8_t Uuid::byte(std::size_t index) const
{
    if (index >= bytes_.size()) {
        throw UuidError("Uuid: byte index out of range");
    }
    return bytes_[index];
}

std::uint64_t Uuid::high() const
{
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
        value = (value << 8) | bytes_[static_cast<std::size_t>(i)];
    }
    return value;
}

std::uint64_t Uuid::low() const
{
    std::uint64_t value = 0;
    for (int i = 8; i < 16; ++i) {
        value = (value << 8) | bytes_[static_cast<std::size_t>(i)];
    }
    return value;
}

int Uuid::version() const
{
    return (bytes_[6] >> 4) & 0x0F;
}

int Uuid::variant() const
{
    const std::uint8_t b = bytes_[8];
    if ((b & 0x80u) == 0) return 0;          // NCS
    if ((b & 0xC0u) == 0x80u) return 1;      // RFC 4122
    if ((b & 0xE0u) == 0xC0u) return 2;      // Microsoft
    return 3;                                // future
}

// ============================================================
//  text
// ============================================================

std::string Uuid::toString() const
{
    std::string out;
    out.reserve(36);
    for (std::size_t i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out += '-';
        out += hexDigit(static_cast<unsigned>(bytes_[i] >> 4));
        out += hexDigit(static_cast<unsigned>(bytes_[i] & 0x0F));
    }
    return out;
}

std::string Uuid::toUpperString() const
{
    std::string out = toString();
    for (char& c : out) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string Uuid::toCompactString() const
{
    std::string out;
    out.reserve(32);
    for (std::size_t i = 0; i < 16; ++i) {
        out += hexDigit(static_cast<unsigned>(bytes_[i] >> 4));
        out += hexDigit(static_cast<unsigned>(bytes_[i] & 0x0F));
    }
    return out;
}

std::string Uuid::toBracedString() const
{
    return "{" + toString() + "}";
}

std::string Uuid::toUrn() const
{
    return "urn:uuid:" + toString();
}

// ============================================================
//  checks
// ============================================================

bool Uuid::isNil() const
{
    for (std::uint8_t b : bytes_) {
        if (b != 0) return false;
    }
    return true;
}

bool Uuid::isMax() const
{
    for (std::uint8_t b : bytes_) {
        if (b != 0xFF) return false;
    }
    return true;
}

bool Uuid::isV3() const
{
    return version() == 3;
}

bool Uuid::isV4() const
{
    return version() == 4;
}

bool Uuid::isV5() const
{
    return version() == 5;
}

bool Uuid::isRFC4122() const
{
    return variant() == 1;
}

// ============================================================
//  comparison
// ============================================================

bool Uuid::operator==(const Uuid& other) const
{
    return bytes_ == other.bytes_;
}

bool Uuid::operator!=(const Uuid& other) const
{
    return bytes_ != other.bytes_;
}

bool Uuid::operator<(const Uuid& other) const
{
    return bytes_ < other.bytes_;
}

bool Uuid::operator<=(const Uuid& other) const
{
    return bytes_ <= other.bytes_;
}

bool Uuid::operator>(const Uuid& other) const
{
    return bytes_ > other.bytes_;
}

bool Uuid::operator>=(const Uuid& other) const
{
    return bytes_ >= other.bytes_;
}

std::size_t Uuid::hash() const noexcept
{
    // FNV-1a over the 16 bytes
    std::uint64_t h = 14695981039346656037ull;
    for (std::uint8_t b : bytes_) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return static_cast<std::size_t>(h);
}

// ============================================================
//  stream operators
// ============================================================

std::ostream& operator<<(std::ostream& os, const Uuid& uuid)
{
    return os << uuid.toString();
}

std::istream& operator>>(std::istream& is, Uuid& uuid)
{
    std::string text;
    if (!(is >> text)) return is;
    Uuid parsed;
    if (!Uuid::tryParse(text, parsed)) {
        is.setstate(std::ios::failbit);
        return is;
    }
    uuid = parsed;
    return is;
}

} // namespace nova
