#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Base64 — standard Base64 (RFC 4648 section 4)
//
//  Usage:
//      nova::Base64::encode("Hello");           // "SGVsbG8="
//      nova::Base64::decode("SGVsbG8=");        // "Hello"   (galat input -> EncodingError)
//      nova::Base64::tryDecode(text, out);      // false = galat, kabhi throw nahi
//      nova::Base64::isValid("SGVsbG8=");       // true
//
//  decode() spaces / newlines ignore karta hai (MIME style line breaks chalte
//  hain), par galat character ya galat length par EncodingError throw hota hai.
// ============================================================
class Base64 {
public:
    static std::string encode(std::string_view data);
    static std::string encode(const std::uint8_t* data, std::size_t size);

    static std::string decode(std::string_view text);              // throws EncodingError
    static bool tryDecode(std::string_view text, std::string& out); // false on bad input
    static bool isValid(std::string_view text);

    static std::size_t encodedSize(std::size_t size);   // padding ke saath
    static std::size_t decodedSize(std::string_view text);  // '=' hata kar
};

// ============================================================
//  nova::Base64Url — URL-safe Base64 (RFC 4648 section 5)
//
//  '+' -> '-', '/' -> '_', padding optional.
//
//  Usage:
//      nova::Base64Url::encode("Hello");           // "SGVsbG8"      (padding = false)
//      nova::Base64Url::encode("Hello", true);     // "SGVsbG8="
//      nova::Base64Url::decode("SGVsbG8");         // "Hello"
//      nova::Base64Url::decode("SGVsbG8=");        // "Hello"        (padding ho to bhi chalega)
//
//  decode() standard base64 alphabet (+ /) bhi le leta hai — dono chalte hain.
// ============================================================
class Base64Url {
public:
    static std::string encode(std::string_view data, bool padding = false);
    static std::string encode(const std::uint8_t* data, std::size_t size, bool padding = false);

    static std::string decode(std::string_view text);              // throws EncodingError
    static bool tryDecode(std::string_view text, std::string& out);
    static bool isValid(std::string_view text);
};

} // namespace nova
