// ============================================================
//  nova::Md5 — implementation (RFC 1321)
// ============================================================

#include <nova/Crypto/Md5.hpp>

#include <cstring>

namespace nova {

namespace {

inline std::uint32_t rotl(std::uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

inline std::uint32_t littleEndian(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

inline void putLittleEndian(std::uint8_t* p, std::uint32_t v)
{
    p[0] = static_cast<std::uint8_t>(v);
    p[1] = static_cast<std::uint8_t>(v >> 8);
    p[2] = static_cast<std::uint8_t>(v >> 16);
    p[3] = static_cast<std::uint8_t>(v >> 24);
}

// per-round shift amounts (RFC 1321)
const int kShift[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                        5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
                        4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                        6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

const std::uint32_t kTable[64] = {
        0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu, 0xf57c0fafu, 0x4787c62au, 0xa8304613u,
        0xfd469501u, 0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu, 0x6b901122u, 0xfd987193u,
        0xa679438eu, 0x49b40821u, 0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau, 0xd62f105du,
        0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u, 0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu,
        0xa9e3e905u, 0xfcefa3f8u, 0x676f02d9u, 0x8d2a4c8au, 0xfffa3942u, 0x8771f681u, 0x6d9d6122u,
        0xfde5380cu, 0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u, 0x289b7ec6u, 0xeaa127fau,
        0xd4ef3085u, 0x04881d05u, 0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u, 0xf4292244u,
        0x432aff97u, 0xab9423a7u, 0xfc93a039u, 0x655b59c3u, 0x8f0ccc92u, 0xffeff47du, 0x85845dd1u,
        0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u, 0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu,
        0xeb86d391u};

} // namespace

Md5::Md5() { reset(); }

void Md5::reset()
{
    state_[0] = 0x67452301u;
    state_[1] = 0xefcdab89u;
    state_[2] = 0x98badcfeu;
    state_[3] = 0x10325476u;
    bufferLength_ = 0;
    totalLength_ = 0;
}

void Md5::processBlock(const std::uint8_t* block)
{
    std::uint32_t m[16];
    for (int i = 0; i < 16; ++i) m[i] = littleEndian(block + i * 4);

    std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];

    for (int i = 0; i < 64; ++i) {
        std::uint32_t f = 0;
        int g = 0;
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

        const std::uint32_t temp = d;
        d = c;
        c = b;
        b = b + rotl(a + f + kTable[i] + m[g], kShift[i]);
        a = temp;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
}

void Md5::update(const void* data, std::size_t size)
{
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    totalLength_ += size;

    if (bufferLength_ > 0) {
        const std::size_t need = blockSize - bufferLength_;
        const std::size_t take = size < need ? size : need;
        std::memcpy(buffer_ + bufferLength_, bytes, take);
        bufferLength_ += take;
        bytes += take;
        size -= take;
        if (bufferLength_ == blockSize) {
            processBlock(buffer_);
            bufferLength_ = 0;
        }
    }

    while (size >= blockSize) {
        processBlock(bytes);
        bytes += blockSize;
        size -= blockSize;
    }

    if (size > 0) {
        std::memcpy(buffer_, bytes, size);
        bufferLength_ = size;
    }
}

void Md5::update(std::string_view data) { update(data.data(), data.size()); }

Md5::Digest Md5::digest()
{
    const std::uint64_t bitLength = totalLength_ * 8;

    std::uint8_t pad[blockSize * 2] = {0};
    pad[0] = 0x80;
    const std::size_t padLength = (bufferLength_ < 56) ? (56 - bufferLength_) : (120 - bufferLength_);

    // digest() object ko mutate nahi karta (dobara digest() same result deta hai)
    std::uint32_t savedState[4];
    std::memcpy(savedState, state_, sizeof(savedState));
    std::uint8_t savedBuffer[blockSize];
    std::memcpy(savedBuffer, buffer_, bufferLength_);
    const std::size_t savedBufferLength = bufferLength_;

    const std::uint64_t savedLength = totalLength_;
    update(pad, padLength);

    // MD5 me length little-endian 64-bit hoti hai
    std::uint8_t lengthBytes[8];
    for (int i = 0; i < 8; ++i) lengthBytes[i] = static_cast<std::uint8_t>(bitLength >> (i * 8));
    update(lengthBytes, 8);
    totalLength_ = savedLength;

    Digest out{};
    for (int i = 0; i < 4; ++i) putLittleEndian(out.data() + i * 4, state_[i]);

    std::memcpy(state_, savedState, sizeof(savedState));
    std::memcpy(buffer_, savedBuffer, savedBufferLength);
    bufferLength_ = savedBufferLength;
    return out;
}

std::string Md5::hexDigest()
{
    const Digest d = digest();
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(digestSize * 2);
    for (std::uint8_t b : d) {
        out += kHex[b >> 4];
        out += kHex[b & 0x0Fu];
    }
    return out;
}

Md5::Digest Md5::digestOf(std::string_view data)
{
    Md5 h;
    h.update(data);
    return h.digest();
}

std::string Md5::hex(std::string_view data)
{
    Md5 h;
    h.update(data);
    return h.hexDigest();
}

std::string Md5::hex(const void* data, std::size_t size)
{
    Md5 h;
    h.update(data, size);
    return h.hexDigest();
}

} // namespace nova
