// ============================================================
//  nova::Punycode — implementation (RFC 3492)
// ============================================================

#include <nova/Encoding/Punycode.hpp>
#include <nova/Encoding/EncodingError.hpp>

#include <cstdint>
#include <vector>

namespace nova {

namespace {

const std::uint32_t kBase = 36;
const std::uint32_t kTMin = 1;
const std::uint32_t kTMax = 26;
const std::uint32_t kSkew = 38;
const std::uint32_t kDamp = 700;
const std::uint32_t kInitialBias = 72;
const std::uint32_t kInitialN = 128;

// ---- UTF-8 <-> code points ----

std::vector<std::uint32_t> utf8ToCodePoints(std::string_view text)
{
    std::vector<std::uint32_t> out;
    std::size_t i = 0;

    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        std::uint32_t cp = 0;
        std::size_t extra = 0;

        if (c < 0x80) {
            cp = c;
            extra = 0;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1Fu;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0Fu;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07u;
            extra = 3;
        } else {
            throw EncodingError("Punycode: invalid UTF-8 input");
        }

        if (i + extra >= text.size()) throw EncodingError("Punycode: invalid UTF-8 input");

        for (std::size_t k = 1; k <= extra; ++k) {
            const unsigned char cc = static_cast<unsigned char>(text[i + k]);
            if ((cc & 0xC0) != 0x80) throw EncodingError("Punycode: invalid UTF-8 input");
            cp = (cp << 6) | (cc & 0x3Fu);
        }

        // overlong / surrogates / range check
        if (extra == 1 && cp < 0x80) throw EncodingError("Punycode: invalid UTF-8 input");
        if (extra == 2 && cp < 0x800) throw EncodingError("Punycode: invalid UTF-8 input");
        if (extra == 3 && cp < 0x10000) throw EncodingError("Punycode: invalid UTF-8 input");
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            throw EncodingError("Punycode: invalid UTF-8 input");
        }

        out.push_back(cp);
        i += extra + 1;
    }
    return out;
}

std::string codePointsToUtf8(const std::vector<std::uint32_t>& cps)
{
    std::string out;
    for (std::uint32_t cp : cps) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

// ---- digit helpers ----

char encodeDigit(std::uint32_t d)
{
    if (d < 26) return static_cast<char>('a' + d);
    return static_cast<char>('0' + (d - 26));
}

int decodeDigit(char ch)
{
    if (ch >= 'a' && ch <= 'z') return ch - 'a';
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= '0' && ch <= '9') return ch - '0' + 26;
    return -1;
}

std::uint32_t adapt(std::uint32_t delta, std::uint32_t numPoints, bool firstTime)
{
    delta = firstTime ? delta / kDamp : delta >> 1;
    delta += delta / numPoints;

    std::uint32_t k = 0;
    while (delta > ((kBase - kTMin) * kTMax) / 2) {
        delta /= (kBase - kTMin);
        k += kBase;
    }
    return k + (kBase - kTMin + 1) * delta / (delta + kSkew);
}

// ============================================================
//  encode
// ============================================================
std::string punycodeEncode(const std::vector<std::uint32_t>& input)
{
    std::string out;
    std::size_t basic = 0;

    for (std::uint32_t cp : input) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
            ++basic;
        }
    }
    if (basic > 0) out += '-';

    std::uint32_t n = kInitialN;
    std::uint32_t delta = 0;
    std::uint32_t bias = kInitialBias;
    std::size_t h = basic;

    while (h < input.size()) {
        std::uint32_t m = 0xFFFFFFFFu;
        for (std::uint32_t cp : input) {
            if (cp >= n && cp < m) m = cp;
        }
        if (m == 0xFFFFFFFFu) throw EncodingError("Punycode::encode: input has no code point >= n");

        delta += (m - n) * static_cast<std::uint32_t>(h + 1);
        n = m;

        for (std::uint32_t cp : input) {
            if (cp < n) {
                ++delta;
            } else if (cp == n) {
                std::uint32_t q = delta;
                for (std::uint32_t k = kBase;; k += kBase) {
                    const std::uint32_t t = (k <= bias) ? kTMin : (k >= bias + kTMax ? kTMax : k - bias);
                    if (q < t) break;
                    out += encodeDigit(t + (q - t) % (kBase - t));
                    q = (q - t) / (kBase - t);
                }
                out += encodeDigit(q);
                bias = adapt(delta, static_cast<std::uint32_t>(h + 1), h == basic);
                delta = 0;
                ++h;
            }
        }
        ++delta;
        ++n;
    }
    return out;
}

