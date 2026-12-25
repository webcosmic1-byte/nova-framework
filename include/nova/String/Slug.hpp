#pragma once

#include <string>

namespace nova {

// ============================================================
//  nova::Slug — URL friendly text
//
//      "Hello, World! 2026"  ->  "hello-world-2026"
//
//  Rules: lower-case, every non-alphanumeric run becomes one
//  separator, leading/trailing separators are removed.
//
//  Note: only ASCII letters/digits are kept, so "café" -> "caf".
//  Non-English text needs its own transliteration step first.
// ============================================================
class Slug {
private:
    std::string value;

public:
    Slug() = default;
    explicit Slug(const std::string& text, char separator = '-');

    const std::string& get() const { return value; }
    Slug& set(const std::string& text, char separator = '-');
    std::string toString() const;

    // one-shot helper
    static std::string make(const std::string& text, char separator = '-');
};

} // namespace nova
