// ============================================================
//  nova::Base64 / nova::Base64Url — implementation (RFC 4648)
// ============================================================

#include <nova/Encoding/Base64.hpp>
#include <nova/Encoding/EncodingError.hpp>

namespace nova {

namespace {

const char kStdAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
const char kUrlAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string encodeWith(const char* alphabet, const std::uint8_t* data, std::size_t size, bool padding)
{
    std::string out;
    out.reserve((size + 2) / 3 * 4);

    std::size_t i = 0;
    while (i + 3 <= size) {
        const std::uint32_t block = (static_cast<std::uint32_t>(data[i]) << 16) |
                                    (static_cast<std::uint32_t>(data[i + 1]) << 8) |
                                    static_cast<std::uint32_t>(data[i + 2]);
        out += alphabet[(block >> 18) & 0x3Fu];
        out += alphabet[(block >> 12) & 0x3Fu];
        out += alphabet[(block >> 6) & 0x3Fu];
        out += alphabet[block & 0x3Fu];
        i += 3;
    }

    const std::size_t rest = size - i;
    if (rest == 1) {
        const std::uint32_t block = static_cast<std::uint32_t>(data[i]) << 16;
        out += alphabet[(block >> 18) & 0x3Fu];
        out += alphabet[(block >> 12) & 0x3Fu];
        if (padding) out += "==";
    } else if (rest == 2) {
        const std::uint32_t block = (static_cast<std::uint32_t>(data[i]) << 16) |
                                    (static_cast<std::uint32_t>(data[i + 1]) << 8);
        out += alphabet[(block >> 18) & 0x3Fu];
        out += alphabet[(block >> 12) & 0x3Fu];
        out += alphabet[(block >> 6) & 0x3Fu];
        if (padding) out += '=';
    }
    return out;
}

// -1 = alphabet me nahi, -2 = '=' (padding), warna 0..63
// alphabet ke do punctuation chars hi allowed (standard "+/" ya url "-_"),
// pehle dono pair accept hote the -> Base64::isValid url-safe data par bhi true deta tha
int decodeValue(char ch, bool lenient)
{
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    // Base64Url::decode documented leniency: url-safe alphabet ke saath standard bhi chalta hai
    if (lenient) {
        if (ch == '-') return 62;
        if (ch == '_') return 63;
    }
    if (ch == '=') return -2;
    return -1;
}

bool isSpace(char ch) { return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t'; }

bool decodeWith(const std::string_view& text, std::string& out, bool lenient)
{
    out.clear();
    out.reserve(text.size() / 4 * 3 + 3);

    std::uint32_t buffer = 0;
    int bits = 0;
    std::size_t digits = 0;
    std::size_t padding = 0;
    bool sawPadding = false;

    for (char ch : text) {
        if (isSpace(ch)) continue;

        const int value = decodeValue(ch, lenient);
        if (value == -2) {
            sawPadding = true;
            ++padding;
            continue;
        }
        if (value < 0) return false;       // galat character
        if (sawPadding) return false;      // '=' ke baad data nahi aa sakta

        buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
        bits += 6;
        ++digits;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((buffer >> bits) & 0xFFu);
        }
    }

    // Bacha hua 6-bit group '=' se poora hona chahiye (1 char = 6 bits galat)
    if (digits % 4 == 1) return false;
    // '=' sirf 1 ya 2 ho sakta hai aur tabhi jab group poora ho (RFC 4648 §4)
    if (padding > 2) return false;
    if (padding > 0 && (digits + padding) % 4 != 0) return false;
    // RFC 4648 strict: last group ke unused bits zero hone chahiye (canonical form).
    // Pehle ye check khaali if-block tha (dead code) -> non-canonical base64 pass ho jata tha.
    if (bits > 0 && (buffer & ((1u << bits) - 1u)) != 0) return false;
    return true;
}

} // namespace

// ============================================================
//  Base64
// ============================================================

std::string Base64::encode(std::string_view data)
{
    return encodeWith(kStdAlphabet, reinterpret_cast<const std::uint8_t*>(data.data()), data.size(), true);
}

std::string Base64::encode(const std::uint8_t* data, std::size_t size)
{
    return encodeWith(kStdAlphabet, data, size, true);
}

std::string Base64::decode(std::string_view text)
{
    std::string out;
    if (!decodeWith(text, out, false)) throw EncodingError("Base64::decode: invalid Base64 text");
    return out;
}

bool Base64::tryDecode(std::string_view text, std::string& out)
{
    std::string tmp;
    if (!decodeWith(text, tmp, false)) return false;
    out = std::move(tmp);
    return true;
}

bool Base64::isValid(std::string_view text)
{
    std::string tmp;
    return decodeWith(text, tmp, false);
}

std::size_t Base64::encodedSize(std::size_t size) { return (size + 2) / 3 * 4; }

std::size_t Base64::decodedSize(std::string_view text)
{
    std::size_t count = 0;
    for (char ch : text) {
        if (isSpace(ch) || ch == '=') continue;
        ++count;
    }
    // poore 4-char groups = 3 bytes, bacha hua 2-char group = 1 byte, 3-char = 2 bytes
    // (pehle '=' ko total me jodkar /4*3 karte the -> adhoora group kat jata tha)
    std::size_t bytes = (count / 4) * 3;
    const std::size_t rest = count % 4;
    if (rest == 2) bytes += 1;
    else if (rest == 3) bytes += 2;
    return bytes;
}

// ============================================================
//  Base64Url
// ============================================================

std::string Base64Url::encode(std::string_view data, bool padding)
{
    return encodeWith(kUrlAlphabet, reinterpret_cast<const std::uint8_t*>(data.data()), data.size(), padding);
}

std::string Base64Url::encode(const std::uint8_t* data, std::size_t size, bool padding)
{
    return encodeWith(kUrlAlphabet, data, size, padding);
}

std::string Base64Url::decode(std::string_view text)
{
    std::string out;
    if (!decodeWith(text, out, true)) throw EncodingError("Base64Url::decode: invalid Base64Url text");
    return out;
}

bool Base64Url::tryDecode(std::string_view text, std::string& out)
{
    std::string tmp;
    if (!decodeWith(text, tmp, true)) return false;
    out = std::move(tmp);
    return true;
}

bool Base64Url::isValid(std::string_view text)
{
    std::string tmp;
    return decodeWith(text, tmp, true);
}

} // namespace nova
