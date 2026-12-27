#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Hex — bytes <-> hex text
//
//  Usage:
//      nova::Hex::encode("Hi");              // "4869"
//      nova::Hex::encodeUpper("Hi");         // "4869"  (letters -> "FFAB")
//      nova::Hex::encode(std::string("\xff\x00", 2));   // "ff00"
//      nova::Hex::decode("4869");            // "Hi"    (odd length / galat char -> EncodingError)
//      nova::Hex::encode(bytes, size);       // (uint8_t*, size_t) overload
//      nova::Hex::tryDecode("4g", out);      // false
//      nova::Hex::isValid("4869");           // true
// ============================================================
class Hex {
public:
    static std::string encode(std::string_view data);            // lowercase
    static std::string encodeUpper(std::string_view data);       // UPPERCASE
    static std::string encode(const std::uint8_t* data, std::size_t size, bool upper = false);
    static std::string encode(const char* data, std::size_t size, bool upper = false);
    static std::string encodeUpper(const std::uint8_t* data, std::size_t size);
    static std::string encodeUpper(const char* data, std::size_t size);

    static std::string decode(std::string_view text);               // throws EncodingError
    static bool tryDecode(std::string_view text, std::string& out);
    static bool isValid(std::string_view text);

    static int digit(char ch);   // '0'-'9' 'a'-'f' 'A'-'F' -> 0..15, warna -1
};

} // namespace nova
