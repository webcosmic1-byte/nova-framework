#include <nova/Http3/Varint.hpp>

#include <cstddef>
#include <cstdint>
#include <string>

namespace nova {
namespace Http3 {

// Value kaise encode hogi — sabse chhoti size jo value hold kar sake.
std::size_t varintLength(std::uint64_t value)
{
    if (value < 64ULL) {
        return 1;
    }
    if (value < 16384ULL) {
        return 2;
    }
    if (value < 1073741824ULL) {
        return 4;
    }
    return 8;
}

bool encodeVarint(std::uint64_t value, std::string& out)
{
    if (value > kVarintMax) {
        return false;      // 62 bits se bada — varint me nahi ja sakta
    }

    const std::size_t len = varintLength(value);
    switch (len) {
    case 1:
        out.push_back(static_cast<char>(value));
        break;
    case 2: {
        // 01xxxxxx xxxxxxxx
        out.push_back(static_cast<char>(0x40u | (value >> 8)));
        out.push_back(static_cast<char>(value & 0xFFu));
        break;
    }
    case 4: {
        // 10xxxxxx ...
        out.push_back(static_cast<char>(0x80u | ((value >> 24) & 0x3Fu)));
        out.push_back(static_cast<char>((value >> 16) & 0xFFu));
        out.push_back(static_cast<char>((value >> 8) & 0xFFu));
        out.push_back(static_cast<char>(value & 0xFFu));
        break;
    }
    default: {
        // 11xxxxxx ...
        out.push_back(static_cast<char>(0xC0u | ((value >> 56) & 0x3Fu)));
        out.push_back(static_cast<char>((value >> 48) & 0xFFu));
        out.push_back(static_cast<char>((value >> 40) & 0xFFu));
        out.push_back(static_cast<char>((value >> 32) & 0xFFu));
        out.push_back(static_cast<char>((value >> 24) & 0xFFu));
        out.push_back(static_cast<char>((value >> 16) & 0xFFu));
        out.push_back(static_cast<char>((value >> 8) & 0xFFu));
        out.push_back(static_cast<char>(value & 0xFFu));
        break;
    }
    }
    return true;
}

std::string encodeVarint(std::uint64_t value)
{
    std::string out;
    encodeVarint(value, out);
    return out;
}

VarintStatus decodeVarint(const char* data, std::size_t size, std::size_t& pos,
                          std::uint64_t& out)
{
    if (pos >= size) {
        return VarintStatus::Incomplete;
    }

    const unsigned char first = static_cast<unsigned char>(data[pos]);
    const std::size_t len = static_cast<std::size_t>(1u) << (first >> 6);

    if (size - pos < len) {
        return VarintStatus::Incomplete;      // bytes kam hain, pos waisa hi
    }

    std::uint64_t value = static_cast<std::uint64_t>(first & 0x3Fu);
    for (std::size_t i = 1; i < len; ++i) {
        value = (value << 8) | static_cast<unsigned char>(data[pos + i]);
    }

    // 8-byte varint me 62 bits hi hote hain — upar ke bits set hue to galat.
    if (len == 8 && (value >> 62) != 0) {
        return VarintStatus::Overflow;
    }

    out = value;
    pos += len;
    return VarintStatus::Ok;
}

VarintStatus decodeVarint(const std::string& data, std::size_t& pos, std::uint64_t& out)
{
    return decodeVarint(data.data(), data.size(), pos, out);
}

bool tryDecodeVarint(const std::string& data, std::size_t& pos, std::uint64_t& out)
{
    std::size_t at = pos;
    std::uint64_t value = 0;
    if (decodeVarint(data, at, value) != VarintStatus::Ok) {
        return false;
    }
    pos = at;
    out = value;
    return true;
}

} // namespace Http3
} // namespace nova
