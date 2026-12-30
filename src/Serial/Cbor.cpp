// ============================================================
//  nova::Cbor — implementation (RFC 8949)
// ============================================================

#include <nova/Serial/Cbor.hpp>
#include <nova/Format/FormatError.hpp>

#include <cstdint>
#include <cstring>

namespace nova {

namespace {

void writeHead(std::string& out, int majorType, std::uint64_t value)
{
    const auto major = static_cast<std::uint8_t>(majorType << 5);
    if (value < 24) {
        out += static_cast<char>(major | value);
    } else if (value <= 0xFF) {
        out += static_cast<char>(major | 24);
        out += static_cast<char>(value);
    } else if (value <= 0xFFFF) {
        out += static_cast<char>(major | 25);
        out += static_cast<char>((value >> 8) & 0xFFu);
        out += static_cast<char>(value & 0xFFu);
    } else if (value <= 0xFFFFFFFFULL) {
        out += static_cast<char>(major | 26);
        for (int i = 3; i >= 0; --i) out += static_cast<char>((value >> (i * 8)) & 0xFFu);
    } else {
        out += static_cast<char>(major | 27);
        for (int i = 7; i >= 0; --i) out += static_cast<char>((value >> (i * 8)) & 0xFFu);
    }
}

void encodeValue(std::string& out, const Json& value)
{
    if (value.isNull()) {
        out += static_cast<char>(0xF6);
        return;
    }
    if (value.isBoolean()) {
        out += static_cast<char>(value.toBool() ? 0xF5 : 0xF4);
        return;
    }
    if (value.isNumberInteger()) {
        const long long v = value.toLong();
        if (v >= 0) writeHead(out, 0, static_cast<std::uint64_t>(v));
        else writeHead(out, 1, static_cast<std::uint64_t>(-1 - v));
        return;
    }
    if (value.isNumber()) {
        out += static_cast<char>(0xFB);
        const double d = value.toDouble();
        std::uint64_t bits = 0;
        std::memcpy(&bits, &d, 8);
        for (int i = 7; i >= 0; --i) out += static_cast<char>((bits >> (i * 8)) & 0xFFu);
        return;
    }
    if (value.isString()) {
        const std::string text = value.asString();
        writeHead(out, 3, text.size());
        out += text;
        return;
    }
    if (value.isBinary()) {
        const auto bytes = value.getBinary();
        writeHead(out, 2, bytes.size());
        out.append(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return;
    }
    if (value.isArray()) {
        writeHead(out, 4, value.size());
        for (std::size_t i = 0; i < value.size(); ++i) encodeValue(out, value[i]);
        return;
    }
    const auto keys = value.keys();
    writeHead(out, 5, keys.size());
    for (const auto& key : keys) {
        writeHead(out, 3, key.size());
        out += key;
        encodeValue(out, value[key]);
    }
}

std::uint64_t readArg(std::string_view data, std::size_t& pos, std::uint8_t additional)
{
    if (additional < 24) return additional;
    int bytes = 0;
    if (additional == 24) bytes = 1;
    else if (additional == 25) bytes = 2;
    else if (additional == 26) bytes = 4;
    else if (additional == 27) bytes = 8;
    else throw FormatError("Cbor: ye additional info support nahi hai");

    if (pos + static_cast<std::size_t>(bytes) > data.size()) throw FormatError("Cbor: data adhura");
    std::uint64_t v = 0;
    for (int i = 0; i < bytes; ++i) v = (v << 8) | static_cast<std::uint8_t>(data[pos++]);
    return v;
}

// nesting ki depth limit (Xml.cpp kMaxDepth jaisa hi hardening)
constexpr int kMaxDepth = 256;

Json decodeValue(std::string_view data, std::size_t& pos, int depth)
{
    if (depth > kMaxDepth) throw FormatError("Cbor: nesting bahut gehri hai");
    if (pos >= data.size()) throw FormatError("Cbor: data adhura");
    const auto byte = static_cast<std::uint8_t>(data[pos++]);
    const int major = byte >> 5;
    const std::uint8_t additional = byte & 0x1Fu;

    switch (major) {
    case 0: {
        const std::uint64_t v = readArg(data, pos, additional);
        // INT64_MAX se bada value unsigned hi rakho (warna -ve ban jata tha)
        if (v > 0x7FFFFFFFFFFFFFFFULL) return Json(v);
        return Json(static_cast<long long>(v));
    }
    case 1: {
        const std::uint64_t v = readArg(data, pos, additional);
        // -1 - v signed long long me overflow karta tha (UB) -> range check
        if (v > 0x7FFFFFFFFFFFFFFFULL) throw FormatError("Cbor: negative int range se bahar");
        return Json(-1 - static_cast<long long>(v));
    }
    case 2: {
        const std::uint64_t n = readArg(data, pos, additional);
        if (n > data.size() - pos) throw FormatError("Cbor: bytes adhure");
        std::vector<std::uint8_t> bytes(data.begin() + static_cast<std::ptrdiff_t>(pos),
                                        data.begin() + static_cast<std::ptrdiff_t>(pos + n));
        pos += static_cast<std::size_t>(n);
        return Json::binary(bytes);
    }
    case 3: {
        const std::uint64_t n = readArg(data, pos, additional);
        if (n > data.size() - pos) throw FormatError("Cbor: string adhuri");
        const std::string text(data.substr(pos, static_cast<std::size_t>(n)));
        pos += static_cast<std::size_t>(n);
        return Json(text);
    }
    case 4: {
        const std::uint64_t n = readArg(data, pos, additional);
        Json array = Json::array();
        for (std::uint64_t i = 0; i < n; ++i) array.pushBack(decodeValue(data, pos, depth + 1));
        return array;
    }
    case 5: {
        const std::uint64_t n = readArg(data, pos, additional);
        Json object = Json::object();
        for (std::uint64_t i = 0; i < n; ++i) {
            const Json key = decodeValue(data, pos, depth + 1);
            if (!key.isString()) throw FormatError("Cbor: map key string honi chahiye");
            object[key.asString()] = decodeValue(data, pos, depth + 1);
        }
        return object;
    }
    case 6: {   // tag — andar ki value hi de do
        readArg(data, pos, additional);
        return decodeValue(data, pos, depth + 1);
    }
    case 7: {
        if (additional == 20) return Json(false);
        if (additional == 21) return Json(true);
        if (additional == 22 || additional == 23) return Json();
        if (additional == 26) {
            if (pos + 4 > data.size()) throw FormatError("Cbor: float adhura");
            std::uint32_t bits = 0;
            for (int i = 0; i < 4; ++i) bits = (bits << 8) | static_cast<std::uint8_t>(data[pos++]);
            float f = 0;
            std::memcpy(&f, &bits, 4);
            return Json(static_cast<double>(f));
        }
        if (additional == 27) {
            if (pos + 8 > data.size()) throw FormatError("Cbor: double adhura");
            std::uint64_t bits = 0;
            for (int i = 0; i < 8; ++i) bits = (bits << 8) | static_cast<std::uint8_t>(data[pos++]);
            double d = 0;
            std::memcpy(&d, &bits, 8);
            return Json(d);
        }
        throw FormatError("Cbor: ye simple value support nahi hai");
    }
    }
    throw FormatError("Cbor: galat major type");
}

} // namespace

std::string Cbor::encode(const Json& value)
{
    std::string out;
    encodeValue(out, value);
    return out;
}

Json Cbor::decode(std::string_view bytes)
{
    std::size_t pos = 0;
    Json value = decodeValue(bytes, pos, 0);
    if (pos != bytes.size()) throw FormatError("Cbor: aakhir me faltu bytes");
    return value;
}

} // namespace nova
