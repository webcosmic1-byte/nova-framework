#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::Zip — zip file padhna / likhna (deflate compression)
//
//  Usage:
//      std::vector<nova::Zip::Entry> entries = {
//          {"hello.txt", "Hello, Nova!"},
//          {"docs/readme.md", "# Nova"},
//      };
//      nova::Zip::write("out.zip", entries);
//
//      auto read = nova::Zip::read("out.zip");
//      read[0].name;     // "hello.txt"
//      read[0].data;     // "Hello, Nova!"
//
//      // memory me bhi (file ke bina)
//      std::string bytes = nova::Zip::writeBytes(entries);
//      auto fromMemory = nova::Zip::readBytes(bytes);
//
//  - write: deflate (compression method 8) use karta hai
//  - read: stored (0) aur deflated (8) dono chalte hain
//  - galat / toota hua zip -> nova::FormatError
// ============================================================
class Zip {
public:
    struct Entry {
        std::string name;
        std::string data;
    };

    static std::string writeBytes(const std::vector<Entry>& entries);
    static std::vector<Entry> readBytes(std::string_view bytes);

    static bool write(const std::string& path, const std::vector<Entry>& entries);
    static std::vector<Entry> read(const std::string& path);

    static std::vector<std::string> names(std::string_view bytes);
};

} // namespace nova
