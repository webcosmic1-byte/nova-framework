#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Path — fluent file path helper
//
//  Do tarah ke methods:
//    - badalne wale (return Path&)        : append, normalize, set, ...
//    - poochhne wale (const, return value): fileName, stem, extension,
//                                           parent, hasExtension, ...
//  Poochhne se path badalta nahi.
//
//  Constructor har '\' ko '/' kar deta hai, isliye andar ka path
//  hamesha forward-slash hota hai (Windows path bhi wahi kaam karta hai).
//
//  Usage:
//      nova::Path p("src/../src/String/Str.cpp");
//      p.normalize().get();   // "src/String/Str.cpp"
//      p.extension();         // ".cpp"   (p waisa hi rehta hai)
// ============================================================
class Path {
private:
    std::string value;

public:
    Path() = default;
    Path(const std::string& p);
    Path(const char* p);

    // ---- accessors ----
    const std::string& get() const { return value; }
    Path& set(const std::string& p);
    Path& reset();

    // ---- mutating (return Path&) ----
    Path& append(const std::string& part);       // join with '/' handling
    Path& normalize();                           // collapse //, . and ..
    Path& normalizeSlashes();                    // '\' -> '/'
    Path& withExtension(const std::string& ext);
    Path& stripExtension();

    // ---- asking (const: the path does NOT change) ----
    std::string fileName() const;                // part after last '/'
    std::string stem() const;                    // file name without extension
    std::string extension() const;               // ".cpp" (with the dot)
    Path parent() const;                         // directory part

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
