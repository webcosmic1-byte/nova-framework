#pragma once

// ============================================================
//  <nova/Serialize.hpp> — NOVA_REFLECT wale struct ko
//  Json / MessagePack / CBOR / binary me daalna-nikalna (ek line me)
//
//  Ye layer khud kuch naya encode nahi karti — sab kuch
//  nova::Reflect + repo ke existing nova::Json / nova::Serial
//  (MessagePack, Cbor, Binary) par baitha hai.
//
//  Usage:
//      namespace app {
//          struct User { int id; std::string name; };
//          NOVA_SERIALIZABLE(User, (int, id), (std::string, name))
//      }
//
//      app::User u{7, "Nova"};
//      std::string json   = nova::Serialize::toJsonString(u, 2);
//      std::string mp     = nova::Serialize::toMessagePack(u);
//      std::string cbor   = nova::Serialize::toCbor(u);
//      std::string binary = nova::Serialize::toBinary(u);
//      app::User back     = nova::Serialize::fromBinary<app::User>(binary);
//
//  Versioned envelope:  {"v": 1, "data": {...}}
//      nova::Json env = nova::Serialize::toEnvelope(u, 1);
//      app::User back = nova::Serialize::fromEnvelope<app::User>(env);
//
//  Limits: wahi jo Reflect ke hain (public fields, no pointers).
// ============================================================

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nova/Json/Json.hpp>
#include <nova/Reflect.hpp>
#include <nova/Serial/Binary.hpp>
#include <nova/Serial/Cbor.hpp>
#include <nova/Serial/MessagePack.hpp>

