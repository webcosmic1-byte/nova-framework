#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Protobuf — protobuf wire format encode / decode (simple schema)
//
//  Usage:
//      nova::Protobuf::Schema schema = {
//          {"id",    1, nova::Protobuf::Type::Int64},
//          {"name",  2, nova::Protobuf::Type::String},
//          {"active", 3, nova::Protobuf::Type::Bool},
//          {"tags",  4, nova::Protobuf::Type::String, true},   // repeated
//      };
//
//      nova::Json message = nova::Json::object();
//      message["id"] = 42;
//      message["name"] = "Nova";
//      message["active"] = true;
//      message["tags"].pushBack("web");
//      message["tags"].pushBack("cpp");
//
//      std::string bytes = nova::Protobuf::encode(schema, message);
//      nova::Json back = nova::Protobuf::decode(schema, bytes);
//
//  Types: Int32, Int64, UInt32, UInt64, SInt32, SInt64 (zigzag), Bool,
//  Double, Float, String, Bytes.
//  Galat bytes -> nova::FormatError.
// ============================================================
class Protobuf {
public:
    enum class Type {
        Int32,
        Int64,
        UInt32,
        UInt64,
        SInt32,
        SInt64,
        Bool,
        Double,
        Float,
        String,
        Bytes
    };

    struct Field {
        std::string name;
        int number = 0;
        Type type = Type::String;
        bool repeated = false;
    };

    struct Schema {
        std::vector<Field> fields;
    };

    static std::string encode(const Schema& schema, const Json& message);
    static Json decode(const Schema& schema, std::string_view bytes);
};

} // namespace nova
