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
int decodeValue(char ch)
{
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+' || ch == '-') return 62;
    if (ch == '/' || ch == '_') return 63;
    if (ch == '=') return -2;
    return -1;
}

bool isSpace(char ch) { return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t'; }

bool decodeWith(const std::string_view& text, std::string& out)
{
    out.clear();
    out.reserve(text.size() / 4 * 3 + 3);

    std::uint32_t buffer = 0;
    int bits = 0;
    std::size_t digits = 0;
    bool sawPadding = false;

    for (char ch : text) {
        if (isSpace(ch)) continue;

        const int value = decodeValue(ch);
        if (value == -2) {
            sawPadding = true;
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
    if (!decodeWith(text, out)) throw EncodingError("Base64::decode: invalid Base64 text");
    return out;
}

bool Base64::tryDecode(std::string_view text, std::string& out)
{
    std::string tmp;
    if (!decodeWith(text, tmp)) return false;
    out = std::move(tmp);
    return true;
}

bool Base64::isValid(std::string_view text)
{
    std::string tmp;
    return decodeWith(text, tmp);
}

std::size_t Base64::encodedSize(std::size_t size) { return (size + 2) / 3 * 4; }

std::size_t Base64::decodedSize(std::string_view text)
{
    std::size_t count = 0;
    std::size_t padding = 0;
    for (char ch : text) {
        if (isSpace(ch)) continue;
        if (ch == '=') {
            ++padding;
        } else {
            ++count;
        }
    }
    (void)count;
    // poore 4-char groups = 3 bytes; '=' ek group ko 1 byte kam karta hai
    const std::size_t total = count + padding;
    if (total < 4) {
        // Adhoora group: padding ke saath valid nahi. '=' wale input par
        // pehle unsigned underflow ho jata tha (SIZE_MAX).
        if (padding > 0) return 0;
        return (count * 6) / 8;   // 1 char -> 0, 2 -> 1, 3 -> 2 bytes
    }
    std::size_t bytes = total / 4 * 3;
    if (padding >= 1) {
        const std::size_t drop = padding == 1 ? 1 : 2;
        bytes = bytes > drop ? bytes - drop : 0;
    }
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
    if (!decodeWith(text, out)) throw EncodingError("Base64Url::decode: invalid Base64Url text");
    return out;
}

bool Base64Url::tryDecode(std::string_view text, std::string& out)
{
    std::string tmp;
    if (!decodeWith(text, tmp)) return false;
    out = std::move(tmp);
    return true;
}

bool Base64Url::isValid(std::string_view text)
{
    std::string tmp;
    return decodeWith(text, tmp);
}

} // namespace nova
