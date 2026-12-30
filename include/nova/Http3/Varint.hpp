#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace nova {
namespace Http3 {

// ============================================================
//  nova::Http3 — QUIC variable-length integers (RFC 9000 §16)
//
//  Varint ke 4 size hote hain, do sabse upar wale bits size batate hain:
//      2MSB  ->  1 byte : 00  (6-bit value,  0 .. 63)
//                2 byte : 01  (14-bit value, 0 .. 16383)
//                4 byte : 10  (30-bit value, 0 .. 2^30-1)
//                8 byte : 11  (62-bit value, 0 .. 2^62-1)
//
//  Usage:
//      std::string out = nova::Http3::encodeVarint(151288809941952652ULL);
//      std::size_t pos = 0;
//      std::uint64_t v = 0;
//      nova::Http3::decodeVarint(out, pos, v);   // true, pos aage badh gaya
//
//  Ye varint HTTP/3 ke har frame (type + length) aur QPACK ke integers
//  me use hote hain — isliye alag se test karna zaroori hai.
// ============================================================

// 2^62 - 1 — isse bada value varint me nahi ja sakta.
constexpr std::uint64_t kVarintMax = 4611686018427387903ULL;

// Value kaise encode hogi (1/2/4/8 bytes).
std::size_t varintLength(std::uint64_t value);

// Encode: hamesha sabse chhoti valid size use karta hai.
// value > kVarintMax ho to khaali string (ya false) milta hai.
std::string encodeVarint(std::uint64_t value);
bool encodeVarint(std::uint64_t value, std::string& out);

// Decode ka result — incomplete aur overflow alag-alag dikhte hain.
enum class VarintStatus {
    Ok,          // value mil gaya, pos aage badha
    Incomplete,  // bytes kam hain (pos nahi badla)
    Overflow     // 2^62 se bada — QUIC me possible hi nahi, par safety ke liye
};

// Ek varint padho. `pos` ko sirf Ok par aage badhata hai.
VarintStatus decodeVarint(const char* data, std::size_t size, std::size_t& pos,
                          std::uint64_t& out);
VarintStatus decodeVarint(const std::string& data, std::size_t& pos, std::uint64_t& out);

// Sasta wrapper: false = incomplete/overflow (pos waisa hi rehta hai).
bool tryDecodeVarint(const std::string& data, std::size_t& pos, std::uint64_t& out);

} // namespace Http3
} // namespace nova
