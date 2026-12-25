#pragma once

#include <cstdint>
#include <string>

#include <nova/File/FileMode.hpp>

namespace nova {

// ============================================================
//  nova::FileStatus — what a path is + its metadata
//
//  Same idea as std::filesystem::file_status + the size and
//  times that std::filesystem::directory_entry gives.
// ============================================================
class FileStatus {
private:
    FileType type_ = FileType::None;
    std::uintmax_t size_ = 0;
    Perm perms_ = Perm::None;
    std::int64_t mtime_ = 0;    // last write, seconds since epoch
    std::int64_t atime_ = 0;    // last access, seconds since epoch

public:
    FileStatus() = default;
    FileStatus(FileType type, std::uintmax_t size, Perm perms, std::int64_t mtime, std::int64_t atime);

    // ---- type ----
    bool exists() const { return type_ != FileType::None; }
    FileType type() const { return type_; }
    const char* typeName() const;                 // "regular", "directory", "symlink", ...

    bool isRegularFile() const;
    bool isDirectory() const;
    bool isSymlink() const;
    bool isBlock() const;
    bool isCharacter() const;
    bool isFifo() const;
    bool isSocket() const;
    bool isOther() const;

    // ---- metadata ----
    std::uintmax_t size() const { return size_; }
    Perm permissions() const { return perms_; }
    std::int64_t lastWriteTime() const { return mtime_; }   // seconds since epoch
    std::int64_t lastAccessTime() const { return atime_; }  // seconds since epoch

    std::string lastWriteTimeText() const;        // "2026-12-25 12:00:00"
    std::string lastAccessTimeText() const;
    std::string permissionsText() const;          // "rwxr-xr-x"
};

} // namespace nova
