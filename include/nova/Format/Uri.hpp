#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Uri — URL / URI parser (RFC 3986)
//
//  Usage:
//      nova::Uri u = nova::Uri::parse("https://user@example.com:8080/docs/index.html?a=1#top");
//      u.scheme;     // "https"
//      u.userinfo;   // "user"
//      u.host;       // "example.com"
//      u.port;       // 8080  (-1 = nahi diya)
//      u.path;       // "/docs/index.html"
//      u.query;      // "a=1"
//      u.fragment;   // "top"
//      u.toString(); // wapas poori URI
//
//      nova::Uri rel = nova::Uri::parse("/about?x=2");
//      rel.scheme;   // ""   (relative URI)
//      rel.isAbsolute();   // false
//
//  Galat URI -> nova::FormatError. tryParse() kabhi throw nahi karta.
// ============================================================
class Uri {
public:
    std::string scheme;
    std::string userinfo;
    std::string host;
    int port = -1;
    std::string path;
    std::string query;
    std::string fragment;

    static Uri parse(std::string_view text);              // throws FormatError
    static bool tryParse(std::string_view text, Uri& out);

    bool isAbsolute() const { return !scheme.empty(); }
    bool hasAuthority() const { return !host.empty() || port >= 0; }

    std::string authority() const;     // userinfo@host:port
    std::string toString() const;      // wapas text

    static std::string encode(std::string_view text);        // percent-encode (Encoding/Url)
    static std::string decode(std::string_view text);
};

} // namespace nova
