// ============================================================
//  nova::MessagePack — implementation
// ============================================================

#include <nova/Serial/MessagePack.hpp>
#include <nova/Format/FormatError.hpp>

#include <cstdint>
#include <cstring>

namespace nova {

namespace {

void writeUInt16BE(std::string& out, std::uint16_t v)
{
    out += static_cast<char>((v >> 8) & 0xFFu);
    out += static_cast<char>(v & 0xFFu);
}

void writeUInt32BE(std::string& out, std::uint32_t v)
{
    out += static_cast<char>((v >> 24) & 0xFFu);
    out += static_cast<char>((v >> 16) & 0xFFu);
    out += static_cast<char>((v >> 8) & 0xFFu);
    out += static_cast<char>(v & 0xFFu);
}

void writeUInt64BE(std::string& out, std::uint64_t v)
{
    for (int i = 7; i >= 0; --i) out += static_cast<char>((v >> (i * 8)) & 0xFFu);
}

std::uint64_t readBig(std::string_view data, std::size_t& pos, int bytes)
{
    if (bytes < 0 || static_cast<std::size_t>(bytes) > data.size() - pos) {
        throw FormatError("MessagePack: data adhura");
    }
    std::uint64_t v = 0;
    for (int i = 0; i < bytes; ++i) v = (v << 8) | static_cast<std::uint8_t>(data[pos++]);
    return v;
}

void encodeValue(std::string& out, const Json& value);

void encodeInteger(std::string& out, std::int64_t value)
{
    if (value >= 0 && value <= 0x7F) {
        out += static_cast<char>(value);
        return;
    }
    if (value < 0 && value >= -32) {
        out += static_cast<char>(value);   // negative fixint 0xE0-0xFF
        return;
    }
    if (value >= 0 && value <= 0xFF) {
        out += static_cast<char>(0xCC);
        out += static_cast<char>(value);
        return;
    }
    if (value >= 0 && value <= 0xFFFF) {
        out += static_cast<char>(0xCD);
        writeUInt16BE(out, static_cast<std::uint16_t>(value));
        return;
    }
    if (value >= 0 && value <= 0xFFFFFFFFLL) {
        out += static_cast<char>(0xCE);
        writeUInt32BE(out, static_cast<std::uint32_t>(value));
        return;
    }
    if (value >= 0) {
        out += static_cast<char>(0xCF);
        writeUInt64BE(out, static_cast<std::uint64_t>(value));
        return;
    }
    if (value >= -0x80) {
        out += static_cast<char>(0xD0);
        out += static_cast<char>(static_cast<std::uint8_t>(value));
        return;
    }
    if (value >= -0x8000) {
        out += static_cast<char>(0xD1);
        writeUInt16BE(out, static_cast<std::uint16_t>(static_cast<std::int16_t>(value)));
        return;
    }
    if (value >= -0x80000000LL) {
        out += static_cast<char>(0xD2);
        writeUInt32BE(out, static_cast<std::uint32_t>(static_cast<std::int32_t>(value)));
        return;
    }
    out += static_cast<char>(0xD3);
    writeUInt64BE(out, static_cast<std::uint64_t>(value));
}

void encodeValue(std::string& out, const Json& value)
{
    if (value.isNull()) {
        out += static_cast<char>(0xC0);
        return;
    }
    if (value.isBoolean()) {
        out += static_cast<char>(value.toBool() ? 0xC3 : 0xC2);
        return;
    }
    if (value.isNumberInteger()) {
        encodeInteger(out, value.toLong());
        return;
    }
    if (value.isNumber()) {
        out += static_cast<char>(0xCB);
        const double d = value.toDouble();
        std::uint64_t bits = 0;
        std::memcpy(&bits, &d, 8);
        writeUInt64BE(out, bits);
        return;
    }
    if (value.isString()) {
        const std::string text = value.asString();
        const std::size_t n = text.size();
        if (n <= 31) {
            out += static_cast<char>(0xA0 | n);
        } else if (n <= 0xFF) {
            out += static_cast<char>(0xD9);
            out += static_cast<char>(n);
        } else if (n <= 0xFFFF) {
            out += static_cast<char>(0xDA);
            writeUInt16BE(out, static_cast<std::uint16_t>(n));
        } else {
            out += static_cast<char>(0xDB);
            writeUInt32BE(out, static_cast<std::uint32_t>(n));
        }
        out += text;
        return;
    }
    if (value.isBinary()) {
        const auto bytes = value.getBinary();
        const std::size_t n = bytes.size();
        if (n <= 0xFF) {
            out += static_cast<char>(0xC4);
            out += static_cast<char>(n);
        } else if (n <= 0xFFFF) {
            out += static_cast<char>(0xC5);
            writeUInt16BE(out, static_cast<std::uint16_t>(n));
        } else {
            out += static_cast<char>(0xC6);
            writeUInt32BE(out, static_cast<std::uint32_t>(n));
        }
        out.append(reinterpret_cast<const char*>(bytes.data()), n);
        return;
    }
    if (value.isArray()) {
        const std::size_t n = value.size();
        if (n <= 15) {
            out += static_cast<char>(0x90 | n);
        } else if (n <= 0xFFFF) {
            out += static_cast<char>(0xDC);
            writeUInt16BE(out, static_cast<std::uint16_t>(n));
        } else {
            out += static_cast<char>(0xDD);
            writeUInt32BE(out, static_cast<std::uint32_t>(n));
        }
        for (std::size_t i = 0; i < n; ++i) encodeValue(out, value[i]);
        return;
    }
    // object
    const auto keys = value.keys();
    const std::size_t n = keys.size();
    if (n <= 15) {
        out += static_cast<char>(0x80 | n);
    } else if (n <= 0xFFFF) {
        out += static_cast<char>(0xDE);
        writeUInt16BE(out, static_cast<std::uint16_t>(n));
    } else {
        out += static_cast<char>(0xDF);
        writeUInt32BE(out, static_cast<std::uint32_t>(n));
    }
    for (const auto& key : keys) {
        encodeValue(out, Json(key));
        encodeValue(out, value[key]);
    }
}

// nesting ki depth limit (Xml.cpp kMaxDepth jaisa hi hardening)
constexpr int kMaxDepth = 256;

Json decodeValue(std::string_view data, std::size_t& pos, int depth)
{
    if (depth > kMaxDepth) throw FormatError("MessagePack: nesting bahut gehri hai");
    if (pos >= data.size()) throw FormatError("MessagePack: data adhura");
    const auto byte = static_cast<std::uint8_t>(data[pos++]);

    if (byte <= 0x7F) return Json(static_cast<long long>(byte));           // positive fixint
    if (byte >= 0xE0) return Json(static_cast<long long>(static_cast<std::int8_t>(byte)));   // negative fixint
    if ((byte & 0xE0) == 0xA0) {                                          // fixstr
        const std::size_t n = byte & 0x1Fu;
        if (n > data.size() - pos) throw FormatError("MessagePack: string adhura");
        const std::string text(data.substr(pos, n));
        pos += n;
        return Json(text);
    }
    if ((byte & 0xF0) == 0x90) {                                          // fixarray
        const std::size_t n = byte & 0x0Fu;
        Json array = Json::array();
        for (std::size_t i = 0; i < n; ++i) array.pushBack(decodeValue(data, pos, depth + 1));
        return array;
    }
    if ((byte & 0xF0) == 0x80) {                                          // fixmap
        const std::size_t n = byte & 0x0Fu;
        Json object = Json::object();
        for (std::size_t i = 0; i < n; ++i) {
            const Json key = decodeValue(data, pos, depth + 1);
            if (!key.isString()) throw FormatError("MessagePack: map key string honi chahiye");
            object[key.asString()] = decodeValue(data, pos, depth + 1);
        }
        return object;
    }

    switch (byte) {
    case 0xC0: return Json();
    case 0xC2: return Json(false);
    case 0xC3: return Json(true);
    case 0xCC: return Json(static_cast<long long>(readBig(data, pos, 1)));
    case 0xCD: return Json(static_cast<long long>(readBig(data, pos, 2)));
    case 0xCE: return Json(static_cast<long long>(readBig(data, pos, 4)));
    case 0xCF: {
        const std::uint64_t v = readBig(data, pos, 8);
        // INT64_MAX se bada uint64 unsigned hi rakho (warna -ve ban jata tha)
        if (v > 0x7FFFFFFFFFFFFFFFULL) return Json(v);
        return Json(static_cast<long long>(v));
    }
    case 0xD0: return Json(static_cast<long long>(static_cast<std::int8_t>(readBig(data, pos, 1))));
    case 0xD1: return Json(static_cast<long long>(static_cast<std::int16_t>(readBig(data, pos, 2))));
    case 0xD2: return Json(static_cast<long long>(static_cast<std::int32_t>(readBig(data, pos, 4))));
    case 0xD3: return Json(static_cast<long long>(static_cast<std::int64_t>(readBig(data, pos, 8))));
    case 0xCA: {
        const std::uint32_t bits = static_cast<std::uint32_t>(readBig(data, pos, 4));
        float f = 0;
        std::memcpy(&f, &bits, 4);
        return Json(static_cast<double>(f));
    }
    case 0xCB: {
        const std::uint64_t bits = readBig(data, pos, 8);
        double d = 0;
        std::memcpy(&d, &bits, 8);
        return Json(d);
    }
    case 0xD9: {
        const std::size_t n = static_cast<std::size_t>(readBig(data, pos, 1));
        if (n > data.size() - pos) throw FormatError("MessagePack: string adhura");
        const std::string text(data.substr(pos, n));
        pos += n;
        return Json(text);
    }
    case 0xDA: {
        const std::size_t n = static_cast<std::size_t>(readBig(data, pos, 2));
        if (n > data.size() - pos) throw FormatError("MessagePack: string adhura");
        const std::string text(data.substr(pos, n));
        pos += n;
        return Json(text);
    }
    case 0xDB: {
        const std::size_t n = static_cast<std::size_t>(readBig(data, pos, 4));
        if (n > data.size() - pos) throw FormatError("MessagePack: string adhura");
        const std::string text(data.substr(pos, n));
        pos += n;
        return Json(text);
    }
    case 0xC4:
    case 0xC5:
    case 0xC6: {
        const int sizeBytes = (byte == 0xC4) ? 1 : (byte == 0xC5 ? 2 : 4);
        const std::size_t n = static_cast<std::size_t>(readBig(data, pos, sizeBytes));
        if (n > data.size() - pos) throw FormatError("MessagePack: binary adhura");
        std::vector<std::uint8_t> bytes(data.begin() + static_cast<std::ptrdiff_t>(pos),
                                        data.begin() + static_cast<std::ptrdiff_t>(pos + n));
        pos += n;
        return Json::binary(bytes);
    }
    case 0xDC:
    case 0xDD: {
        const int sizeBytes = (byte == 0xDC) ? 2 : 4;
        const std::size_t n = static_cast<std::size_t>(readBig(data, pos, sizeBytes));
        Json array = Json::array();
        for (std::size_t i = 0; i < n; ++i) array.pushBack(decodeValue(data, pos, depth + 1));
        return array;
    }
    case 0xDE:
    case 0xDF: {
        const int sizeBytes = (byte == 0xDE) ? 2 : 4;
        const std::size_t n = static_cast<std::size_t>(readBig(data, pos, sizeBytes));
        Json object = Json::object();
        for (std::size_t i = 0; i < n; ++i) {
            const Json key = decodeValue(data, pos, depth + 1);
            if (!key.isString()) throw FormatError("MessagePack: map key string honi chahiye");
            object[key.asString()] = decodeValue(data, pos, depth + 1);
        }
        return object;
    }
    default:
        throw FormatError("MessagePack: ye type support nahi hai");
    }
}

} // namespace

std::string MessagePack::encode(const Json& value)
{
    std::string out;
    encodeValue(out, value);
    return out;
}

Json MessagePack::decode(std::string_view bytes)
{
    std::size_t pos = 0;
    Json value = decodeValue(bytes, pos, 0);
    if (pos != bytes.size()) throw FormatError("MessagePack: aakhir me faltu bytes");
    return value;
}

} // namespace nova
