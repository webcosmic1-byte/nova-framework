#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::StringView — lightweight, non-owning view of a string
//
//  It does NOT copy the text; it only points at it.
//  So the text it points to must stay alive while you use it.
//
//  Usage:
//      std::string line = "  hello world  ";
//      nova::StringView v(line);
//      v.trim().startsWith("hello");   // true, no copy made
// ============================================================
class StringView {
private:
    std::string_view view;

public:
    StringView() = default;
    StringView(std::string_view v) : view(v) {}
    explicit StringView(const std::string& s) : view(s) {}   // explicit: no temporary string
    StringView(const char* s) : view(s ? s : "") {}

    std::string_view get() const { return view; }

    // ---- size / character access ----
    const char* data() const;
    std::size_t size() const;
    std::size_t length() const;
    bool empty() const;
    char at(std::size_t i) const;        // throws std::out_of_range
    char front() const;
    char back() const;

    // ---- slicing (still a view, no copy) ----
    StringView substr(std::size_t pos, std::size_t len = std::string_view::npos) const;
    StringView trim() const;

    // ---- search ----
    bool startsWith(std::string_view s) const;
    bool endsWith(std::string_view s) const;
    bool contains(std::string_view s) const;
    int indexOf(std::string_view s) const;      // -1 if not found

    // ---- compare ----
    int compare(std::string_view s) const;
    bool equals(std::string_view s) const;
    bool equalsIgnoreCase(std::string_view s) const;

    // ---- split / convert ----
    std::vector<StringView> split(char delim) const;
    std::string toString() const;

    bool operator==(std::string_view s) const;
    bool operator!=(std::string_view s) const;
    bool operator<(std::string_view s) const;
};

} // namespace nova
