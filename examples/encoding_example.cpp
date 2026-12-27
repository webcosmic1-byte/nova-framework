// ============================================================
//  nova::Encoding — chhota example (Base64, Hex, Url, Html, Punycode)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_encoding_example
// ============================================================

#include <nova/Encoding.hpp>

#include <iostream>

int main()
{
    // ---- Base64 ----
    const std::string b64 = nova::Base64::encode("Hello, Nova!");
    std::cout << "Base64 encode : " << b64 << "\n";
    std::cout << "Base64 decode : " << nova::Base64::decode(b64) << "\n";
    std::cout << "Base64Url     : " << nova::Base64Url::encode("Hello, Nova!") << "\n";

    // ---- Hex ----
    std::cout << "Hex encode    : " << nova::Hex::encode("Hi") << "\n";
    std::cout << "Hex decode    : " << nova::Hex::decode("4869") << "\n";

    // ---- Url ----
    std::cout << "Url encode    : " << nova::Url::encode("a b&c") << "\n";
    std::cout << "Url decode    : " << nova::Url::decode("a%20b%26c") << "\n";
    std::cout << "Url path      : " << nova::Url::encodePath("file/name.txt") << "\n";
    std::cout << "Url form      : " << nova::Url::encodeForm("a b") << "\n";

    // ---- Html ----
    std::cout << "Html escape   : " << nova::Html::escape("<b>Tom & Jerry</b>") << "\n";
    std::cout << "Html unescape : " << nova::Html::unescape("&lt;b&gt;Tom &amp; Jerry&lt;/b&gt;") << "\n";

    // ---- Punycode / IDN ----
    std::cout << "Punycode      : " << nova::Punycode::encode("m\xc3\xbcnchen") << "\n";
    std::cout << "toAscii       : " << nova::Punycode::toAscii("m\xc3\xbcnchen.de") << "\n";
    std::cout << "toUnicode     : " << nova::Punycode::toUnicode("xn--mnchen-3ya.de") << "\n";
    std::cout << "Hindi domain  : " << nova::Punycode::toAscii("\xe0\xa4\xad\xe0\xa4\xbe\xe0\xa4\xb0\xe0\xa4\xa4.in") << "\n";

    // galat input -> EncodingError (tryDecode / isValid throw nahi karte)
    std::string out;
    std::cout << "tryDecode bad : " << (nova::Base64::tryDecode("@@@", out) ? "ok" : "false") << "\n";
    return 0;
}
