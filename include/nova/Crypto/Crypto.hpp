#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::Crypto — chhote-chhote crypto helpers ek jagah
//
//  Usage:
//      auto bytes = nova::Crypto::randomBytes(32);              // OS CSPRNG
//      nova::Crypto::constantTimeEquals(sigA, sigB);            // timing-safe compare
//      std::string key = nova::Crypto::randomKey(32);           // binary string key
//      nova::Crypto::wipe(key);                                 // memory saaf (best effort)
//
//  randomBytes() OS ke CSPRNG se aata hai (/dev/urandom / BCryptGenRandom) —
//  Random::secureBytes() ka alias hai.
// ============================================================
class Crypto {
public:
    static std::vector<std::uint8_t> randomBytes(std::size_t count);
    static std::string randomKey(std::size_t count);         // binary string (0..255 bytes)
    static std::string randomHex(std::size_t byteCount);     // 2*byteCount hex chars

    // dono same hain -> true. Length alag ho to bhi time same rehta hai.
    static bool constantTimeEquals(std::string_view a, std::string_view b);

    // memory ko zero karo (compiler optimize na kar sake)
    static void wipe(void* data, std::size_t size);
    static void wipe(std::string& text);
};

} // namespace nova
