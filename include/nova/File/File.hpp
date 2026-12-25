#pragma once

#include <cstdint>
#include <functional>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <nova/File/FileMode.hpp>

namespace nova {

// ============================================================
//  nova::File — a file you can read, write and seek in
//
//  It wraps std::fstream and covers what std::ifstream /
//  std::ofstream / std::fstream do, with a simpler API.
//
//  Usage:
//      nova::File f("notes.txt", nova::OpenMode::Write);
//      f.writeLine("hello");
//      f.close();
//
//      nova::File r("notes.txt");
//      std::string text = r.readAll();
// ============================================================
class File {
private:
    std::fstream stream_;
    std::string path_;
    OpenMode mode_ = OpenMode::Read;
    bool open_ = false;

public:
    File() = default;
    explicit File(const std::string& path, OpenMode mode = OpenMode::Read);
    ~File();

    File(const File&) = delete;
    File& operator=(const File&) = delete;
    File(File&& other) noexcept;
    File& operator=(File&& other) noexcept;

    // ---- open / close ----
    bool open(const std::string& path, OpenMode mode = OpenMode::Read);   // false on failure
    void close();
    bool isOpen() const { return open_; }
    const std::string& path() const { return path_; }
    OpenMode mode() const { return mode_; }

    // ---- state (same names as the stream states) ----
    bool isEof() const;
    bool isGood() const;
    bool isBad() const;
    bool isFail() const;
    void clear();

    // ---- reading ----
    std::string readAll();                              // everything from the current position
    std::string read(std::size_t n);                    // up to n characters
    std::string readLine();                             // one line, without the newline
    std::optional<std::string> getLine();               // same, nullopt at end of file
    std::vector<std::string> lines();                   // all remaining lines
    std::size_t forEachLine(const std::function<void(const std::string&)>& fn);  // returns line count
    std::vector<std::uint8_t> readBytes(std::size_t n);
    std::vector<std::uint8_t> readAllBytes();
    char readChar();                                    // '\0' at end of file
    int peek();                                         // next character, -1 at end of file
    std::size_t readInto(char* buffer, std::size_t n);  // bytes actually read

    // ---- writing ----
    void write(const std::string& text);
    void writeLine(const std::string& text);
    void writeChar(char c);
    void writeBytes(const std::vector<std::uint8_t>& data);
    void writeBytes(const void* data, std::size_t n);

    // ---- position ----
    std::uint64_t tell();
    void seek(std::int64_t offset, SeekFrom from = SeekFrom::Begin);
    void rewind();                                      // seek(0, Begin)
    void seekEnd();                                     // seek(0, End)
    std::uint64_t size() const;                         // size of the file on disk
    void truncate(std::uint64_t newSize);               // cut / grow the file
    void flush();
};

} // namespace nova
