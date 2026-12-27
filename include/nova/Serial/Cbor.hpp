#pragma once

#include <string>
#include <string_view>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Cbor — CBOR encode / decode (RFC 8949, nova::Json se)
//
//  Usage:
//      nova::Json value = nova::Json::parse(R"({"name":"Nova","count":3})");
//      std::string bytes = nova::Cbor::encode(value);
//      nova::Json back = nova::Cbor::decode(bytes);
//
//  Support: uint/neg int, byte string, text string, array, map, bool,
//  null, float64. Galat bytes -> nova::FormatError.
// ============================================================
class Cbor {
public:
    static std::string encode(const Json& value);
    static Json decode(std::string_view bytes);
};

} // namespace nova
