#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::Hmac — HMAC (RFC 2104) with SHA-1 / SHA-256
//
//  Usage:
//      nova::Hmac::sha256Hex("key", "The quick brown fox...");
//      // "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8"
//
//      auto raw = nova::Hmac::sha256("key", "message");   // 32 bytes
//      auto sha1 = nova::Hmac::sha1Hex("key", "message");
//
//      // algorithm ko runtime par chuno (webhook verify jaisa):
//      nova::Hmac::hex(nova::Hmac::Algorithm::Sha256, key, body);
//
//  Koi bhi key length chalti hai — lambi key pehle hash ho jaati hai (RFC 2104).
// ============================================================
class Hmac {
public:
    enum class Algorithm { Sha1, Sha256 };

    static std::vector<std::uint8_t> compute(Algorithm algorithm, std::string_view key,
                                             std::string_view message);
    static std::string hex(Algorithm algorithm, std::string_view key, std::string_view message);

    static std::vector<std::uint8_t> sha256(std::string_view key, std::string_view message);
    static std::string sha256Hex(std::string_view key, std::string_view message);

    static std::vector<std::uint8_t> sha1(std::string_view key, std::string_view message);
    static std::string sha1Hex(std::string_view key, std::string_view message);

    // constant-time compare — timing se key leak na ho
    static bool equals(std::string_view a, std::string_view b);
};

} // namespace nova
