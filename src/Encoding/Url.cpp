// ============================================================
//  nova::Url — implementation (RFC 3986 percent-encoding)
// ============================================================

#include <nova/Encoding/Url.hpp>
#include <nova/Encoding/EncodingError.hpp>

#include <cctype>

namespace nova {

namespace {

const char kHexUpper[] = "0123456789ABCDEF";

bool isUnreserved(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
           c == '.' || c == '_' || c == '~';
}

int hexDigit(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

std::string encodeImpl(std::string_view text, bool keepSlash, bool form)
{
    std::string out;
    out.reserve(text.size() + text.size() / 4);

    for (char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (isUnreserved(c) || (keepSlash && c == '/')) {
            out += static_cast<char>(c);
        } else if (form && c == ' ') {
            out += '+';
        } else {
            out += '%';
            out += kHexUpper[c >> 4];
            out += kHexUpper[c & 0x0Fu];
        }
    }
    return out;
}

std::string decodeImpl(std::string_view text, bool form)
{
    std::string out;
    out.reserve(text.size());

    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch == '%') {
            if (i + 2 >= text.size()) {
                throw EncodingError("Url::decode: '%' ke baad 2 hex digit chahiye");
            }
            const int hi = hexDigit(text[i + 1]);
            const int lo = hexDigit(text[i + 2]);
            if (hi < 0 || lo < 0) {
                throw EncodingError(std::string("Url::decode: galat percent-encoding \"%") +
                                    text[i + 1] + text[i + 2] + "\"");
            }
            out += static_cast<char>((hi << 4) | lo);
            i += 2;
        } else if (form && ch == '+') {
            out += ' ';
        } else {
            out += ch;
        }
    }
    return out;
}

} // namespace

std::string Url::encode(std::string_view text) { return encodeImpl(text, false, false); }

std::string Url::encodeComponent(std::string_view text) { return encodeImpl(text, false, false); }

std::string Url::encodePath(std::string_view path) { return encodeImpl(path, true, false); }

std::string Url::decode(std::string_view text) { return decodeImpl(text, false); }

std::string Url::encodeForm(std::string_view text) { return encodeImpl(text, false, true); }

std::string Url::decodeForm(std::string_view text) { return decodeImpl(text, true); }

bool Url::isValid(std::string_view text)
{
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '%') continue;
        if (i + 2 >= text.size()) return false;
        if (hexDigit(text[i + 1]) < 0 || hexDigit(text[i + 2]) < 0) return false;
        i += 2;
    }
    return true;
}

} // namespace nova
