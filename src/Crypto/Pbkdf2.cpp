// ============================================================
//  nova::Pbkdf2 — implementation (RFC 8018 section 5.2)
// ============================================================

#include <nova/Crypto/Pbkdf2.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Crypto/Hmac.hpp>

#include <nova/Encoding/Hex.hpp>

namespace nova {

namespace {

std::vector<std::uint8_t> xorBytes(const std::vector<std::uint8_t>& a,
                                   const std::vector<std::uint8_t>& b)
{
    std::vector<std::uint8_t> out(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) out[i] = static_cast<std::uint8_t>(a[i] ^ b[i]);
    return out;
}

} // namespace

std::vector<std::uint8_t> Pbkdf2::derive(std::string_view password, std::string_view salt,
                                         std::uint32_t iterations, std::size_t keyLength,
                                         Hash hash)
{
    if (iterations == 0) throw CryptoError("Pbkdf2::derive: iterations must be >= 1");
    if (keyLength == 0) throw CryptoError("Pbkdf2::derive: keyLength must be >= 1");

    const Hmac::Algorithm algorithm =
        (hash == Hash::Sha1) ? Hmac::Algorithm::Sha1 : Hmac::Algorithm::Sha256;
    const std::size_t digestLength = (hash == Hash::Sha1) ? 20 : 32;

    std::vector<std::uint8_t> out;
    out.reserve(keyLength);

    const std::size_t blocks = (keyLength + digestLength - 1) / digestLength;

    for (std::size_t block = 1; block <= blocks; ++block) {
        // U1 = PRF(password, salt || INT(block))   — block big-endian 32-bit
        std::string salted(salt);
        salted += static_cast<char>((block >> 24) & 0xFFu);
        salted += static_cast<char>((block >> 16) & 0xFFu);
        salted += static_cast<char>((block >> 8) & 0xFFu);
        salted += static_cast<char>(block & 0xFFu);

        std::vector<std::uint8_t> u = Hmac::compute(algorithm, password, salted);
        std::vector<std::uint8_t> t = u;

        for (std::uint32_t i = 1; i < iterations; ++i) {
            u = Hmac::compute(algorithm, password,
                              std::string_view(reinterpret_cast<const char*>(u.data()), u.size()));
            t = xorBytes(t, u);
        }

        const std::size_t take = (keyLength - out.size() < digestLength) ? (keyLength - out.size())
                                                                         : digestLength;
        out.insert(out.end(), t.begin(), t.begin() + static_cast<std::ptrdiff_t>(take));
    }

    return out;
}

std::string Pbkdf2::deriveHex(std::string_view password, std::string_view salt,
                              std::uint32_t iterations, std::size_t keyLength, Hash hash)
{
    const auto bytes = derive(password, salt, iterations, keyLength, hash);
    return Hex::encode(bytes.data(), bytes.size());
}

bool Pbkdf2::verify(std::string_view password, std::string_view salt, std::uint32_t iterations,
                    std::size_t keyLength, std::string_view expectedHex, Hash hash)
{
    std::string expected;
    if (!Hex::tryDecode(expectedHex, expected)) return false;
    if (expected.size() != keyLength) return false;

    const auto actual = derive(password, salt, iterations, keyLength, hash);
    const std::string actualText(actual.begin(), actual.end());
    return Hmac::equals(actualText, expected);
}

} // namespace nova
