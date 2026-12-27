#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::Argon2 — Argon2d / Argon2i / Argon2id password hashing (RFC 9106)
//
//  Usage:
//      // default: argon2id, 64 MiB, 3 passes, 1 lane, 32-byte hash
//      std::string hash = nova::Argon2::hash("mera-password");
//          // "$argon2id$v=19$m=65536,t=3,p=1$<salt>$<hash>"
//
//      nova::Argon2::verify("mera-password", hash);   // true
//
//      // khud ke params
//      nova::Argon2::Params p;
//      p.memoryKiB = 16384;      // 16 MiB
//      p.iterations = 2;
//      p.parallelism = 1;
//      p.hashLength = 32;
//      std::string h2 = nova::Argon2::hash("mera-password", p);
//
//      // raw key derive (koi $...$ text nahi, seedha bytes)
//      auto key = nova::Argon2::derive("password", "salt-16-bytes..", p);
//
//  memoryKiB >= 8 * parallelism (RFC 9106 ki limit). Parallelism abhi
//  sequential lanes se chalta hai (same output — thread ki zarurat nahi).
// ============================================================
class Argon2 {
public:
    enum class Variant { Argon2d = 0, Argon2i = 1, Argon2id = 2 };

    struct Params {
        std::uint32_t memoryKiB = 65536;    // m — memory (KiB)
        std::uint32_t iterations = 3;       // t — passes
        std::uint32_t parallelism = 1;      // p — lanes
        std::uint32_t hashLength = 32;      // tag length (bytes)
    };

    // default params (64 MiB, 3 passes, 1 lane, 32-byte hash)
    static std::vector<std::uint8_t> derive(std::string_view password, std::string_view salt);
    static std::vector<std::uint8_t> derive(std::string_view password, std::string_view salt,
                                            const Params& params,
                                            Variant variant = Variant::Argon2id,
                                            std::string_view secret = std::string_view(),
                                            std::string_view associatedData = std::string_view());

    // "$argon2id$v=19$m=65536,t=3,p=1$<salt>$<hash>" (PHC string format)
    static std::string hash(std::string_view password);
    static std::string hash(std::string_view password, const Params& params,
                            Variant variant = Variant::Argon2id);

    static bool verify(std::string_view password, std::string_view encoded);
    static bool isHash(std::string_view text);
};

} // namespace nova
