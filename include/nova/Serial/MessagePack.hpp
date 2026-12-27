#pragma once

#include <string>
#include <string_view>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::MessagePack — MessagePack encode / decode (nova::Json se)
//
//  Usage:
//      nova::Json value = nova::Json::parse(R"({"name":"Nova","count":3,"ok":true})");
//      std::string bytes = nova::MessagePack::encode(value);
//      nova::Json back = nova::MessagePack::decode(bytes);
//
//  Support: nil, bool, int (sab sizes), float/double, string, bin,
//  array, map. Galat bytes -> nova::FormatError.
// ============================================================
class MessagePack {
public:
    static std::string encode(const Json& value);
    static Json decode(std::string_view bytes);
};

} // namespace nova