namespace nova {
namespace Serialize {

// ------------------------------------------------------------
//  Binary format ka header: 'N' 'V' 'S' + format version
//  (taaki galat / purani file turant pakdi jaye)
// ------------------------------------------------------------
inline constexpr unsigned char kBinaryMagic0 = 'N';
inline constexpr unsigned char kBinaryMagic1 = 'V';
inline constexpr unsigned char kBinaryMagic2 = 'S';
inline constexpr unsigned char kBinaryFormatVersion = 1;

// ============================================================
//  Json
// ============================================================
template <typename T>
Json toJson(const T& obj)
{
    return Reflect::toJson(obj);
}

template <typename T>
Json toJson(const T& obj, const std::vector<std::string>& only)
{
    return Reflect::toJson(obj, only);
}

template <typename T>
T fromJson(const Json& json)
{
    return Reflect::fromJson<T>(json);
}

template <typename T>
void fromJson(const Json& json, T& out)
{
    Reflect::fromJson(json, out);
}

template <typename T>
std::string toJsonString(const T& obj, int indent = -1)
{
    return Reflect::toJson(obj).dump(indent);
}

template <typename T>
T fromJsonString(const std::string& text)
{
    return Reflect::fromJson<T>(Json::parse(text));
}

// ============================================================
//  MessagePack / CBOR — struct ka Json pe encode
// ============================================================
template <typename T>
std::string toMessagePack(const T& obj)
{
    return ::nova::MessagePack::encode(Reflect::toJson(obj));
}

template <typename T>
T fromMessagePack(const std::string& bytes)
{
    return Reflect::fromJson<T>(::nova::MessagePack::decode(bytes));
}

template <typename T>
std::string toCbor(const T& obj)
{
    return ::nova::Cbor::encode(Reflect::toJson(obj));
}

template <typename T>
T fromCbor(const std::string& bytes)
{
    return Reflect::fromJson<T>(::nova::Cbor::decode(bytes));
}

// ============================================================
//  Binary — nova::BinaryWriter par, fields declaration order me
//  aur har field length-prefixed (writeString = uint32 length + bytes).
//
//  Layout:
//      'N' 'V' 'S' <format version: uint8>
//      [ field 0: uint32 length + bytes ]
//      [ field 1: uint32 length + bytes ] ...
//
//  Har field ke bytes = nova::MessagePack(field ka Json)
//  (FieldInfo::toBinary). Isliye nested struct / vector / optional
//  sab khud chal jate hain.
// ============================================================
template <typename T>
std::string toBinary(const T& obj)
{
    BinaryWriter writer;
    writer.writeUInt8(kBinaryMagic0);
    writer.writeUInt8(kBinaryMagic1);
    writer.writeUInt8(kBinaryMagic2);
    writer.writeUInt8(kBinaryFormatVersion);
    for (const Reflect::FieldInfo& field : Reflect::fields<T>()) {
        std::string fieldBytes;
        field.toBinary(&obj, fieldBytes);
        writer.writeString(fieldBytes);
    }
    return writer.data();
}

template <typename T>
void fromBinary(const std::string& bytes, T& out)
{
    try {
        BinaryReader reader(bytes);
        const unsigned char m0 = reader.readUInt8();
        const unsigned char m1 = reader.readUInt8();
        const unsigned char m2 = reader.readUInt8();
        if (m0 != kBinaryMagic0 || m1 != kBinaryMagic1 || m2 != kBinaryMagic2) {
            throw Reflect::ReflectError("nova::Serialize: binary header galat hai (NVS magic nahi mila)");
        }
        const unsigned char version = reader.readUInt8();
        if (version != kBinaryFormatVersion) {
            throw Reflect::ReflectError("nova::Serialize: binary format version " +
                                        std::to_string(static_cast<int>(version)) +
                                        " support nahi hai (chahiye " +
                                        std::to_string(static_cast<int>(kBinaryFormatVersion)) + ")");
        }
        for (const Reflect::FieldInfo& field : Reflect::fields<T>()) {
            const std::string fieldBytes = reader.readString();
            if (!field.fromBinary(&out, fieldBytes)) {
                throw Reflect::ReflectError("nova::Serialize: field '" + field.name + "' (" +
                                            field.typeName + ") binary se decode nahi hua");
            }
        }
    } catch (const Reflect::ReflectError&) {
        throw;
    } catch (const std::exception& e) {
        throw Reflect::ReflectError(std::string("nova::Serialize: binary data adhura/galat hai: ") + e.what());
    }
}

template <typename T>
T fromBinary(const std::string& bytes)
{
    T out{};
    fromBinary(bytes, out);
    return out;
}

// ============================================================
//  Versioned envelope
//      {"v": 1, "data": { ...struct... }}
// ============================================================
template <typename T>
Json toEnvelope(const T& obj, int version = 1)
{
    Json out = Json::object();
    out["v"] = Json(version);
    out["data"] = Reflect::toJson(obj);
    return out;
}

// fromEnvelope plain object bhi le leta hai (purana data bina envelope).
// versionOut optional: envelope ki version wapas mil jaati hai (plain
// object par 0).
template <typename T>
T fromEnvelope(const Json& json, int* versionOut = nullptr)
{
    Json data = json;
    int version = 0;
    if (json.isObject() && json.contains("v") && json.contains("data") &&
        json["v"].isNumber() && json["data"].isObject()) {
        try {
            version = json["v"].toInt();
        } catch (const std::exception& e) {
            throw Reflect::ReflectError(std::string("nova::Serialize: envelope ka 'v' padha nahi gaya: ") +
                                        e.what());
        }
        data = json["data"];
    }
    if (versionOut != nullptr) *versionOut = version;
    return Reflect::fromJson<T>(data);
}

// ============================================================
//  Compare / diff
// ============================================================
template <typename T>
bool equals(const T& a, const T& b)
{
    return Reflect::toJson(a) == Reflect::toJson(b);
}

// jo fields alag hain unke naam (declaration order me)
template <typename T>
std::vector<std::string> diffFields(const T& a, const T& b)
{
    const Json ja = Reflect::toJson(a);
    const Json jb = Reflect::toJson(b);
    std::vector<std::string> out;
    for (const Reflect::FieldInfo& field : Reflect::fields<T>()) {
        if (ja[field.name] != jb[field.name]) out.push_back(field.name);
    }
    return out;
}

} // namespace Serialize
} // namespace nova

// NOVA_SERIALIZABLE = NOVA_REFLECT ka doosra naam (dono ek hi cheez)
#define NOVA_SERIALIZABLE(QType, ...) NOVA_REFLECT(QType, __VA_ARGS__)
