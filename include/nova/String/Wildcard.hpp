#pragma once

#include <string>

namespace nova {

// ============================================================
//  nova::Wildcard — glob style pattern matching
//
//      *  -> any sequence of characters (including none)
//      ?  -> exactly one character
//
//  Usage:
//      nova::Wildcard("*.hpp").matches("Str.hpp");       // true
//      nova::Wildcard::match("route/?", "route/1");      // true
// ============================================================
class Wildcard {
private:
    std::string pattern;

public:
    Wildcard() = default;
    explicit Wildcard(const std::string& p) : pattern(p) {}
    explicit Wildcard(const char* p) : pattern(p ? p : "") {}

    const std::string& get() const { return pattern; }
    Wildcard& set(const std::string& p);

    bool matches(const std::string& text) const;
    bool matchesIgnoreCase(const std::string& text) const;

    // one-shot helpers
    static bool match(const std::string& pattern, const std::string& text);
    static bool matchIgnoreCase(const std::string& pattern, const std::string& text);
};

} // namespace nova
