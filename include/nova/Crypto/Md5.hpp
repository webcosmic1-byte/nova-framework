#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Md5 — MD5 (RFC 1321)
//
//  NOTE: MD5 ab security ke liye safe nahi hai (collision aasan hai).
//  Sirf checksum / legacy / UUID v3 jaisi jagah ke liye. Naye kaam me
//  Sha256 use karo.
//
//  Usage:
//      nova::Md5::hex("hello");          // "5d41402abc4b2a76b9719d911017c592"
//      nova::Md5::digest("hello");       // std::array<uint8_t, 16>
// ============================================================
class Md5 {
public:
    static constexpr std::size_t digestSize = 16;
    static constexpr std::size_t blockSize = 64;

    using Digest = std::array<std::uint8_t, digestSize>;

    Md5();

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

    std::uint32_t state_[4];
    std::uint8_t buffer_[blockSize];
    std::size_t bufferLength_;
    std::uint64_t totalLength_;
};

} // namespace nova
