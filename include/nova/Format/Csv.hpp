#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Csv — CSV reader / writer (RFC 4180 jaisa)
//
//  Usage:
//      auto rows = nova::Csv::parse("name,age\nRam,20\nSita,21\n");
//      // rows[0] = {"name", "age"}, rows[1] = {"Ram", "20"}
//
//      auto table = nova::Csv::parseWithHeaders("name,age\nRam,20\n");
//      table.headers;          // {"name", "age"}
//      table.rows[0][0];       // "Ram"
//
//      std::string text = nova::Csv::write(rows);          // wapas CSV
//
//      // CSV <-> JSON
//      nova::Json json = nova::Csv::toJson("name,age\nRam,20\n");
//      // [{"name":"Ram","age":"20"}]
//      std::string back = nova::Csv::fromJson(json);
//
//  - Quoted fields: "a,b" ek hi field, andar "" -> ek " character
//  - Field ke andar newline (quoted) chal jati hai
//  - CRLF aur LF dono chalti hain
//  - Galat (band na hua) quote -> nova::FormatError
// ============================================================
class Csv {
public:
    using Row = std::vector<std::string>;
    using Rows = std::vector<Row>;

    struct Table {
        std::vector<std::string> headers;
        Rows rows;
    };

    static Rows parse(std::string_view text, char delimiter = ',');
    static Table parseWithHeaders(std::string_view text, char delimiter = ',');

    static std::string write(const Rows& rows, char delimiter = ',');
    static std::string write(const Table& table, char delimiter = ',');

    // ek field ko CSV ke liye safe banata hai (zarurat ho to quotes lagata hai)
    static std::string escapeField(std::string_view field, char delimiter = ',');

    // CSV -> JSON: pehli row headers, aage har row ek object (sab values string)
    static Json toJson(std::string_view text, char delimiter = ',');

    // JSON -> CSV: array of objects (keys = headers) ya array of arrays
    static std::string fromJson(const Json& data, char delimiter = ',');
};

} // namespace nova
