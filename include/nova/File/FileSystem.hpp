#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nova/File/FileMode.hpp>
#include <nova/File/FileStatus.hpp>

namespace nova {

// ============================================================
//  nova::FileSystem — the std::filesystem features as functions
//
//  Everything here is static: FileSystem::exists("a.txt"), ...
//  (one place for the one-shot jobs; File / Directory are for
//  handles you keep open).
// ============================================================
class FileSystem {
public:
    // ---- path / existence ----
    static bool exists(const std::string& path);
    static bool isFile(const std::string& path);
    static bool isDirectory(const std::string& path);
    static bool isSymlink(const std::string& path);
    static bool isReadable(const std::string& path);
    static bool isWritable(const std::string& path);
    static bool isExecutable(const std::string& path);
    static bool isEmpty(const std::string& path);

    // ---- metadata ----
    static std::uintmax_t size(const std::string& path);
    static std::int64_t lastWriteTime(const std::string& path);
    static std::string lastWriteTimeText(const std::string& path);
    static Perm permissions(const std::string& path);
    static std::string permissionsText(const std::string& path);
    static FileStatus status(const std::string& path);
    static FileStatus symlinkStatus(const std::string& path);
    static std::uintmax_t hardLinkCount(const std::string& path);
    static bool equivalent(const std::string& a, const std::string& b);

    // ---- text reading ----
    static std::string readAll(const std::string& path);
    static std::vector<std::string> readLines(const std::string& path);
    static std::string readFirstLine(const std::string& path);
    static std::string readLastLine(const std::string& path);
    static std::size_t lineCount(const std::string& path);
    static std::vector<std::uint8_t> readBytes(const std::string& path);

    // ---- text writing ----
    static void writeAll(const std::string& path, const std::string& content);
    static void appendAll(const std::string& path, const std::string& content);
    static void appendLine(const std::string& path, const std::string& line);
    static void writeLines(const std::string& path, const std::vector<std::string>& lines);
    static void writeBytes(const std::string& path, const std::vector<std::uint8_t>& data);
    static void writeBytes(const std::string& path, const void* data, std::size_t n);

    // ---- create / remove ----
    static void create(const std::string& path);            // empty file
    static void touch(const std::string& path);             // create if missing, else update time
    static void createDirectory(const std::string& path);   // one folder, parent must exist
    static void createDirectories(const std::string& path); // every missing parent too
    static void remove(const std::string& path);            // file or empty folder; no-op when missing
    static void removeAll(const std::string& path);         // everything inside too; no-op when missing

    // ---- copy / move ----
    static void copy(const std::string& from, const std::string& to, CopyOption opt = CopyOption::None);
    static void copyFile(const std::string& from, const std::string& to, CopyOption opt = CopyOption::None);
    static void copyDirectory(const std::string& from, const std::string& to,
                              CopyOption opt = CopyOption::Recursive);
    static void rename(const std::string& from, const std::string& to);
    static void move(const std::string& from, const std::string& to);

    // ---- directory listing ----
    static std::vector<std::string> list(const std::string& path);          // direct entries
    static std::vector<std::string> listFiles(const std::string& path);
    static std::vector<std::string> listDirectories(const std::string& path);
    static std::vector<std::string> listRecursive(const std::string& path);
    static std::size_t entryCount(const std::string& path);
    static std::uintmax_t directorySize(const std::string& path);           // recursive bytes

    // ---- links ----
    static void createHardLink(const std::string& link, const std::string& target);
    static void createSymlink(const std::string& link, const std::string& target, bool directory = false);
    static std::string readSymlink(const std::string& path);

    // ---- paths ----
    static std::string currentPath();                       // where we are
    static void currentPath(const std::string& path);       // go to a folder
    static std::string tempPath();                          // system temp folder
    static std::string homePath();                          // HOME / USERPROFILE
    static std::string executablePath();                   // chal rahe program ka poora path
    static std::string absolute(const std::string& path);
    static std::string canonical(const std::string& path);
    static std::string weaklyCanonical(const std::string& path);
    static std::string relative(const std::string& path, const std::string& base = "");
    static std::string normalize(const std::string& path);  // collapse . and ..
    static std::string fileName(const std::string& path);
    static std::string stem(const std::string& path);
    static std::string extension(const std::string& path);
    static std::string parentPath(const std::string& path);
    static std::string join(const std::string& a, const std::string& b);
    static std::string join(const std::vector<std::string>& parts);
    static bool isAbsolutePath(const std::string& path);
    static bool isRelativePath(const std::string& path);

    // ---- permissions ----
    static void setPermissions(const std::string& path, Perm p);
    static void addPermission(const std::string& path, Perm p);
    static void removePermission(const std::string& path, Perm p);

    // ---- disk space ----
    static std::uintmax_t spaceAvailable(const std::string& path);
    static std::uintmax_t spaceFree(const std::string& path);
    static std::uintmax_t spaceCapacity(const std::string& path);
};

} // namespace nova
