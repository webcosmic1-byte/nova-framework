#pragma once

#include <string>
#include <string_view>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Bson — BSON encode / decode (nova::Json se)
//
//  Usage:
//      nova::Json value = nova::Json::parse(R"({"name":"Nova","count":3})");
//      std::string bytes = nova::Bson::encode(value);
//      nova::Json back = nova::Bson::decode(bytes);
//
//  Support: double, string, document, array, bool, null, int32, int64.
//  Galat bytes -> nova::FormatError.
// ============================================================
class Bson {
public:
    static std::string encode(const Json& document);
    static Json decode(std::string_view bytes);
};

} // namespace nova
