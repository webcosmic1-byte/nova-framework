// ============================================================
//  nova::Sha1 — implementation (FIPS 180-4)
// ============================================================

#include <nova/Crypto/Sha1.hpp>

#include <cstring>

namespace nova {

namespace {

inline std::uint32_t rotl(std::uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

inline std::uint32_t bigEndian(const std::uint8_t* p)
{
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

inline void putBigEndian(std::uint8_t* p, std::uint32_t v)
{
    p[0] = static_cast<std::uint8_t>(v >> 24);
    p[1] = static_cast<std::uint8_t>(v >> 16);
    p[2] = static_cast<std::uint8_t>(v >> 8);
    p[3] = static_cast<std::uint8_t>(v);
}

} // namespace

Sha1::Sha1() { reset(); }

void Sha1::reset()
{
    state_[0] = 0x67452301u;
    state_[1] = 0xefcdab89u;
    state_[2] = 0x98badcfeu;
    state_[3] = 0x10325476u;
    state_[4] = 0xc3d2e1f0u;
    bufferLength_ = 0;
    totalLength_ = 0;
}

void Sha1::processBlock(const std::uint8_t* block)
{
    std::uint32_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = bigEndian(block + i * 4);
    for (int i = 16; i < 80; ++i) w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3], e = state_[4];

    for (int i = 0; i < 80; ++i) {
        std::uint32_t f = 0;
        std::uint32_t k = 0;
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

        const std::uint32_t temp = rotl(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = rotl(b, 30);
        b = a;
        a = temp;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
}

void Sha1::update(const void* data, std::size_t size)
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

void Sha1::update(std::string_view data) { update(data.data(), data.size()); }

Sha1::Digest Sha1::digest()
{
    const std::uint64_t bitLength = totalLength_ * 8;

    std::uint8_t pad[blockSize * 2] = {0};
    pad[0] = 0x80;
    const std::size_t padLength = (bufferLength_ < 56) ? (56 - bufferLength_) : (120 - bufferLength_);

    // digest() object ko mutate nahi karta (dobara digest() same result deta hai)
    std::uint32_t savedState[5];
    std::memcpy(savedState, state_, sizeof(savedState));
    std::uint8_t savedBuffer[blockSize];
    std::memcpy(savedBuffer, buffer_, bufferLength_);
    const std::size_t savedBufferLength = bufferLength_;

    const std::uint64_t savedLength = totalLength_;
    update(pad, padLength);
    std::uint8_t lengthBytes[8];
    for (int i = 0; i < 8; ++i) lengthBytes[i] = static_cast<std::uint8_t>(bitLength >> (56 - i * 8));
    update(lengthBytes, 8);
    totalLength_ = savedLength;

    Digest out{};
    for (int i = 0; i < 5; ++i) putBigEndian(out.data() + i * 4, state_[i]);

    std::memcpy(state_, savedState, sizeof(savedState));
    std::memcpy(buffer_, savedBuffer, savedBufferLength);
    bufferLength_ = savedBufferLength;
    return out;
}

std::string Sha1::hexDigest()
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

Sha1::Digest Sha1::digestOf(std::string_view data)
{
    Sha1 h;
    h.update(data);
    return h.digest();
}

std::string Sha1::hex(std::string_view data)
{
    Sha1 h;
    h.update(data);
    return h.hexDigest();
}

std::string Sha1::hex(const void* data, std::size_t size)
{
    Sha1 h;
    h.update(data, size);
    return h.hexDigest();
}

} // namespace nova
