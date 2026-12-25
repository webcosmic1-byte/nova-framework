#pragma once

#include <string>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::JsonFile — read / write a JSON file
//
//      nova::Json cfg = nova::JsonFile::read("config.json");
//      nova::JsonFile::write("out.json", cfg, 2);
//
//  read()  throws JsonFileError (cannot open) or JsonParseError (bad JSON).
//  write() throws JsonFileError (cannot open / write).
//  tryRead() / tryWrite() give a bool instead of throwing.
// ============================================================
class JsonFile {
public:
    static Json read(const std::string& path);
    static bool tryRead(const std::string& path, Json& out);

    static void write(const std::string& path, const Json& value, int indent = 2);
    static bool tryWrite(const std::string& path, const Json& value, int indent = 2);
};

} // namespace nova
