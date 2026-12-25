#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Path — fluent file path helper
//
//  Mutating methods return Path& (chaining), read-only
//  methods return their natural type.
//
//  Usage:
//      nova::Path("src/../src/String").normalize().append("Str.cpp").get();
//      // "src/String/Str.cpp"
// ============================================================
class Path {
private:
    std::string value;

public:
    Path() = default;
    Path(const std::string& p) : value(p) {}
    Path(const char* p) : value(p ? p : "") {}

    // ---- accessors ----
    const std::string& get() const { return value; }
    Path& set(const std::string& p);
    Path& reset();

    // ---- mutating (return Path&) ----
    Path& append(const std::string& part);       // join with '/' handling
    Path& normalize();                           // collapse //, . and ..
    Path& normalizeSlashes();                    // '\' -> '/'
    Path& parent();                              // directory part
    Path& fileName();                            // part after last '/'
    Path& stem();                                // file name without extension
    Path& extension();                           // ".cpp" (with the dot)
    Path& withExtension(const std::string& ext);
    Path& stripExtension();

    // ---- queries ----
    bool isAbsolute() const;
    bool isRelative() const;
    bool hasExtension() const;
    std::vector<std::string> components() const;
    std::size_t size() const;
    bool empty() const;
    std::string toString() const;

    // ---- static helper ----
    static Path join(const std::string& a, const std::string& b);
};

} // namespace nova
