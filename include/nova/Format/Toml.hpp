#pragma once

#include <string>
#include <string_view>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Toml — TOML parser + dumper (nova::Json me convert)
//
//  Usage:
//      nova::Json cfg = nova::Toml::parse(R"(
//          [server]
//          host = "127.0.0.1"
//          port = 8080
//          debug = false
//
//          [[users]]
//          name = "Ram"
//      )");
//
//      cfg["server"]["port"].toInt();     // 8080
//      cfg["users"][0]["name"].asString(); // "Ram"
//
//      std::string text = nova::Toml::dump(cfg);   // Json -> TOML
//
//  Support: [table], [a.b], [[array.of.tables]], dotted keys, basic/literal
//  strings (escapes + multiline), integers (dec/hex/oct/bin, underscores),
//  floats, booleans, arrays (multi-line, trailing comma), inline tables.
//  Dates/times string ki tarah rehti hain; inf/-inf/nan (aur +nan/-nan) double
//  ban jate hain (std::numeric_limits<double>::infinity() / quiet_NaN()).
//  Galat TOML -> nova::FormatError.
// ============================================================
class Toml {
public:
    static Json parse(std::string_view text);
    static Json parseFile(const std::string& path);

    static std::string dump(const Json& value);
};

} // namespace nova