// ============================================================
//  decode
// ============================================================
std::vector<std::uint32_t> punycodeDecode(std::string_view input)
{
    std::vector<std::uint32_t> out;

    // last '-' tak ka hissa basic (ASCII) code points hai
    std::size_t start = 0;
    const std::size_t delimiter = input.rfind('-');
    if (delimiter != std::string_view::npos) {
        for (std::size_t i = 0; i < delimiter; ++i) {
            const unsigned char c = static_cast<unsigned char>(input[i]);
            if (c >= 0x80) throw EncodingError("Punycode::decode: basic part is not ASCII");
            out.push_back(c);
        }
        start = delimiter + 1;
    }

    std::uint32_t n = kInitialN;
    std::uint32_t i = 0;
    std::uint32_t bias = kInitialBias;
    std::size_t pos = start;

    while (pos < input.size()) {
        const std::uint32_t oldI = i;
        std::uint32_t w = 1;

        for (std::uint32_t k = kBase;; k += kBase) {
            if (pos >= input.size()) throw EncodingError("Punycode::decode: truncated input");
            const int digit = decodeDigit(input[pos++]);
            if (digit < 0) throw EncodingError("Punycode::decode: invalid character");
            const std::uint32_t d = static_cast<std::uint32_t>(digit);
            // RFC 3492 §6.2: overflow detect karo (warna wrap hokar galat code point banta tha)
            if (w == 0 || d > (0xFFFFFFFFu - i) / w) throw EncodingError("Punycode::decode: overflow");
            i += d * w;

            const std::uint32_t t = (k <= bias) ? kTMin : (k >= bias + kTMax ? kTMax : k - bias);
            if (d < t) break;
            if (w > 0xFFFFFFFFu / (kBase - t)) throw EncodingError("Punycode::decode: overflow");
            w *= (kBase - t);
        }

        const std::uint32_t count = static_cast<std::uint32_t>(out.size() + 1);
        bias = adapt(i - oldI, count, oldI == 0);
        const std::uint32_t delta = i / count;
        if (n > 0xFFFFFFFFu - delta) throw EncodingError("Punycode::decode: overflow");
        n += delta;
        i %= count;

        if (n > 0x10FFFF || (n >= 0xD800 && n <= 0xDFFF)) {
            throw EncodingError("Punycode::decode: code point out of range");
        }
        out.insert(out.begin() + static_cast<std::ptrdiff_t>(i), n);
        ++i;
    }
    return out;
}

} // namespace

// ============================================================
//  public API
// ============================================================

std::string Punycode::encode(std::string_view unicode)
{
    return punycodeEncode(utf8ToCodePoints(unicode));
}

std::string Punycode::decode(std::string_view ascii)
{
    return codePointsToUtf8(punycodeDecode(ascii));
}

bool Punycode::isAscii(std::string_view text)
{
    for (char ch : text) {
        if (static_cast<unsigned char>(ch) >= 0x80) return false;
    }
    return true;
}

std::string Punycode::toAscii(std::string_view domain)
{
    std::string out;
    bool first = true;

    std::size_t start = 0;
    while (start <= domain.size()) {
        std::size_t dot = domain.find('.', start);
        if (dot == std::string_view::npos) dot = domain.size();
        const std::string_view label = domain.substr(start, dot - start);

        if (!first) out += '.';
        first = false;

        if (label.empty() || isAscii(label)) {
            out += label;
        } else {
            out += "xn--";
            out += encode(label);
        }

        if (dot == domain.size()) break;
        start = dot + 1;
    }
    return out;
}

std::string Punycode::toUnicode(std::string_view domain)
{
    std::string out;
    bool first = true;

    std::size_t start = 0;
    while (start <= domain.size()) {
        std::size_t dot = domain.find('.', start);
        if (dot == std::string_view::npos) dot = domain.size();
        const std::string_view label = domain.substr(start, dot - start);

        if (!first) out += '.';
        first = false;

        // "xn--" case-insensitive check
        const bool isPuny = label.size() > 4 &&
                            (label[0] == 'x' || label[0] == 'X') && (label[1] == 'n' || label[1] == 'N') &&
                            label[2] == '-' && label[3] == '-';

        if (isPuny) {
            out += decode(label.substr(4));
        } else {
            out += label;
        }

        if (dot == domain.size()) break;
        start = dot + 1;
    }
    return out;
}

} // namespace nova
