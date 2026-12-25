#pragma once

#include <cstdint>
#include <string>

namespace nova {

// ============================================================
//  nova::TempFile — a temporary file that cleans itself up
//
//  The file is created with a unique name and removed again
//  when the object goes out of scope (unless you call keep()).
//
//  Usage:
//      nova::TempFile t;
//      t.write("hello");
//      std::string text = t.read();
//      std::string p = t.path();
// ============================================================
class TempFile {
private:
    std::string path_;
    bool keep_ = false;

public:
    TempFile();                                // unique name in the system temp folder
    explicit TempFile(const std::string& prefix);
    ~TempFile();

    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;
    TempFile(TempFile&& other) noexcept;
    TempFile& operator=(TempFile&& other) noexcept;

    const std::string& path() const { return path_; }
    bool exists() const;
    void keep();                               // do not delete it on destruction

    void write(const std::string& content) const;
    void append(const std::string& content) const;
    std::string read() const;
    std::uintmax_t size() const;

    static std::string uniquePath(const std::string& prefix = "nova");
};

} // namespace nova
