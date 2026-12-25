#pragma once

#include <cstdint>
#include <string>

#include <nova/File/FileStatus.hpp>

namespace nova {

// ============================================================
//  nova::DirectoryEntry — one entry of a directory
//
//  Same idea as std::filesystem::directory_entry.
//
//  Usage:
//      nova::DirectoryEntry e("src/main.cpp");
//      e.name();        // "main.cpp"
//      e.isRegularFile();
//      e.size();
// ============================================================
class DirectoryEntry {
private:
    std::string path_;

public:
    DirectoryEntry() = default;
    explicit DirectoryEntry(const std::string& path);

    const std::string& path() const { return path_; }
    void setPath(const std::string& path) { path_ = path; }

    // ---- name parts ----
    std::string name() const;             // "main.cpp"
    std::string stem() const;             // "main"
    std::string extension() const;        // ".cpp"
    std::string parentPath() const;       // "src"

    // ---- what it is ----
    bool exists() const;
    bool isDirectory() const;
    bool isRegularFile() const;
    bool isSymlink() const;

    // ---- metadata ----
    std::uintmax_t size() const;
    std::int64_t lastWriteTime() const;
    FileStatus status() const;
    FileStatus symlinkStatus() const;

    bool operator==(const DirectoryEntry& other) const { return path_ == other.path_; }
    bool operator!=(const DirectoryEntry& other) const { return path_ != other.path_; }
};

} // namespace nova
