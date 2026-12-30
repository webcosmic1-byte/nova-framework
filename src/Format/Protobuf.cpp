// ============================================================
//  nova::Protobuf — implementation (protobuf wire format)
// ============================================================

#include <nova/Format/Protobuf.hpp>
#include <nova/Format/FormatError.hpp>

#include <cstring>

namespace nova {

namespace {

void writeVarint(std::string& out, std::uint64_t value)
{
    while (value >= 0x80) {
        out += static_cast<char>((value & 0x7Fu) | 0x80u);
        value >>= 7;
    }
    out += static_cast<char>(value);
}

std::uint64_t readVarint(const std::string& data, std::size_t& pos)
{
    std::uint64_t result = 0;
    int shift = 0;
    while (true) {
        if (pos >= data.size()) throw FormatError("Protobuf: varint adhura");
        const std::uint8_t byte = static_cast<std::uint8_t>(data[pos++]);
        result |= static_cast<std::uint64_t>(byte & 0x7Fu) << shift;
        if ((byte & 0x80u) == 0) return result;
        shift += 7;
        if (shift > 63) throw FormatError("Protobuf: varint bahut lamba");
    }
}

std::uint64_t zigzagEncode(std::int64_t value)
{
    return (static_cast<std::uint64_t>(value) << 1) ^ static_cast<std::uint64_t>(value >> 63);
}

std::int64_t zigzagDecode(std::uint64_t value)
{
    return static_cast<std::int64_t>((value >> 1) ^ (~(value & 1u) + 1u));
}

int wireTypeFor(Protobuf::Type type)
{
    switch (type) {
    case Protobuf::Type::Double: return 1;
    case Protobuf::Type::Float: return 5;
    case Protobuf::Type::String:
    case Protobuf::Type::Bytes: return 2;
    default: return 0;
    }
}

// integer field ka value: pehle integer accessor (double se 2^53 ke baad precision udd jati thi)
std::uint64_t toUInt64Value(const Json& value, bool isSigned = false)
{
    if (value.isString()) {
        const std::string text = value.asString();
        try {
            std::size_t used = 0;
            const unsigned long long v = std::stoull(text, &used);
            if (used != text.size()) throw FormatError("Protobuf: galat number: " + text);
            return static_cast<std::uint64_t>(v);
        } catch (const FormatError&) {
            throw;
        } catch (...) {
            throw FormatError("Protobuf: galat number: " + text);
        }
    }
    if (value.isNumberInteger()) {
        if (value.isNumberUnsigned()) return static_cast<std::uint64_t>(value.toULongLong());
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(value.toLong()));
    }
    if (value.isNumber()) {
        const double d = value.toDouble();
        if (isSigned) {
            // signed field: negative double pehle signed me convert karo
            // (negative ko seedha uint64 me cast karna UB tha)
            if (!(d >= -9223372036854775808.0) || d > 9223372036854775807.0) {
                throw FormatError("Protobuf: number integer range se bahar");
            }
            return static_cast<std::uint64_t>(static_cast<std::int64_t>(d));
        }
        if (!(d >= 0.0) || d > 18446744073709551615.0) {
            throw FormatError("Protobuf: number integer range se bahar");
        }
        return static_cast<std::uint64_t>(d);
    }
    if (value.isBoolean()) return value.toBool() ? 1 : 0;
    throw FormatError("Protobuf: integer field ko number chahiye");
}

void encodeSingle(std::string& out, int fieldNumber, Protobuf::Type type, const Json& value)
{
    const std::uint32_t tag = (static_cast<std::uint32_t>(fieldNumber) << 3) | static_cast<std::uint32_t>(wireTypeFor(type));
    writeVarint(out, tag);

    switch (type) {
    case Protobuf::Type::Int32:
    case Protobuf::Type::Int64:
    case Protobuf::Type::UInt32:
    case Protobuf::Type::UInt64: {
        const std::uint64_t v = toUInt64Value(value);
        writeVarint(out, v);
        break;
    }
    case Protobuf::Type::SInt32:
    case Protobuf::Type::SInt64: {
        const std::int64_t v = static_cast<std::int64_t>(toUInt64Value(value, true));
        writeVarint(out, zigzagEncode(v));
        break;
    }
    case Protobuf::Type::Bool:
        writeVarint(out, value.toBool() ? 1 : 0);
        break;
    case Protobuf::Type::Double: {
        const double d = value.toDouble();
        std::uint64_t bits = 0;
        std::memcpy(&bits, &d, 8);
        for (int i = 0; i < 8; ++i) out += static_cast<char>((bits >> (i * 8)) & 0xFFu);
        break;
    }
    case Protobuf::Type::Float: {
        const float f = static_cast<float>(value.toDouble());
        std::uint32_t bits = 0;
        std::memcpy(&bits, &f, 4);
        for (int i = 0; i < 4; ++i) out += static_cast<char>((bits >> (i * 8)) & 0xFFu);
        break;
    }
    case Protobuf::Type::String:
    case Protobuf::Type::Bytes: {
        const std::string text = value.isString() ? value.asString() : value.dump();
        writeVarint(out, text.size());
        out += text;
        break;
    }
    }
}

} // namespace

