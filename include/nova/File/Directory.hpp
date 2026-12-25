#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nova/File/DirectoryEntry.hpp>

namespace nova {

// ============================================================
//  nova::Directory — one folder
//
//  Usage:
//      nova::Directory d("src");
//      d.exists();              // true
//      d.entries();             // {"src/Json", "src/Math.cpp", ...}
//      d.files();               // only files
//      d.subdirectories();      // only folders
// ============================================================
class Directory {
private:
    std::string path_;

public:
    Directory() = default;
    explicit Directory(const std::string& path);

    const std::string& path() const { return path_; }
    void setPath(const std::string& path) { path_ = path; }

    // ---- queries ----
    bool exists() const;
    bool isEmpty() const;
    std::size_t count() const;                 // direct entries
    std::size_t fileCount() const;
    std::size_t directoryCount() const;
    std::uintmax_t size() const;               // total bytes of everything inside

    // ---- listing ----
    std::vector<std::string> entries() const;          // direct entries, full paths
    std::vector<std::string> files() const;            // direct files only
    std::vector<std::string> subdirectories() const;   // direct folders only
    std::vector<std::string> recursiveEntries() const; // everything, depth first
    std::vector<DirectoryEntry> entryObjects() const;  // entries as DirectoryEntry
    DirectoryEntry entry(const std::string& name) const;   // one entry by name

    // ---- change ----
    bool create() const;        // make this folder (parent must exist)
    bool createAll() const;     // make this folder and every missing parent
    bool remove() const;        // remove it if it is empty
    bool removeAll() const;     // remove it with everything inside
};

} // namespace nova
