#pragma once

#include <cstddef>
#include <string>

namespace nova {

// ============================================================
//  nova::StringBuilder — fast string building
//
//  Use it when you append many pieces to build one string
//  (Str::append creates/moves a string each time; this keeps
//  one buffer and grows it).
//
//  Usage:
//      nova::StringBuilder sb;
//      sb << "user=" << 42 << " name=" << name;
//      std::string out = sb.str();
// ============================================================
class StringBuilder {
private:
    std::string buffer;

public:
    StringBuilder() = default;
    explicit StringBuilder(const std::string& initial) : buffer(initial) {}
    explicit StringBuilder(const char* initial) : buffer(initial ? initial : "") {}

    // ---- append ----
    StringBuilder& append(const std::string& s);
    StringBuilder& append(const char* s);
    StringBuilder& append(char c);
    StringBuilder& append(int v);
    StringBuilder& append(long long v);
    StringBuilder& append(double v, int precision = 6);
    StringBuilder& appendLine(const std::string& s = "");        // adds '\n'
    StringBuilder& appendRepeated(const std::string& s, int times);

    // ---- edit ----
    StringBuilder& insert(std::size_t pos, const std::string& s);
    StringBuilder& clear();
    StringBuilder& reserve(std::size_t n);

    // ---- read ----
    std::size_t size() const;
    bool empty() const;
    const std::string& str() const;      // the buffer (no copy)
    std::string toString() const;        // copy
    std::string take();                  // move out, builder becomes empty

    // ---- stream style ----
    StringBuilder& operator<<(const std::string& s);
    StringBuilder& operator<<(const char* s);
    StringBuilder& operator<<(char c);
    StringBuilder& operator<<(int v);
    StringBuilder& operator<<(long long v);
    StringBuilder& operator<<(double v);
};

} // namespace nova
