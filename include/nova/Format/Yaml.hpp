#pragma once

#include <string>
#include <string_view>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Yaml — YAML parser + dumper (nova::Json me convert)
//
//  Usage:
//      nova::Json cfg = nova::Yaml::parse(R"(
//          server:
//            host: 127.0.0.1
//            port: 8080
//            debug: false
//          users:
//            - Ram
//            - Sita
//      )");
//
//      cfg["server"]["port"].toInt();     // 8080
//      cfg["users"][1].asString();        // "Sita"
//
//      std::string text = nova::Yaml::dump(cfg);   // Json -> YAML
//
//  Support: block mappings, block sequences (- item), nested indent, plain /
//  single-quoted / double-quoted scalars, block scalars (| aur >), flow
//  sequences [a, b] aur flow maps {a: 1}, comments (#), null/true/false/numbers.
//  Galat YAML -> nova::FormatError.
// ============================================================
class Yaml {
public:
    static Json parse(std::string_view text);
    static Json parseFile(const std::string& path);

    static std::string dump(const Json& value);
};

} // namespace nova
