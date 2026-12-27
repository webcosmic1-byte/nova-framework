#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Sha256 — SHA-256 (FIPS 180-4)
//
//  Usage (one-shot):
//      nova::Sha256::hex("hello");
//          // "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824"
//      auto raw = nova::Sha256::digest("hello");   // std::array<uint8_t, 32>
//
//  Usage (streaming — bade file ke liye):
//      nova::Sha256 h;
//      h.update("hello ");
//      h.update("world");
//      std::string hex = h.hexDigest();
//      h.reset();                                  // dobara use karo
// ============================================================
class Sha256 {
public:
    static constexpr std::size_t digestSize = 32;
    static constexpr std::size_t blockSize = 64;

    using Digest = std::array<std::uint8_t, digestSize>;

    Sha256();

    void update(const void* data, std::size_t size);
    void update(std::string_view data);
    void update(const std::string& data) { update(std::string_view(data)); }
    void update(const char* text) { update(std::string_view(text)); }

    Digest digest();          // finalize (object reset nahi hota — reset() alag)
    std::string hexDigest();
    void reset();

    static Digest digestOf(std::string_view data);
    static std::string hex(std::string_view data);
    static std::string hex(const void* data, std::size_t size);

private:
    void processBlock(const std::uint8_t* block);

    std::uint32_t state_[8];
    std::uint8_t buffer_[blockSize];
    std::size_t bufferLength_;
    std::uint64_t totalLength_;
};

} // namespace nova
