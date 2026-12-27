#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::QueryString — "?a=1&b=2" ko parse / build karna
//
//  Usage:
//      auto pairs = nova::QueryString::parse("a=1&b=hello%20world&flag");
//      // {{"a","1"}, {"b","hello world"}, {"flag",""}}
//
//      nova::QueryString::get("a=1&b=2", "b");          // "2"
//      nova::QueryString::get("a=1", "x", "0");         // "0"
//      nova::QueryString::has("a=1&b=2", "a");          // true
//
//      nova::QueryString::build({{"name", "Ram Kumar"}, {"page", "2"}});
//      // "name=Ram+Kumar&page=2"
//
//      nova::QueryString::set("a=1", "b", "2");         // "a=1&b=2"
//      nova::QueryString::remove("a=1&b=2", "a");       // "b=2"
//
//  '+' aur %XX dono decode hote hain (form / query style).
// ============================================================
class QueryString {
public:
    using Pair = std::pair<std::string, std::string>;

    static std::vector<Pair> parse(std::string_view query);
    static std::string build(const std::vector<Pair>& pairs);

    static bool has(std::string_view query, std::string_view key);
    static std::string get(std::string_view query, std::string_view key,
                           const std::string& fallback = "");

    static std::string set(std::string_view query, std::string_view key, std::string_view value);
    static std::string remove(std::string_view query, std::string_view key);
};

} // namespace nova
