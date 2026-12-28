// ============================================================
//  nova::Hmac — implementation (RFC 2104)
// ============================================================

#include <nova/Crypto/Hmac.hpp>
#include <nova/Crypto/Sha1.hpp>
#include <nova/Crypto/Sha256.hpp>

#include <nova/Encoding/Hex.hpp>

namespace nova {

namespace {

const std::size_t kBlockSize = 64;   // SHA-1 aur SHA-256 dono ka block 64 byte

} // namespace

std::vector<std::uint8_t> Hmac::compute(Algorithm algorithm, std::string_view key,
                                        std::string_view message)
{
    // lambi key pehle hash hoti hai (RFC 2104 section 2)
    std::string keyBytes(key);
    std::vector<std::uint8_t> hashedKey;

    if (keyBytes.size() > kBlockSize) {
        if (algorithm == Algorithm::Sha256) {
            const auto d = Sha256::digestOf(keyBytes);
            hashedKey.assign(d.begin(), d.end());
        } else {
            const auto d = Sha1::digestOf(keyBytes);
            hashedKey.assign(d.begin(), d.end());
        }
        keyBytes.assign(hashedKey.begin(), hashedKey.end());
    }
    keyBytes.resize(kBlockSize, '\0');   // zero pad

    std::string innerPad(kBlockSize, '\0');
    std::string outerPad(kBlockSize, '\0');
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        const auto k = static_cast<std::uint8_t>(keyBytes[i]);
        innerPad[i] = static_cast<char>(k ^ 0x36u);
        outerPad[i] = static_cast<char>(k ^ 0x5Cu);
    }

    std::vector<std::uint8_t> result;

    if (algorithm == Algorithm::Sha256) {
        Sha256 inner;
        inner.update(innerPad);
        inner.update(message);
        const auto innerDigest = inner.digest();

        Sha256 outer;
        outer.update(outerPad);
        outer.update(innerDigest.data(), innerDigest.size());
        const auto finalDigest = outer.digest();
        result.assign(finalDigest.begin(), finalDigest.end());
    } else {
        Sha1 inner;
        inner.update(innerPad);
        inner.update(message);
        const auto innerDigest = inner.digest();

        Sha1 outer;
        outer.update(outerPad);
        outer.update(innerDigest.data(), innerDigest.size());
        const auto finalDigest = outer.digest();
        result.assign(finalDigest.begin(), finalDigest.end());
    }

    return result;
}

std::string Hmac::hex(Algorithm algorithm, std::string_view key, std::string_view message)
{
    const auto bytes = compute(algorithm, key, message);
    return Hex::encode(bytes.data(), bytes.size());
}

std::vector<std::uint8_t> Hmac::sha256(std::string_view key, std::string_view message)
{
    return compute(Algorithm::Sha256, key, message);
}

std::string Hmac::sha256Hex(std::string_view key, std::string_view message)
{
    return hex(Algorithm::Sha256, key, message);
}

std::vector<std::uint8_t> Hmac::sha1(std::string_view key, std::string_view message)
{
    return compute(Algorithm::Sha1, key, message);
}

std::string Hmac::sha1Hex(std::string_view key, std::string_view message)
{
    return hex(Algorithm::Sha1, key, message);
}

bool Hmac::equals(std::string_view a, std::string_view b)
{
    // length mismatch par early return timing leak tha — size xor ko bhi accumulate karo
    const std::size_t n = a.size() > b.size() ? a.size() : b.size();
    unsigned char diff = (a.size() == b.size()) ? 0u : 1u;
    for (std::size_t i = 0; i < n; ++i) {
        const unsigned char ca = i < a.size() ? static_cast<unsigned char>(a[i]) : 0u;
        const unsigned char cb = i < b.size() ? static_cast<unsigned char>(b[i]) : 0u;
        diff |= static_cast<unsigned char>(ca ^ cb);
    }
    return diff == 0;
}

} // namespace nova
