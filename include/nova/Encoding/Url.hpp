#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Url — URL percent-encoding (RFC 3986)
//
//  Usage:
//      nova::Url::encode("a b&c");            // "a%20b%26c"
//      nova::Url::encode("file/name.txt");    // "file%2Fname.txt"
//      nova::Url::encodePath("file/name.txt");// "file/name.txt"   ('/' bacha rehta hai)
//      nova::Url::decode("a%20b%26c");        // "a b&c"
//      nova::Url::encodeForm("a b");          // "a+b"      (HTML form / query style)
//      nova::Url::decodeForm("a+b");          // "a b"
//      nova::Url::isValid("a%20b");           // true
//
//  encode(): sirf unreserved rehte hain -> A-Z a-z 0-9 - . _ ~
//  decode(): %XX ko byte banata hai; '+' ko '+' hi rehta hai (decodeForm
//  usko space banata hai). Galat %XX -> EncodingError.
// ============================================================
class Url {
public:
    static std::string encode(std::string_view text);
    static std::string encodeComponent(std::string_view text);   // encode() jaisa hi
    static std::string encodePath(std::string_view path);        // '/' ko chhod kar encode

    static std::string decode(std::string_view text);             // throws EncodingError
    static std::string encodeForm(std::string_view text);         // space -> '+'
    static std::string decodeForm(std::string_view text);         // '+' -> space

    static bool isValid(std::string_view text);                   // har % ke baad 2 hex?
};

} // namespace nova
