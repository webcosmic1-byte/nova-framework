// ============================================================
//  nova::Html — implementation (escape / unescape)
// ============================================================

#include <nova/Encoding/Html.hpp>

#include <string>

namespace nova {

namespace {

void appendCodePoint(std::string& out, unsigned long cp)
{
    // UTF-8 encode
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp <= 0x10FFFF) {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// named entity -> text (bina & aur ; ke)
const char* lookupNamed(const std::string& name)
{
    if (name == "amp") return "&";
    if (name == "lt") return "<";
    if (name == "gt") return ">";
    if (name == "quot") return "\"";
    if (name == "apos") return "'";
    if (name == "nbsp") return "\xC2\xA0";      // U+00A0
    if (name == "copy") return "\xC2\xA9";      // (c)
    if (name == "reg") return "\xC2\xAE";       // (R)
    if (name == "trade") return "\xE2\x84\xA2"; // TM
    if (name == "hellip") return "\xE2\x80\xA6";
    if (name == "mdash") return "\xE2\x80\x94";
    if (name == "ndash") return "\xE2\x80\x93";
    if (name == "laquo") return "\xC2\xAB";
    if (name == "raquo") return "\xC2\xBB";
    if (name == "euro") return "\xE2\x82\xAC";
    if (name == "pound") return "\xC2\xA3";
    if (name == "yen") return "\xC2\xA5";
    if (name == "rupee") return "\xE2\x82\xB9";  // U+20B9 (naya rupee sign)
    return nullptr;
}

} // namespace

std::string Html::escape(std::string_view text)
{
    std::string out;
    out.reserve(text.size() + text.size() / 8);

    for (char ch : text) {
        switch (ch) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default: out += ch; break;
        }
    }
    return out;
}

std::string Html::escapeAttribute(std::string_view text) { return escape(text); }

std::string Html::unescape(std::string_view text)
{
    std::string out;
    out.reserve(text.size());

    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '&') {
            out += text[i];
            continue;
        }

        // ';' dhoondo (max 32 char aage tak)
        std::size_t end = text.find(';', i + 1);
        if (end == std::string_view::npos || end - i > 32) {
            out += text[i];
            continue;
        }

        const std::string body(text.substr(i + 1, end - i - 1));
        if (body.empty()) {
            out += text[i];
            continue;
        }

        if (body[0] == '#') {
            // numeric: &#65; ya &#x41;
            unsigned long cp = 0;
            bool ok = false;
            if (body.size() > 2 && (body[1] == 'x' || body[1] == 'X')) {
                ok = true;
                for (std::size_t k = 2; k < body.size(); ++k) {
                    const char c = body[k];
                    int d = -1;
                    if (c >= '0' && c <= '9') d = c - '0';
                    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                    if (d < 0) { ok = false; break; }
                    cp = cp * 16 + static_cast<unsigned long>(d);
                    if (cp > 0x10FFFF) { ok = false; break; }
                }
            } else if (body.size() > 1) {
                ok = true;
                for (std::size_t k = 1; k < body.size(); ++k) {
                    if (body[k] < '0' || body[k] > '9') { ok = false; break; }
                    cp = cp * 10 + static_cast<unsigned long>(body[k] - '0');
                    if (cp > 0x10FFFF) { ok = false; break; }
                }
            }
            // surrogates / NUL / range se bahar -> U+FFFD (invalid UTF-8 ya NUL byte nahi)
            if (ok && (cp == 0 || (cp >= 0xD800 && cp <= 0xDFFF))) cp = 0xFFFD;
            if (ok) {
                appendCodePoint(out, cp);
                i = end;
                continue;
            }
            out += text[i];
            continue;
        }

        const char* named = lookupNamed(body);
        if (named != nullptr) {
            out += named;
            i = end;
        } else {
            out += text[i];
        }
    }
    return out;
}

} // namespace nova
