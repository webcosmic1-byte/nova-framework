#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Punycode — RFC 3492 + IDN (xn--) domain helpers
//
//  Usage:
//      nova::Punycode::encode("münchen");        // "mnchen-3ya"
//      nova::Punycode::decode("mnchen-3ya");     // "münchen"
//      nova::Punycode::toAscii("münchen.de");    // "xn--mnchen-3ya.de"
//      nova::Punycode::toUnicode("xn--mnchen-3ya.de");   // "münchen.de"
//      nova::Punycode::isAscii("abc");           // true
//
//  encode() / decode() input UTF-8 me hai. Galat input -> EncodingError.
//  toAscii() / toUnicode() domain ke labels ko ek-ek karke badalte hain
//  ('.' par split). Jo label already ASCII hai usko chheda nahi jata.
// ============================================================
class Punycode {
public:
    static std::string encode(std::string_view unicode);   // "münchen" -> "mnchen-3ya"
    static std::string decode(std::string_view ascii);     // "mnchen-3ya" -> "münchen"

    static std::string toAscii(std::string_view domain);    // "münchen.de" -> "xn--mnchen-3ya.de"
    static std::string toUnicode(std::string_view domain);  // ulta

    static bool isAscii(std::string_view text);
};

} // namespace nova
