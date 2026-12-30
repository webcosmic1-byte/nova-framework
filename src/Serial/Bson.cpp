// ============================================================
//  nova::Bson — implementation (bsonspec.org)
// ============================================================

#include <nova/Serial/Bson.hpp>
#include <nova/Format/FormatError.hpp>

#include <cstdint>
#include <cstring>

namespace nova {

namespace {

void putInt32(std::string& out, std::int32_t v)
{
    for (int i = 0; i < 4; ++i) out += static_cast<char>((static_cast<std::uint32_t>(v) >> (i * 8)) & 0xFFu);
}

void putInt64(std::string& out, std::int64_t v)
{
    for (int i = 0; i < 8; ++i) out += static_cast<char>((static_cast<std::uint64_t>(v) >> (i * 8)) & 0xFFu);
}

std::int32_t getInt32(std::string_view data, std::size_t pos)
{
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + static_cast<std::size_t>(i)])) << (i * 8);
    return static_cast<std::int32_t>(v);
}

std::int64_t getInt64(std::string_view data, std::size_t pos)
{
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(data[pos + static_cast<std::size_t>(i)])) << (i * 8);
    return static_cast<std::int64_t>(v);
}

void encodeDocument(std::string& out, const Json& value);

void encodeElement(std::string& out, const std::string& key, const Json& value)
{
    if (value.isNumberInteger()) {
        const long long v = value.toLong();
        if (v >= -2147483648LL && v <= 2147483647LL) {
            out += static_cast<char>(0x10);
            out += key;
            out += '\0';
            putInt32(out, static_cast<std::int32_t>(v));
        } else {
            out += static_cast<char>(0x12);
            out += key;
            out += '\0';
            putInt64(out, v);
        }
        return;
    }
    if (value.isNumber()) {
        out += static_cast<char>(0x01);
        out += key;
        out += '\0';
        const double d = value.toDouble();
        std::uint64_t bits = 0;
        std::memcpy(&bits, &d, 8);
        putInt64(out, static_cast<std::int64_t>(bits));
        return;
    }
    if (value.isString()) {
        const std::string text = value.asString();
        out += static_cast<char>(0x02);
        out += key;
        out += '\0';
        putInt32(out, static_cast<std::int32_t>(text.size() + 1));
        out += text;
        out += '\0';
        return;
    }
    if (value.isBoolean()) {
        out += static_cast<char>(0x08);
        out += key;
        out += '\0';
        out += static_cast<char>(value.toBool() ? 1 : 0);
        return;
    }
    if (value.isNull()) {
        out += static_cast<char>(0x0A);
        out += key;
        out += '\0';
        return;
    }
    if (value.isObject()) {
        out += static_cast<char>(0x03);
        out += key;
        out += '\0';
        encodeDocument(out, value);
        return;
    }
    if (value.isArray()) {
        out += static_cast<char>(0x04);
        out += key;
        out += '\0';
        Json asDoc = Json::object();
        for (std::size_t i = 0; i < value.size(); ++i) asDoc[std::to_string(i)] = value[i];
        encodeDocument(out, asDoc);
        return;
    }
    if (value.isBinary()) {
        const auto bytes = value.getBinary();
        out += static_cast<char>(0x05);
        out += key;
        out += '\0';
        putInt32(out, static_cast<std::int32_t>(bytes.size()));
        out += static_cast<char>(0x00);   // subtype generic
        out.append(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return;
    }
    // fallback: string bana do
    out += static_cast<char>(0x02);
    out += key;
    out += '\0';
    const std::string text = value.dump();
    putInt32(out, static_cast<std::int32_t>(text.size() + 1));
    out += text;
    out += '\0';
}

void encodeDocument(std::string& out, const Json& value)
{
    std::string body;
    for (const auto& key : value.keys()) encodeElement(body, key, value[key]);
    putInt32(out, static_cast<std::int32_t>(body.size() + 5));
    out += body;
    out += '\0';
}

// nesting ki depth limit (Xml.cpp kMaxDepth jaisa hi hardening)
constexpr int kMaxDepth = 256;

Json decodeDocument(std::string_view data, std::size_t& pos, int depth)
{
    if (depth > kMaxDepth) throw FormatError("Bson: nesting bahut gehri hai");
    if (pos + 4 > data.size()) throw FormatError("Bson: document adhura");
    const std::int32_t size = getInt32(data, pos);
    if (size < 5) throw FormatError("Bson: galat document size");
    const std::size_t end = pos + static_cast<std::size_t>(size);
    if (end > data.size()) throw FormatError("Bson: document data se aage ja raha hai");
    pos += 4;

    Json object = Json::object();
    while (pos < end - 1) {
        const auto type = static_cast<std::uint8_t>(data[pos++]);
        const std::size_t keyEnd = data.find('\0', pos);
        if (keyEnd == std::string_view::npos || keyEnd >= end) throw FormatError("Bson: key adhuri");
        const std::string key(data.substr(pos, keyEnd - pos));
        pos = keyEnd + 1;

        switch (type) {
        case 0x01: {
            if (pos + 8 > end) throw FormatError("Bson: double adhura");
            const std::uint64_t bits = static_cast<std::uint64_t>(getInt64(data, pos));
            pos += 8;
            double d = 0;
            std::memcpy(&d, &bits, 8);
            object[key] = Json(d);
            break;
        }
        case 0x02: {
            if (pos + 4 > end) throw FormatError("Bson: string adhuri");
            const std::int32_t len = getInt32(data, pos);
            pos += 4;
            if (len <= 0 || pos + static_cast<std::size_t>(len) > end) throw FormatError("Bson: galat string length");
            object[key] = Json(std::string(data.substr(pos, static_cast<std::size_t>(len) - 1)));
            pos += static_cast<std::size_t>(len);
            break;
        }
        case 0x03:
            object[key] = decodeDocument(data, pos, depth + 1);
            break;
        case 0x04: {
            const Json doc = decodeDocument(data, pos, depth + 1);
            Json array = Json::array();
            // BSON array = document jiske keys "0","1",...,"10","11" hain.
            // Json object std::map (lexicographic) hai -> keys() se 10,11,2.. order aata tha.
            // Isliye 0..n-1 numeric order me padho.
            for (std::size_t i = 0;; ++i) {
                const std::string k = std::to_string(i);
                if (!doc.contains(k)) break;
                array.pushBack(doc[k]);
            }
            object[key] = array;
            break;
        }
        case 0x05: {
            if (pos + 5 > end) throw FormatError("Bson: binary adhura");
            const std::int32_t len = getInt32(data, pos);
            pos += 5;   // length + subtype
            if (len < 0 || pos + static_cast<std::size_t>(len) > end) throw FormatError("Bson: galat binary length");
            std::vector<std::uint8_t> bytes(data.begin() + static_cast<std::ptrdiff_t>(pos),
                                            data.begin() + static_cast<std::ptrdiff_t>(pos + static_cast<std::size_t>(len)));
            pos += static_cast<std::size_t>(len);
            object[key] = Json::binary(bytes);
            break;
        }
        case 0x08: {
            if (pos + 1 > end) throw FormatError("Bson: bool adhura");
            object[key] = Json(data[pos++] != 0);
            break;
        }
        case 0x0A:
            object[key] = Json();
            break;
        case 0x10: {
            if (pos + 4 > end) throw FormatError("Bson: int32 adhura");
            object[key] = Json(static_cast<long long>(getInt32(data, pos)));
            pos += 4;
            break;
        }
        case 0x12: {
            if (pos + 8 > end) throw FormatError("Bson: int64 adhura");
            object[key] = Json(static_cast<long long>(getInt64(data, pos)));
            pos += 8;
            break;
        }
        default:
            throw FormatError("Bson: ye type support nahi hai");
        }
    }

    pos = end;
    return object;
}

} // namespace

std::string Bson::encode(const Json& document)
{
    if (!document.isObject()) throw FormatError("Bson::encode: object chahiye");
    std::string out;
    encodeDocument(out, document);
    return out;
}

Json Bson::decode(std::string_view bytes)
{
    std::size_t pos = 0;
    return decodeDocument(bytes, pos, 0);
}

} // namespace nova
