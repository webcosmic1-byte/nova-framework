#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::JsonPointer — RFC 6901 JSON Pointer
//
//      ""                -> the whole document (root)
//      "/users/0/name"   -> tokens: "users", "0", "name"
//      "/"               -> one token: "" (the empty key)
//
//  Inside a token "~" is written "~0" and "/" is written "~1".
//
//  Usage:
//      nova::JsonPointer p("/users/0/name");
//      j.atPointer(p);                  // read
//      p.back();                        // "/users/0"
//      p.pushBack("age");               // "/users/0/name/age"
// ============================================================
class JsonPointer {
private:
    std::string text;   // always "" or starts with '/'

public:
    JsonPointer() = default;                            // root pointer ""
    explicit JsonPointer(const std::string& pointer);   // throws JsonPointerError

    const std::string& toString() const { return text; }
    bool isRoot() const { return text.empty(); }
    bool empty() const { return text.empty(); }
    std::size_t size() const;                           // number of tokens

    std::vector<std::string> tokens() const;            // decoded tokens
    JsonPointer back() const;                           // pointer without the last token
    JsonPointer parent() const { return back(); }
    JsonPointer pushBack(const std::string& token) const;

    bool operator==(const JsonPointer& other) const { return text == other.text; }
    bool operator!=(const JsonPointer& other) const { return text != other.text; }
};

} // namespace nova