std::string Protobuf::encode(const Schema& schema, const Json& message)
{
    if (!message.isObject()) throw FormatError("Protobuf::encode: message object hona chahiye");

    std::string out;
    for (const auto& field : schema.fields) {
        if (field.number <= 0) throw FormatError("Protobuf::encode: field number > 0 hona chahiye");

        const Json value = message[field.name];
        if (value.isNull()) continue;

        if (field.repeated) {
            if (!value.isArray()) throw FormatError("Protobuf::encode: repeated field array hona chahiye: " + field.name);
            for (std::size_t i = 0; i < value.size(); ++i) encodeSingle(out, field.number, field.type, value[i]);
        } else {
            encodeSingle(out, field.number, field.type, value);
        }
    }
    return out;
}

Json Protobuf::decode(const Schema& schema, std::string_view bytes)
{
    const std::string data(bytes);
    Json message = Json::object();

    std::size_t pos = 0;
    while (pos < data.size()) {
        const std::uint64_t tag = readVarint(data, pos);
        const std::uint32_t fieldNumber = static_cast<std::uint32_t>(tag >> 3);
        const std::uint32_t wireType = static_cast<std::uint32_t>(tag & 7u);

        // schema me field dhoondo
        const Field* field = nullptr;
        for (const auto& f : schema.fields) {
            if (f.number == static_cast<int>(fieldNumber)) {
                field = &f;
                break;
            }
        }

        if (field == nullptr) {
            // unknown field — wire type ke hisaab se skip
            if (wireType == 0) {
                readVarint(data, pos);
            } else if (wireType == 1) {
                pos += 8;
            } else if (wireType == 5) {
                pos += 4;
            } else if (wireType == 2) {
                const std::uint64_t len = readVarint(data, pos);
                if (len > data.size() - pos) throw FormatError("Protobuf: data adhura");
                pos += static_cast<std::size_t>(len);
            } else {
                throw FormatError("Protobuf: galat wire type");
            }
            if (pos > data.size()) throw FormatError("Protobuf: data adhura");
            continue;
        }

        // declared type ka wire type match karna chahiye, warna garbage silently parse hota tha
        const std::uint32_t expectedWire = static_cast<std::uint32_t>(wireTypeFor(field->type));
        if (wireType != expectedWire) {
            throw FormatError("Protobuf: field " + std::to_string(field->number) + " ka wire type galat hai");
        }

        Json value;
        switch (field->type) {
        case Type::Int32:
        case Type::Int64: {
            const std::uint64_t raw = readVarint(data, pos);
            value = Json(static_cast<long long>(static_cast<std::int64_t>(raw)));
            break;
        }
        case Type::UInt32:
        case Type::UInt64: {
            const std::uint64_t raw = readVarint(data, pos);
            // UInt64 INT64_MAX se bada ho sakta hai -> unsigned hi rakho
            if (raw > 0x7FFFFFFFFFFFFFFFULL) value = Json(raw);
            else value = Json(static_cast<long long>(raw));
            break;
        }
        case Type::SInt32:
        case Type::SInt64: {
            const std::uint64_t raw = readVarint(data, pos);
            value = Json(static_cast<long long>(zigzagDecode(raw)));
            break;
        }
        case Type::Bool: {
            const std::uint64_t raw = readVarint(data, pos);
            value = Json(raw != 0);
            break;
        }
        case Type::Double: {
            if (pos + 8 > data.size()) throw FormatError("Protobuf: double data adhura");
            std::uint64_t bits = 0;
            for (int i = 0; i < 8; ++i) bits |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(data[pos + i])) << (i * 8);
            pos += 8;
            double d = 0;
            std::memcpy(&d, &bits, 8);
            value = Json(d);
            break;
        }
        case Type::Float: {
            if (pos + 4 > data.size()) throw FormatError("Protobuf: float data adhura");
            std::uint32_t bits = 0;
            for (int i = 0; i < 4; ++i) bits |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + i])) << (i * 8);
            pos += 4;
            float f = 0;
            std::memcpy(&f, &bits, 4);
            value = Json(static_cast<double>(f));
            break;
        }
        case Type::String:
        case Type::Bytes: {
            const std::uint64_t len = readVarint(data, pos);
            if (len > data.size() - pos) throw FormatError("Protobuf: string/bytes data adhura");
            value = Json(std::string(data.substr(pos, static_cast<std::size_t>(len))));
            pos += static_cast<std::size_t>(len);
            break;
        }
        }

        if (field->repeated) {
            if (!message.contains(field->name) || !message[field->name].isArray()) message[field->name] = Json::array();
            message[field->name].pushBack(value);
        } else {
            message[field->name] = value;
        }
    }

    return message;
}

} // namespace nova
