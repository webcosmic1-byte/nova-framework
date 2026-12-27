#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::HtmlNode — HTML DOM ka ek element
// ============================================================
class HtmlNode {
public:
    std::string tag;                       // "div", "p", ... (root ka "#document")
    std::vector<std::pair<std::string, std::string>> attributes;
    std::string text;                      // direct text content
    std::vector<HtmlNode> children;

    bool hasAttribute(std::string_view key) const;
    std::string attribute(std::string_view key, const std::string& fallback = "") const;
    bool hasClass(std::string_view className) const;
    std::vector<HtmlNode> childrenNamed(std::string_view childTag) const;
    std::string innerText() const;         // sab text (children ke saath)
};

// ============================================================
//  nova::HtmlParser — HTML parse + CSS-like query
//
//  Usage:
//      nova::HtmlNode doc = nova::HtmlParser::parse(R"(
//          <div class="card">
//            <h1 id="title">Nova</h1>
//            <a href="/docs">Docs</a>
//          </div>)");
//
//      auto links = nova::HtmlParser::query(doc, "a[href]");
//      links[0].attribute("href");               // "/docs"
//
//      auto h1 = nova::HtmlParser::queryFirst(doc, "div.card h1#title");
//      h1.innerText();                           // "Nova"
//
//      nova::HtmlParser::query(doc, "a, h1");    // dono
//
//  Selector: tag, #id, .class, [attr], [attr=value], *, descendant "a b",
//  child "a > b", comma list "a, b". Galat HTML par ye lenient hai (throw nahi).
// ============================================================
class HtmlParser {
public:
    static HtmlNode parse(std::string_view html);
    static std::vector<HtmlNode> query(const HtmlNode& root, std::string_view selector);
    static HtmlNode queryFirst(const HtmlNode& root, std::string_view selector);
};

} // namespace nova
