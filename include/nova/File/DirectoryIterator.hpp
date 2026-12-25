#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::DirectoryIterator — walk a directory entry by entry
//
//  Same idea as std::filesystem::directory_iterator and
//  recursive_directory_iterator, in one class.
//
//  Usage:
//      nova::DirectoryIterator it("src", true);     // true = recursive
//      while (it.hasNext()) {
//          std::string p = it.next();
//      }
//
//      for (const std::string& p : nova::DirectoryIterator("src")) { ... }
// ============================================================
class DirectoryIterator {
private:
    std::vector<std::string> entries_;
    std::size_t index_ = 0;

public:
    DirectoryIterator() = default;
    explicit DirectoryIterator(const std::string& path, bool recursive = false);

    // ---- cursor style ----
    bool hasNext() const { return index_ < entries_.size(); }
    std::string next();
    const std::string& current() const;
    void reset() { index_ = 0; }

    std::size_t size() const { return entries_.size(); }
    std::size_t position() const { return index_; }
    std::size_t remaining() const { return entries_.size() - index_; }

    // ---- range-for style ----
    std::vector<std::string>::const_iterator begin() const { return entries_.begin(); }
    std::vector<std::string>::const_iterator end() const { return entries_.end(); }
};

} // namespace nova
