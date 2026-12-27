#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Sha1 — SHA-1 (FIPS 180-4)
//
//  NOTE: SHA-1 ab security ke liye safe nahi hai (collision mil gaye hain).
//  Sirf purane protocol / git object / UUID v5 jaisi jagah ke liye rakha hai.
//  Naye kaam me Sha256 use karo.
//
//  Usage:
//      nova::Sha1::hex("hello");
//          // "aaf4c61ddcc5e8a2dabede0f3b482cd9aea9434d"
//      nova::Sha1::digest("hello");    // std::array<uint8_t, 20>
// ============================================================
class Sha1 {
public:
    static constexpr std::size_t digestSize = 20;
    static constexpr std::size_t blockSize = 64;

    using Digest = std::array<std::uint8_t, digestSize>;

    Sha1();

    void update(const void* data, std::size_t size);
    void update(std::string_view data);
    void update(const std::string& data) { update(std::string_view(data)); }
    void update(const char* text) { update(std::string_view(text)); }

    Digest digest();
    std::string hexDigest();
    void reset();

    static Digest digestOf(std::string_view data);
    static std::string hex(std::string_view data);
    static std::string hex(const void* data, std::size_t size);

private:
    void processBlock(const std::uint8_t* block);

    std::uint32_t state_[5];
    std::uint8_t buffer_[blockSize];
    std::size_t bufferLength_;
    std::uint64_t totalLength_;
};

} // namespace nova
