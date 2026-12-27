#pragma once

#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::FormatError — kisi bhi Format parser ka galat input
//  (CSV, INI, TOML, YAML, XML, HTML, URI, archive, protobuf, SQL)
// ============================================================
class FormatError : public std::runtime_error {
public:
    explicit FormatError(const std::string& what) : std::runtime_error(what) {}
};

} // namespace nova
