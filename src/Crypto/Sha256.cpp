// ============================================================
//  nova::Sha256 — implementation (FIPS 180-4)
// ============================================================

#include <nova/Crypto/Sha256.hpp>

#include <cstring>

namespace nova {

namespace {

const std::uint32_t kK[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u,
        0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu,
        0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu,
        0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
        0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
        0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
        0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u,
        0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u,
        0xc67178f2u};

inline std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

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

Sha256::Sha256() { reset(); }

void Sha256::reset()
{
    state_[0] = 0x6a09e667u;
    state_[1] = 0xbb67ae85u;
    state_[2] = 0x3c6ef372u;
    state_[3] = 0xa54ff53au;
    state_[4] = 0x510e527fu;
    state_[5] = 0x9b05688cu;
    state_[6] = 0x1f83d9abu;
    state_[7] = 0x5be0cd19u;
    bufferLength_ = 0;
    totalLength_ = 0;
}

void Sha256::processBlock(const std::uint8_t* block)
{
    std::uint32_t w[64];
    for (int i = 0; i < 16; ++i) w[i] = bigEndian(block + i * 4);
    for (int i = 16; i < 64; ++i) {
        const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
    std::uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];

    for (int i = 0; i < 64; ++i) {
        const std::uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        const std::uint32_t ch = (e & f) ^ (~e & g);
        const std::uint32_t temp1 = h + S1 + ch + kK[i] + w[i];
        const std::uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
}

void Sha256::update(const void* data, std::size_t size)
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

void Sha256::update(std::string_view data) { update(data.data(), data.size()); }

Sha256::Digest Sha256::digest()
{
    // length ko bits me (big-endian 64-bit) — message ka original length
    const std::uint64_t bitLength = totalLength_ * 8;

    // padding: 0x80, phir 0x00, phir 8-byte length
    std::uint8_t pad[blockSize * 2] = {0};
    pad[0] = 0x80;
    const std::size_t padLength = (bufferLength_ < 56) ? (56 - bufferLength_) : (120 - bufferLength_);

    // length ko last 8 bytes me likhna hai -> update() totalLength_ badhata hai,
    // isliye pehle usko bacha lo
    // digest() object ko mutate nahi karta: state/buffer bacha kar padding
    // lagate hain aur aakhir me wapas rakh dete hain. (Pehle buffer_/state_
    // padded message ke reh jate the -> doosra digest()/hexDigest() galat.)
    std::uint32_t savedState[8];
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
    for (int i = 0; i < 8; ++i) putBigEndian(out.data() + i * 4, state_[i]);

    std::memcpy(state_, savedState, sizeof(savedState));
    std::memcpy(buffer_, savedBuffer, savedBufferLength);
    bufferLength_ = savedBufferLength;
    return out;
}

std::string Sha256::hexDigest()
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

Sha256::Digest Sha256::digestOf(std::string_view data)
{
    Sha256 h;
    h.update(data);
    return h.digest();
}

std::string Sha256::hex(std::string_view data)
{
    Sha256 h;
    h.update(data);
    return h.hexDigest();
}

std::string Sha256::hex(const void* data, std::size_t size)
{
    Sha256 h;
    h.update(data, size);
    return h.hexDigest();
}

} // namespace nova
