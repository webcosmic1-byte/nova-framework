#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::Tar — tar archive padhna / likhna (ustar format)
//
//  Usage:
//      std::vector<nova::Tar::Entry> entries = {
//          {"hello.txt", "Hello, Nova!"},
//      };
//      nova::Tar::write("out.tar", entries);
//
//      auto read = nova::Tar::read("out.tar");
//      read[0].name;     // "hello.txt"
//      read[0].data;     // "Hello, Nova!"
//
//      std::string bytes = nova::Tar::writeBytes(entries);
//      auto fromMemory = nova::Tar::readBytes(bytes);
//
//  Galat tar -> nova::FormatError. (Directories ko skip kar deta hai.)
// ============================================================
class Tar {
public:
    struct Entry {
        std::string name;
        std::string data;
    };

    static std::string writeBytes(const std::vector<Entry>& entries);
    static std::vector<Entry> readBytes(std::string_view bytes);

    static bool write(const std::string& path, const std::vector<Entry>& entries);
    static std::vector<Entry> read(const std::string& path);
};

} // namespace nova
