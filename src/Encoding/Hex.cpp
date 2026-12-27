// ============================================================
//  nova::Hex — implementation
// ============================================================

#include <nova/Encoding/Hex.hpp>
#include <nova/Encoding/EncodingError.hpp>

namespace nova {

namespace {

const char kLower[] = "0123456789abcdef";
const char kUpper[] = "0123456789ABCDEF";

} // namespace

int Hex::digit(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

std::string Hex::encode(std::string_view data)
{
    return encode(reinterpret_cast<const std::uint8_t*>(data.data()), data.size(), false);
}

std::string Hex::encodeUpper(std::string_view data)
{
    return encode(reinterpret_cast<const std::uint8_t*>(data.data()), data.size(), true);
}

std::string Hex::encodeUpper(const std::uint8_t* data, std::size_t size)
{
    return encode(data, size, true);
}

std::string Hex::encode(const char* data, std::size_t size, bool upper)
{
    return encode(reinterpret_cast<const std::uint8_t*>(data), size, upper);
}

std::string Hex::encodeUpper(const char* data, std::size_t size)
{
    return encode(reinterpret_cast<const std::uint8_t*>(data), size, true);
}

std::string Hex::encode(const std::uint8_t* data, std::size_t size, bool upper)
{
    const char* table = upper ? kUpper : kLower;
    std::string out;
    out.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        out += table[data[i] >> 4];
        out += table[data[i] & 0x0Fu];
    }
    return out;
}

bool Hex::tryDecode(std::string_view text, std::string& out)
{
    out.clear();
    if (text.size() % 2 != 0) return false;

    out.reserve(text.size() / 2);
    for (std::size_t i = 0; i < text.size(); i += 2) {
        const int hi = digit(text[i]);
        const int lo = digit(text[i + 1]);
        if (hi < 0 || lo < 0) {
            out.clear();
            return false;
        }
        out += static_cast<char>((hi << 4) | lo);
    }
    return true;
}

std::string Hex::decode(std::string_view text)
{
    std::string out;
    if (!tryDecode(text, out)) throw EncodingError("Hex::decode: invalid hex text");
    return out;
}

bool Hex::isValid(std::string_view text)
{
    if (text.size() % 2 != 0) return false;
    for (char ch : text) {
        if (digit(ch) < 0) return false;
    }
    return true;
}

} // namespace nova
