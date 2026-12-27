// ============================================================
//  nova::Crypto — implementation (helpers)
// ============================================================

#include <nova/Crypto/Crypto.hpp>
#include <nova/Random.hpp>

namespace nova {

std::vector<std::uint8_t> Crypto::randomBytes(std::size_t count)
{
    return Random::secureBytes(count);
}

std::string Crypto::randomKey(std::size_t count)
{
    const auto bytes = Random::secureBytes(count);
    return std::string(bytes.begin(), bytes.end());
}

std::string Crypto::randomHex(std::size_t byteCount)
{
    const auto bytes = Random::secureBytes(byteCount);
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(byteCount * 2);
    for (std::uint8_t b : bytes) {
        out += kHex[b >> 4];
        out += kHex[b & 0x0Fu];
    }
    return out;
}

bool Crypto::constantTimeEquals(std::string_view a, std::string_view b)
{
    // length alag ho to bhi poori loop chalti hai (time same rehta hai)
    const std::size_t maxLength = a.size() > b.size() ? a.size() : b.size();
    // Length diff ko poore 64-bit me rakho (unsigned char me truncate karne se
    // 256 ke multiple length-difference "equal" ho jata tha).
    std::uint64_t diff = static_cast<std::uint64_t>(a.size() ^ b.size());
    for (std::size_t i = 0; i < maxLength; ++i) {
        const unsigned char x = i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
        const unsigned char y = i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
        diff |= static_cast<unsigned char>(x ^ y);
    }
    return diff == 0;
}

void Crypto::wipe(void* data, std::size_t size)
{
    volatile std::uint8_t* p = static_cast<volatile std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) p[i] = 0;
}

void Crypto::wipe(std::string& text)
{
    if (!text.empty()) wipe(&text[0], text.size());
    text.clear();
}

} // namespace nova
