#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::XmlNode — XML DOM ka ek element
// ============================================================
class XmlNode {
public:
    std::string name;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::string text;                       // direct text content (entities decode ho ke)
    std::vector<XmlNode> children;

    bool hasAttribute(std::string_view key) const;
    std::string attribute(std::string_view key, const std::string& fallback = "") const;
    void setAttribute(const std::string& key, const std::string& value);

    std::vector<XmlNode> childrenNamed(std::string_view childName) const;
    XmlNode* firstChild(std::string_view childName);
    const XmlNode* firstChild(std::string_view childName) const;

    std::string innerText() const;          // sab children ka text jodkar
};

// ============================================================
//  nova::Xml — XML parser + dumper + basic XPath
//
//  Usage:
//      nova::XmlNode root = nova::Xml::parse(R"(
//          <books count="2">
//            <book id="1"><title>Nova</title></book>
//            <book id="2"><title>Json</title></book>
//          </books>)");
//
//      root.name;                                   // "books"
//      root.attribute("count");                     // "2"
//
//      auto books = nova::Xml::select(root, "/books/book");
//      books.size();                                // 2
//
//      auto titles = nova::Xml::selectText(root, "/books/book/title");   // {"Nova", "Json"}
//      auto ids = nova::Xml::selectAttribute(root, "/books/book", "id"); // {"1", "2"}
//
//      std::string out = nova::Xml::dump(root);     // pretty XML wapas
//
//  XPath (basic): /a/b, //b (koi bhi neeche), *, @attr, [1] index (1 se).
//  Galat XML -> nova::FormatError.
// ============================================================
class Xml {
public:
    static XmlNode parse(std::string_view text);

    static std::string dump(const XmlNode& node, bool pretty = true);

    static std::vector<XmlNode> select(const XmlNode& root, std::string_view xpath);
    static std::vector<std::string> selectText(const XmlNode& root, std::string_view xpath);
    static std::vector<std::string> selectAttribute(const XmlNode& root, std::string_view xpath,
                                                    std::string_view attribute);
};

} // namespace nova
