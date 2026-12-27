#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::Pbkdf2 — PBKDF2 password key derivation (RFC 8018 / 2898)
//
//  Usage:
//      // 100000 rounds, 32-byte key, HMAC-SHA256 (default)
//      auto key = nova::Pbkdf2::derive("password", "salt", 100000, 32);
//      std::string hex = nova::Pbkdf2::deriveHex("password", "salt", 100000, 32);
//
//      // saved hex se compare
//      nova::Pbkdf2::verify("password", "salt", 100000, 32, savedHex);
//
//      // purana HMAC-SHA1 wala format
//      nova::Pbkdf2::derive(password, salt, 4096, 20, nova::Pbkdf2::Hash::Sha1);
//
//  iterations kam se kam 1 (0 -> CryptoError). 100000+ recommended hai.
//  Naya password hash karna ho to Bcrypt / Argon2 better hai — PBKDF2
//  purane systems se match karne ke liye hai.
// ============================================================
class Pbkdf2 {
public:
    enum class Hash { Sha1, Sha256 };

    static std::vector<std::uint8_t> derive(std::string_view password, std::string_view salt,
                                            std::uint32_t iterations, std::size_t keyLength,
                                            Hash hash = Hash::Sha256);

    static std::string deriveHex(std::string_view password, std::string_view salt,
                                 std::uint32_t iterations, std::size_t keyLength,
                                 Hash hash = Hash::Sha256);

    // expectedHex se constant-time compare
    static bool verify(std::string_view password, std::string_view salt, std::uint32_t iterations,
                       std::size_t keyLength, std::string_view expectedHex,
                       Hash hash = Hash::Sha256);
};

} // namespace nova
