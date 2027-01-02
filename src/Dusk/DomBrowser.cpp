// ============================================================
//  nova::Dusk::DomBrowser — implementation (no-browser DOM mode)
//
//  Yahan HTML nova::Format::HtmlParser se parse hota hai aur uske
//  HtmlNode tree par ek chhota CSS-subset selector engine + Dusk jaise
//  assertions chalte hain. Koi network, koi Chrome, koi WebDriver nahi.
// ============================================================

#include <nova/Dusk/DomBrowser.hpp>

#include <nova/Encoding/Html.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/Format/QueryString.hpp>

#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace nova {
namespace Dusk {

namespace {

// ------------------------------------------------------------
//  chhote string helpers
// ------------------------------------------------------------

bool isSpaceCh(char c)
{
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

std::string lowerAscii(std::string_view text)
{
    std::string out(text);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trimAscii(std::string_view text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && isSpaceCh(text[begin])) ++begin;
    while (end > begin && isSpaceCh(text[end - 1])) --end;
    return std::string(text.substr(begin, end - begin));
}

// "Hello   \n  duniya" -> "Hello duniya" (assertSeeText ki comparison ke liye)
std::string collapseWhitespace(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    bool pending = false;
    for (char c : text) {
        if (isSpaceCh(c)) {
            pending = !out.empty();
            continue;
        }
        if (pending) {
            out += ' ';
            pending = false;
        }
        out += c;
    }
    return out;
}

// lowercase + saara whitespace hata diya (style="display : none" bhi pakad me aaye)
std::string compactLower(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (isSpaceCh(c)) continue;
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool isIdentChar(char c)
{
    const unsigned char u = static_cast<unsigned char>(c);
    return std::isalnum(u) != 0 || c == '-' || c == '_' || u > 127;
}

std::string stripFragment(const std::string& url)
{
    const std::size_t hash = url.find('#');
    return hash == std::string::npos ? url : url.substr(0, hash);
}

// URL se query (aur fragment) hata do -> sirf path
std::string stripQuery(const std::string& url)
{
    std::size_t cut = url.size();
    const std::size_t q = url.find('?');
    if (q != std::string::npos) cut = q;
    const std::size_t h = url.find('#');
    if (h != std::string::npos && h < cut) cut = h;
    return url.substr(0, cut);
}

// ------------------------------------------------------------
//  HtmlNode par attribute helpers (parser names ko lowercase rakhta hai,
//  par hum apni taraf se bhi lowercase compare karte hain)
// ------------------------------------------------------------

bool getAttribute(const HtmlNode& node, const std::string& name, std::string& out)
{
    const std::string want = lowerAscii(name);
    for (const auto& kv : node.attributes) {
        if (lowerAscii(kv.first) == want) {
            out = kv.second;
            return true;
        }
    }
    return false;
}

void setAttribute(HtmlNode& node, const std::string& name, const std::string& value)
{
    const std::string want = lowerAscii(name);
    for (auto& kv : node.attributes) {
        if (lowerAscii(kv.first) == want) {
            kv.second = value;
            return;
        }
    }
    node.attributes.emplace_back(want, value);
}

bool removeAttribute(HtmlNode& node, const std::string& name)
{
    const std::string want = lowerAscii(name);
    for (std::size_t i = 0; i < node.attributes.size(); ++i) {
        if (lowerAscii(node.attributes[i].first) == want) {
            node.attributes.erase(node.attributes.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

template <typename NodeT>
void collectTags(NodeT& node, const std::string& tag, std::vector<NodeT*>& out)
{
    for (auto& child : node.children) {
        if (lowerAscii(child.tag) == tag) out.push_back(&child);
        collectTags(child, tag, out);
    }
}

// ------------------------------------------------------------
//  CSS subset ka selector model
//
//  Support: tag, *, #id, .class, [attr], [attr=v], [attr^=v], [attr$=v],
//  [attr*=v], [attr~=v], descendant "a b", child "a > b", comma list,
//  :first-child, :last-child, :only-child, :nth-child(An+B|odd|even)
// ------------------------------------------------------------

struct AttrTest {
    enum Op { Present, Equals, Prefix, Suffix, Contains, Word };
    std::string name;
    std::string value;
    Op op = Present;
};

struct Compound {
    enum Pseudo { NoPseudo, FirstChild, LastChild, OnlyChild, NthChild };
    std::string tag;                        // "" ya "*" = koi bhi
    std::string id;
    std::vector<std::string> classes;
    std::vector<AttrTest> attrs;
    Pseudo pseudo = NoPseudo;
    long nthA = 0;                          // :nth-child(An+B)
    long nthB = 0;
};

struct Part {
    Compound compound;
    bool childCombinator = false;           // true = pichhle part ka direct child
};

struct Complex {
    std::vector<Part> parts;
};

struct SelectorList {
    std::vector<Complex> items;
};

// "2n+1" / "odd" / "-n+3" / "4" -> (a, b)
long parseNthNumber(const std::string& text, bool allowSign, const std::string& original)
{
    if (text.empty()) {
        throw DuskError("css selector galat: \"" + original + "\" — nth-child me number nahi mila");
    }
    const char* begin = text.c_str();
    char* end = nullptr;
    const long value = std::strtol(begin, &end, 10);
    if (end == begin || *end != '\0' || (!allowSign && value < 0)) {
        throw DuskError("css selector galat: \"" + original + "\" — nth-child me \"" + text +
                        "\" samajh nahi aaya");
    }
    return value;
}

void parseNth(const std::string& arg, Compound& out, const std::string& original)
{
    const std::string a = compactLower(arg);
    if (a.empty()) {
        throw DuskError("css selector galat: \"" + original + "\" — :nth-child() khaali hai");
    }
    if (a == "odd") {
        out.nthA = 2;
        out.nthB = 1;
        return;
    }
    if (a == "even") {
        out.nthA = 2;
        out.nthB = 0;
        return;
    }
    if (a == "n") {
        out.nthA = 1;
        out.nthB = 0;
        return;
    }
    const std::size_t npos = a.find('n');
    if (npos == std::string::npos) {
        out.nthA = 0;
        out.nthB = parseNthNumber(a, true, original);
        return;
    }
    const std::string aPart = a.substr(0, npos);
    const std::string bPart = a.substr(npos + 1);
    long av = 1;
    if (!aPart.empty()) {
        if (aPart == "-") av = -1;
        else if (aPart == "+") av = 1;
        else av = parseNthNumber(aPart, false, original);
    }
    out.nthA = av;
    out.nthB = bPart.empty() ? 0 : parseNthNumber(bPart, true, original);
}

// CSS selector string ko SelectorList me todo (galat selector -> DuskError)
class CssParser {
public:
    explicit CssParser(std::string text) : text_(std::move(text)) {}

    SelectorList parseList()
    {
        SelectorList list;
        std::size_t start = 0;
        int depth = 0;
        char quote = 0;
        for (std::size_t i = 0; i <= text_.size(); ++i) {
            const bool atEnd = (i == text_.size());
            const char ch = atEnd ? ',' : text_[i];
            if (!atEnd) {
                if (quote != 0) {
                    if (ch == quote) quote = 0;
                    continue;
                }
                if (ch == '"' || ch == '\'') {
                    quote = ch;
                    continue;
                }
                if (ch == '[' || ch == '(') {
                    ++depth;
                    continue;
                }
                if (ch == ']' || ch == ')') {
                    if (depth > 0) --depth;
                    continue;
                }
            }
            if (ch == ',' && depth == 0) {
                const std::string piece = trimAscii(std::string_view(text_).substr(start, i - start));
                if (!piece.empty()) list.items.push_back(parseComplex(piece));
                start = i + 1;
            }
        }
        if (list.items.empty()) fail("selector khaali hai");
        return list;
    }

private:
    [[noreturn]] void fail(const std::string& reason) const
    {
        throw DuskError("css selector galat: \"" + text_ + "\" — " + reason);
    }

    static void skipSpace(const std::string& text, std::size_t& pos)
    {
        while (pos < text.size() && isSpaceCh(text[pos])) ++pos;
    }

    std::string readIdent(const std::string& text, std::size_t& pos, const char* what) const
    {
        const std::size_t start = pos;
        while (pos < text.size() && isIdentChar(text[pos])) ++pos;
        if (pos == start) {
            fail(std::string("yahan ") + what + " ki jagah kuch aur mila");
        }
        return text.substr(start, pos - start);
    }

    AttrTest parseAttr(const std::string& text, std::size_t& pos) const
    {
        AttrTest test;
        skipSpace(text, pos);
        test.name = lowerAscii(readIdent(text, pos, "attribute ka naam"));
        skipSpace(text, pos);
        if (pos >= text.size()) fail("attribute selector me ']' nahi mila");
        if (text[pos] == ']') {
            ++pos;
            return test;
        }
        const char op = text[pos];
        if (op == '=') {
            test.op = AttrTest::Equals;
            ++pos;
        } else if ((op == '^' || op == '$' || op == '*' || op == '~') && pos + 1 < text.size() &&
                   text[pos + 1] == '=') {
            test.op = (op == '^') ? AttrTest::Prefix
                                  : (op == '$') ? AttrTest::Suffix
                                                : (op == '*') ? AttrTest::Contains : AttrTest::Word;
            pos += 2;
        } else {
            fail(std::string("attribute ka operator samajh nahi aaya: '") + op + "'");
        }

        skipSpace(text, pos);
        if (pos < text.size() && (text[pos] == '"' || text[pos] == '\'')) {
            const char q = text[pos];
            ++pos;
            const std::size_t end = text.find(q, pos);
            if (end == std::string::npos) fail("attribute ki value me quote band nahi hua");
            test.value = text.substr(pos, end - pos);
            pos = end + 1;
        } else {
            const std::size_t start = pos;
            while (pos < text.size() && text[pos] != ']' && !isSpaceCh(text[pos])) ++pos;
            test.value = text.substr(start, pos - start);
        }
        skipSpace(text, pos);
        if (pos >= text.size() || text[pos] != ']') fail("attribute selector me ']' nahi mila");
        ++pos;
        return test;
    }

    void parsePseudo(const std::string& text, std::size_t& pos, Compound& out) const
    {
        const std::string name = lowerAscii(readIdent(text, pos, "pseudo-class"));
        std::string arg;
        if (pos < text.size() && text[pos] == '(') {
            ++pos;
            const std::size_t end = text.find(')', pos);
            if (end == std::string::npos) fail("pseudo-class ka '(' band nahi hua");
            arg = trimAscii(std::string_view(text).substr(pos, end - pos));
            pos = end + 1;
        }
        if (name == "first-child") {
            out.pseudo = Compound::FirstChild;
        } else if (name == "last-child") {
            out.pseudo = Compound::LastChild;
        } else if (name == "only-child") {
            out.pseudo = Compound::OnlyChild;
        } else if (name == "nth-child") {
            out.pseudo = Compound::NthChild;
            parseNth(arg, out, text_);
        } else {
            fail("ye pseudo-class support nahi hai: :" + name);
        }
    }

    void parseCompound(const std::string& text, std::size_t& pos, Compound& out) const
    {
        bool any = false;
        while (pos < text.size()) {
            const char ch = text[pos];
            if (isSpaceCh(ch) || ch == '>' || ch == ',') break;
            if (ch == '#') {
                ++pos;
                out.id = readIdent(text, pos, "id");
                any = true;
            } else if (ch == '.') {
                ++pos;
                out.classes.push_back(readIdent(text, pos, "class"));
                any = true;
            } else if (ch == '[') {
                ++pos;
                out.attrs.push_back(parseAttr(text, pos));
                any = true;
            } else if (ch == ':') {
                ++pos;
                parsePseudo(text, pos, out);
                any = true;
            } else if (ch == '*') {
                ++pos;
                out.tag = "*";
                any = true;
            } else if (isIdentChar(ch)) {
                out.tag = lowerAscii(readIdent(text, pos, "tag"));
                any = true;
            } else {
                fail(std::string("ye character samajh nahi aaya: '") + ch + "'");
            }
        }
        if (!any) fail("selector ka ek hissa khaali hai");
    }

    Complex parseComplex(const std::string& text) const
    {
        Complex cx;
        std::size_t pos = 0;
        bool nextIsChild = false;
        while (true) {
            skipSpace(text, pos);
            if (pos >= text.size()) break;
            Part part;
            part.childCombinator = nextIsChild;
            parseCompound(text, pos, part.compound);
            cx.parts.push_back(part);
            skipSpace(text, pos);
            if (pos >= text.size()) break;
            if (text[pos] == '>') {
                nextIsChild = true;
                ++pos;
            } else if (text[pos] == '+') {
                fail("sibling combinator (+) support nahi hai");
            } else if (text[pos] == '~') {
                fail("sibling combinator (~) support nahi hai");
            } else {
                nextIsChild = false;
            }
        }
        if (cx.parts.empty()) fail("selector me koi element nahi");
        return cx;
    }

    std::string text_;
};

SelectorList parseCss(const std::string& selector)
{
    if (trimAscii(selector).empty()) {
        throw DuskError("css selector khaali hai");
    }
    CssParser parser(selector);
    return parser.parseList();
}

// ------------------------------------------------------------
//  matching
// ------------------------------------------------------------

template <typename NodeT>
bool attrMatches(const NodeT& node, const AttrTest& test)
{
    std::string value;
    if (!getAttribute(node, test.name, value)) return false;
    switch (test.op) {
        case AttrTest::Present:
            return true;
        case AttrTest::Equals:
            return value == test.value;
        case AttrTest::Prefix:
            return value.size() >= test.value.size() &&
                   value.compare(0, test.value.size(), test.value) == 0;
        case AttrTest::Suffix:
            return value.size() >= test.value.size() &&
                   value.compare(value.size() - test.value.size(), test.value.size(), test.value) == 0;
        case AttrTest::Contains:
            return value.find(test.value) != std::string::npos;
        case AttrTest::Word: {
            std::istringstream in(value);
            std::string word;
            while (in >> word) {
                if (word == test.value) return true;
            }
            return false;
        }
    }
    return false;
}

// index 1-based; element An+B (k >= 0) se match karta hai ya nahi
bool nthMatches(long a, long b, long index)
{
    if (a == 0) return index == b;
    const long diff = index - b;
    if (a > 0) return diff >= 0 && diff % a == 0;
    return diff <= 0 && (-diff) % (-a) == 0;
}

template <typename NodeT>
std::vector<NodeT*> siblingsOf(NodeT& node, const std::vector<NodeT*>& ancestors)
{
    std::vector<NodeT*> siblings;
    if (!ancestors.empty()) {
        NodeT* parent = ancestors.back();
        for (auto& child : parent->children) siblings.push_back(&child);
    }
    if (siblings.empty()) siblings.push_back(&node);
    return siblings;
}

template <typename NodeT>
bool matchCompound(NodeT& node, const std::vector<NodeT*>& ancestors, const Compound& compound)
{
    if (!compound.tag.empty() && compound.tag != "*" && lowerAscii(node.tag) != compound.tag) {
        return false;
    }
    if (!compound.id.empty()) {
        std::string id;
        if (!getAttribute(node, "id", id) || id != compound.id) return false;
    }
    for (const std::string& cls : compound.classes) {
        if (!node.hasClass(cls)) return false;
    }
    for (const AttrTest& test : compound.attrs) {
        if (!attrMatches(node, test)) return false;
    }
    if (compound.pseudo != Compound::NoPseudo) {
        const std::vector<NodeT*> siblings = siblingsOf(node, ancestors);
        long index = -1;
        for (std::size_t i = 0; i < siblings.size(); ++i) {
            if (siblings[i] == &node) {
                index = static_cast<long>(i) + 1;
                break;
            }
        }
        if (index < 0) return false;
        const long total = static_cast<long>(siblings.size());
        switch (compound.pseudo) {
            case Compound::FirstChild:
                if (index != 1) return false;
                break;
            case Compound::LastChild:
                if (index != total) return false;
                break;
            case Compound::OnlyChild:
                if (index != 1 || total != 1) return false;
                break;
            case Compound::NthChild:
                if (!nthMatches(compound.nthA, compound.nthB, index)) return false;
                break;
            default:
                break;
        }
    }
    return true;
}

template <typename NodeT>
bool matchComplex(NodeT& node, const std::vector<NodeT*>& ancestors, const std::vector<Part>& parts,
                  std::size_t index)
{
    if (!matchCompound(node, ancestors, parts[index].compound)) return false;
    if (index == 0) return true;
    if (ancestors.empty()) return false;

    if (parts[index].childCombinator) {
        NodeT* parent = ancestors.back();
        const std::vector<NodeT*> up(ancestors.begin(), ancestors.end() - 1);
        return matchComplex(*parent, up, parts, index - 1);
    }
    // descendant: koi bhi ancestor match kare to chalega
    for (std::size_t i = ancestors.size(); i-- > 0;) {
        const std::vector<NodeT*> up(ancestors.begin(),
                                     ancestors.begin() + static_cast<std::ptrdiff_t>(i));
        if (matchComplex(*ancestors[i], up, parts, index - 1)) return true;
    }
    return false;
}

// ------------------------------------------------------------
//  tree walkers — har match ka poora chain (root se node tak) milta hai,
//  isliye visibility / nearest-form / click jaise kaam aasan ho jaate hain
// ------------------------------------------------------------

template <typename NodeT>
void walkCss(NodeT& node, std::vector<NodeT*>& ancestors, const SelectorList& list,
             std::vector<std::vector<NodeT*>>& out)
{
    for (const Complex& cx : list.items) {
        if (matchComplex(node, ancestors, cx.parts, cx.parts.size() - 1)) {
            std::vector<NodeT*> chain = ancestors;
            chain.push_back(&node);
            out.push_back(std::move(chain));
            break;   // comma list me ek hi baar count ho
        }
    }
    ancestors.push_back(&node);
    for (auto& child : node.children) walkCss(child, ancestors, list, out);
    ancestors.pop_back();
}

template <typename NodeT>
void walkLink(NodeT& node, std::vector<NodeT*>& ancestors, const std::string& want, bool partial,
              std::vector<std::vector<NodeT*>>& out)
{
    if (lowerAscii(node.tag) == "a") {
        const std::string text = collapseWhitespace(node.innerText());
        const std::string needle = collapseWhitespace(want);
        const bool hit = partial ? (text.find(needle) != std::string::npos) : (text == needle);
        if (hit) {
            std::vector<NodeT*> chain = ancestors;
            chain.push_back(&node);
            out.push_back(std::move(chain));
        }
    }
    ancestors.push_back(&node);
    for (auto& child : node.children) walkLink(child, ancestors, want, partial, out);
    ancestors.pop_back();
}

struct Query {
    enum Kind { Css, LinkText, PartialLinkText };
    Kind kind = Css;
    SelectorList list;
    std::string text;
};

template <typename NodeT>
std::vector<std::vector<NodeT*>> findAll(NodeT& doc, const Query& query)
{
    std::vector<std::vector<NodeT*>> out;
    std::vector<NodeT*> ancestors;
    ancestors.push_back(&doc);   // #document root bhi chain ka hissa rehta hai
    for (auto& child : doc.children) {
        if (query.kind == Query::Css) walkCss(child, ancestors, query.list, out);
        else walkLink(child, ancestors, query.text, query.kind == Query::PartialLinkText, out);
    }
    return out;
}

// Selector (agent 1 ka) -> hamara Query. xpath yahan nahi chalta.
Query queryFor(const Selector& selector)
{
    const std::string kind = selector.using_();
    const std::string value = selector.value();
    Query query;
    if (kind == "xpath") {
        throw DuskError("DomBrowser me xpath nahi chalta (sirf CSS subset chalta hai): " + value);
    }
    if (kind == "link text") {
        query.kind = Query::LinkText;
        query.text = value;
        return query;
    }
    if (kind == "partial link text") {
        query.kind = Query::PartialLinkText;
        query.text = value;
        return query;
    }
    if (kind == "css selector" || kind == "css" || kind == "any" || kind.empty()) {
        query.kind = Query::Css;
        query.list = parseCss(value);
        return query;
    }
    if (kind == "id") {
        query.kind = Query::Css;
        query.list = parseCss("#" + value);
        return query;
    }
    if (kind == "name") {
        query.kind = Query::Css;
        query.list = parseCss("[name=\"" + value + "\"]");
        return query;
    }
    if (kind == "class name") {
        query.kind = Query::Css;
        query.list = parseCss("." + value);
        return query;
    }
    if (kind == "tag name") {
        query.kind = Query::Css;
        query.list = parseCss(value);
        return query;
    }
    throw DuskError("DomBrowser me ye selector type support nahi hai: " + kind);
}

std::vector<std::vector<const HtmlNode*>> queryChains(const HtmlNode& doc, const Selector& selector)
{
    const Query query = queryFor(selector);
    return findAll(doc, query);
}

std::vector<std::vector<HtmlNode*>> queryChainsMutable(HtmlNode& doc, const Selector& selector)
{
    const Query query = queryFor(selector);
    return findAll(doc, query);
}

// ------------------------------------------------------------
//  value / visibility / hidden
// ------------------------------------------------------------

std::string optionValue(const HtmlNode& option)
{
    std::string value;
    if (getAttribute(option, "value", value)) return value;
    return trimAscii(option.innerText());
}

std::string nodeValue(const HtmlNode& node)
{
    const std::string tag = lowerAscii(node.tag);
    if (tag == "input") {
        std::string value;
        getAttribute(node, "value", value);
        return value;
    }
    if (tag == "textarea") return node.innerText();
    if (tag == "select") {
        std::vector<const HtmlNode*> options;
        collectTags(node, std::string("option"), options);
        for (const HtmlNode* option : options) {
            if (option->hasAttribute("selected")) return optionValue(*option);
        }
        return "";
    }
    if (tag == "option") return optionValue(node);
    std::string value;
    getAttribute(node, "value", value);
    return value;
}

bool nodeHidden(const HtmlNode& node)
{
    if (node.hasAttribute("hidden")) return true;
    const std::string style = compactLower(node.attribute("style"));
    if (style.find("display:none") != std::string::npos) return true;
    if (style.find("visibility:hidden") != std::string::npos) return true;
    if (lowerAscii(node.tag) == "input" && compactLower(node.attribute("type")) == "hidden") {
        return true;
    }
    return false;
}

bool chainVisible(const std::vector<const HtmlNode*>& chain)
{
    for (const HtmlNode* node : chain) {
        if (nodeHidden(*node)) return false;
    }
    return true;
}

// ------------------------------------------------------------
//  serialization (html()) + visible text
// ------------------------------------------------------------

bool isVoidTag(const std::string& tag)
{
    static const char* const kVoid[] = {"area", "base", "br",   "col",    "embed",  "hr",   "img",
                                        "input", "link", "meta", "param", "source", "track", "wbr"};
    for (const char* name : kVoid) {
        if (tag == name) return true;
    }
    return false;
}

void serializeInto(const HtmlNode& node, std::string& out)
{
    const std::string tag = lowerAscii(node.tag);
    if (tag == "#document" || tag.empty()) {
        out += Html::escape(node.text);
        for (const auto& child : node.children) serializeInto(child, out);
        return;
    }
    out += '<';
    out += tag;
    for (const auto& kv : node.attributes) {
        out += ' ';
        out += kv.first;
        out += "=\"";
        out += Html::escapeAttribute(kv.second);
        out += '"';
    }
    out += '>';
    if (isVoidTag(tag)) return;
    if (tag == "script" || tag == "style") out += node.text;
    else out += Html::escape(node.text);
    for (const auto& child : node.children) serializeInto(child, out);
    out += "</";
    out += tag;
    out += '>';
}

// "jaisa dikhta hai" wala text: script/style/head aur hidden elements chhod ke
void visibleTextInto(const HtmlNode& node, std::string& out)
{
    const std::string tag = lowerAscii(node.tag);
    if (tag == "script" || tag == "style" || tag == "noscript" || tag == "template" || tag == "head") {
        return;
    }
    if (tag != "#document" && nodeHidden(node)) return;
    out += node.text;
    out += ' ';
    for (const auto& child : node.children) visibleTextInto(child, out);
}

std::size_t countNodes(const HtmlNode& node)
{
    std::size_t total = 0;
    for (const auto& child : node.children) total += 1 + countNodes(child);
    return total;
}

// ------------------------------------------------------------
//  navigation helpers
// ------------------------------------------------------------

std::string resolveHref(const std::string& currentUrl, const std::string& href)
{
    const std::string h = stripFragment(href);
    if (h.empty()) return "";
    if (h[0] == '/') return h;
    if (h.rfind("http://", 0) == 0 || h.rfind("https://", 0) == 0) return h;
    const std::string base = stripQuery(currentUrl);
    const std::size_t slash = base.rfind('/');
    const std::string dir = (slash == std::string::npos) ? std::string("/") : base.substr(0, slash + 1);
    return dir + h;
}

// registry me page dhoondo: pehle exact URL, phir (query-less page ho to) path se
const std::string* findPage(const std::map<std::string, std::string>& pages, const std::string& url)
{
    auto it = pages.find(url);
    if (it != pages.end()) return &it->second;
    const std::string wantPath = stripQuery(url);
    for (const auto& kv : pages) {
        if (kv.first.find('?') != std::string::npos) continue;   // query wala page sirf exact match
        if (stripQuery(kv.first) == wantPath) return &kv.second;
    }
    return nullptr;
}

template <typename NodeT>
NodeT* nearestForm(std::vector<NodeT*>& chain)
{
    for (std::size_t i = chain.size(); i-- > 0;) {
        if (lowerAscii(chain[i]->tag) == "form") return chain[i];
    }
    return nullptr;
}

void collectFormPairs(const HtmlNode& node, std::vector<QueryString::Pair>& pairs)
{
    const std::string tag = lowerAscii(node.tag);
    if (tag == "input") {
        const std::string name = node.attribute("name");
        const std::string type = compactLower(node.attribute("type"));
        const bool skip = name.empty() || node.hasAttribute("disabled") || type == "submit" ||
                          type == "button" || type == "reset" || type == "image" || type == "file";
        if (!skip) {
            if (type == "checkbox" || type == "radio") {
                if (node.hasAttribute("checked")) pairs.emplace_back(name, node.attribute("value"));
            } else {
                pairs.emplace_back(name, node.attribute("value"));
            }
        }
    } else if (tag == "textarea") {
        const std::string name = node.attribute("name");
        if (!name.empty() && !node.hasAttribute("disabled")) {
            pairs.emplace_back(name, node.innerText());
        }
    } else if (tag == "select") {
        const std::string name = node.attribute("name");
        if (!name.empty() && !node.hasAttribute("disabled")) {
            std::vector<const HtmlNode*> options;
            collectTags(node, std::string("option"), options);
            for (const HtmlNode* option : options) {
                if (option->hasAttribute("selected")) {
                    pairs.emplace_back(name, optionValue(*option));
                    break;
                }
            }
        }
    }
    for (const auto& child : node.children) collectFormPairs(child, pairs);
}

// form ka action + query string -> jis URL par jana hai
std::string buildFormTarget(const HtmlNode& form, const std::string& currentUrl)
{
    const std::string action = form.attribute("action");
    const std::string target = action.empty() ? stripQuery(currentUrl) : resolveHref(currentUrl, action);
    std::vector<QueryString::Pair> pairs;
    collectFormPairs(form, pairs);
    const std::string query = QueryString::build(pairs);
    if (query.empty()) return target;
    return target + (target.find('?') == std::string::npos ? "?" : "&") + query;
}

// ------------------------------------------------------------
//  assertion fail ka message
// ------------------------------------------------------------

[[noreturn]] void assertionFailed(const std::string& name, const std::string& detail,
                                  const std::string& url)
{
    throw DuskError(name + " fail: " + detail + " (url: " + url + ")");
}

void collectSnapshot(const HtmlNode& node, DomSnapshot& snapshot)
{
    const std::string tag = lowerAscii(node.tag);
    if (tag != "#document" && !tag.empty()) {
        if (node.hasAttribute("id")) snapshot.ids.push_back(node.attribute("id"));
        if (tag == "a") {
            ++snapshot.links;
            if (node.hasAttribute("href")) snapshot.hrefs.push_back(node.attribute("href"));
        }
        if (tag == "form") ++snapshot.forms;
        if (tag == "input" || tag == "textarea" || tag == "select") {
            ++snapshot.inputs;
            snapshot.inputValues.push_back(node.attribute("name") + "=" + nodeValue(node));
        }
    }
    for (const auto& child : node.children) collectSnapshot(child, snapshot);
}

} // namespace

// ============================================================
//  DomSnapshot
// ============================================================

std::string DomSnapshot::describe() const
{
    std::ostringstream out;
    out << "DomSnapshot {\n";
    out << "  url: " << url << "\n";
    out << "  path: " << path << "\n";
    out << "  title: " << title << "\n";
    out << "  nodes: " << nodes << "  links: " << links << "  forms: " << forms
        << "  inputs: " << inputs << "\n";
    out << "  ids:";
    for (const std::string& id : ids) out << " #" << id;
    out << "\n  hrefs:";
    for (const std::string& href : hrefs) out << " " << href;
    out << "\n  inputs:";
    for (const std::string& input : inputValues) out << " " << input;
    out << "\n}";
    return out.str();
}

// ============================================================
//  DomBrowser — loading
// ============================================================

DomBrowser::DomBrowser()
{
    doc_.tag = "#document";
    url_ = "/";
}

DomBrowser& DomBrowser::load(const std::string& html, const std::string& url)
{
    source_ = html;
    doc_ = HtmlParser::parse(html);
    if (doc_.tag.empty()) doc_.tag = "#document";
    url_ = url.empty() ? std::string("/") : url;
    return *this;
}

DomBrowser& DomBrowser::loadFile(const std::string& path, const std::string& url)
{
    std::string html;
    try {
        html = FileSystem::readAll(path);
    } catch (const std::exception& e) {
        throw DuskError("loadFile fail: \"" + path + "\" padha nahi ja saka: " + e.what());
    }
    return load(html, url);
}

DomBrowser& DomBrowser::registerPage(const std::string& url, const std::string& html)
{
    if (url.empty()) throw DuskError("registerPage: URL khaali nahi ho sakta");
    pages_[url] = html;
    return *this;
}

DomBrowser& DomBrowser::visit(const std::string& url)
{
    const std::string target = stripFragment(url);
    if (target.empty()) throw DuskError("visit: URL khaali hai");
    const std::string* html = findPage(pages_, target);
    if (html == nullptr) {
        throw DuskError("visit: is URL ka page registered nahi hai: " + target +
                        " — pehle registerPage(url, html) karo");
    }
    return load(*html, target);
}

DomBrowser& DomBrowser::visitHtml(const std::string& html)
{
    return load(html, url_.empty() ? std::string("/") : url_);
}

// ============================================================
//  DomBrowser — queries
// ============================================================

std::size_t DomBrowser::count(const Selector& selector) const
{
    return queryChains(doc_, selector).size();
}

bool DomBrowser::exists(const Selector& selector) const
{
    return !queryChains(doc_, selector).empty();
}

std::string DomBrowser::text(const Selector& selector) const
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        throw DuskError("text: element nahi mila: " + selector.toString());
    }
    return trimAscii(chains.front().back()->innerText());
}

std::vector<std::string> DomBrowser::texts(const Selector& selector) const
{
    std::vector<std::string> out;
    for (const auto& chain : queryChains(doc_, selector)) {
        out.push_back(trimAscii(chain.back()->innerText()));
    }
    return out;
}

std::string DomBrowser::attribute(const Selector& selector, const std::string& name,
                                  const std::string& fallback) const
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        throw DuskError("attribute: element nahi mila: " + selector.toString());
    }
    std::string value;
    if (!getAttribute(*chains.front().back(), name, value)) return fallback;
    return value;
}

std::string DomBrowser::value(const Selector& selector) const
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        throw DuskError("value: element nahi mila: " + selector.toString());
    }
    return nodeValue(*chains.front().back());
}

bool DomBrowser::isVisible(const Selector& selector) const
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        throw DuskError("isVisible: element nahi mila: " + selector.toString());
    }
    return chainVisible(chains.front());
}

bool DomBrowser::isChecked(const Selector& selector) const
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        throw DuskError("isChecked: element nahi mila: " + selector.toString());
    }
    return chains.front().back()->hasAttribute("checked");
}

bool DomBrowser::isSelected(const Selector& selector, const std::string& value) const
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        throw DuskError("isSelected: element nahi mila: " + selector.toString());
    }
    const HtmlNode& node = *chains.front().back();
    if (lowerAscii(node.tag) == "option") {
        return optionValue(node) == value && node.hasAttribute("selected");
    }
    std::vector<const HtmlNode*> options;
    collectTags(node, std::string("option"), options);
    for (const HtmlNode* option : options) {
        if (optionValue(*option) == value) return option->hasAttribute("selected");
    }
    return false;
}

// ============================================================
//  DomBrowser — document
// ============================================================

std::string DomBrowser::html() const
{
    std::string out;
    serializeInto(doc_, out);
    return out;
}

const std::string& DomBrowser::source() const
{
    return source_;
}

std::string DomBrowser::title() const
{
    std::vector<const HtmlNode*> titles;
    collectTags(doc_, std::string("title"), titles);
    if (titles.empty()) return "";
    return trimAscii(titles.front()->innerText());
}

const std::string& DomBrowser::url() const
{
    return url_;
}

std::string DomBrowser::path() const
{
    return stripQuery(url_);
}

std::string DomBrowser::queryString() const
{
    const std::string clean = stripFragment(url_);
    const std::size_t q = clean.find('?');
    if (q == std::string::npos) return "";
    return clean.substr(q + 1);
}

std::string DomBrowser::query(const std::string& key, const std::string& fallback) const
{
    return QueryString::get(queryString(), key, fallback);
}

// ============================================================
//  DomBrowser — interaction
// ============================================================

DomBrowser& DomBrowser::fill(const Selector& selector, const std::string& value)
{
    const auto chains = queryChainsMutable(doc_, selector);
    if (chains.empty()) throw DuskError("fill: element nahi mila: " + selector.toString());
    HtmlNode& node = *chains.front().back();
    const std::string tag = lowerAscii(node.tag);
    if (tag == "input") {
        setAttribute(node, "value", value);
        return *this;
    }
    if (tag == "textarea") {
        node.text = value;
        return *this;
    }
    if (tag == "select") return select(selector, value);
    throw DuskError("fill: sirf input/textarea/select par chalta hai, mila <" + tag + ">: " +
                    selector.toString());
}

DomBrowser& DomBrowser::check(const Selector& selector)
{
    const auto chains = queryChainsMutable(doc_, selector);
    if (chains.empty()) throw DuskError("check: element nahi mila: " + selector.toString());
    HtmlNode& node = *chains.front().back();
    const std::string tag = lowerAscii(node.tag);
    const std::string type = compactLower(node.attribute("type"));
    if (tag != "input" || (type != "checkbox" && type != "radio")) {
        throw DuskError("check: sirf input[type=checkbox] ya input[type=radio] par chalta hai: " +
                        selector.toString());
    }
    if (type == "radio") {
        // ek group me ek hi radio checked rehta hai
        const std::string name = node.attribute("name");
        if (!name.empty()) {
            std::vector<HtmlNode*> inputs;
            collectTags(doc_, std::string("input"), inputs);
            for (HtmlNode* other : inputs) {
                if (other == &node) continue;
                if (compactLower(other->attribute("type")) == "radio" &&
                    other->attribute("name") == name) {
                    removeAttribute(*other, "checked");
                }
            }
        }
    }
    setAttribute(node, "checked", "checked");
    return *this;
}

DomBrowser& DomBrowser::uncheck(const Selector& selector)
{
    const auto chains = queryChainsMutable(doc_, selector);
    if (chains.empty()) throw DuskError("uncheck: element nahi mila: " + selector.toString());
    removeAttribute(*chains.front().back(), "checked");
    return *this;
}

DomBrowser& DomBrowser::select(const Selector& selector, const std::string& value)
{
    const auto chains = queryChainsMutable(doc_, selector);
    if (chains.empty()) throw DuskError("select: element nahi mila: " + selector.toString());
    HtmlNode& node = *chains.front().back();
    std::vector<HtmlNode*> options;
    if (lowerAscii(node.tag) == "option") options.push_back(&node);
    else collectTags(node, std::string("option"), options);
    if (options.empty()) {
        throw DuskError("select: element ke andar koi <option> nahi mila: " + selector.toString());
    }
    HtmlNode* target = nullptr;
    for (HtmlNode* option : options) {
        if (optionValue(*option) == value) {
            target = option;
            break;
        }
    }
    if (target == nullptr) {
        throw DuskError("select: option nahi mili (value=\"" + value + "\"): " + selector.toString());
    }
    for (HtmlNode* option : options) removeAttribute(*option, "selected");
    setAttribute(*target, "selected", "selected");
    return *this;
}

DomBrowser& DomBrowser::click(const Selector& selector)
{
    auto chains = queryChainsMutable(doc_, selector);
    if (chains.empty()) throw DuskError("click: element nahi mila: " + selector.toString());
    std::vector<HtmlNode*>& chain = chains.front();
    HtmlNode& node = *chain.back();
    const std::string tag = lowerAscii(node.tag);
    const std::string type = compactLower(node.attribute("type"));

    if (tag == "a" || tag == "area") {
        const std::string href = node.attribute("href");
        if (href.empty() || href[0] == '#') return *this;   // "#top" jaisa anchor -> kahin nahi jaate
        const std::string target = resolveHref(url_, href);
        if (findPage(pages_, target) == nullptr) {
            throw DuskError("click: link ka target registered nahi hai: " + target +
                            " — registerPage() karo");
        }
        return visit(target);
    }
    if (tag == "input" && type == "checkbox") {
        if (node.hasAttribute("checked")) removeAttribute(node, "checked");
        else setAttribute(node, "checked", "checked");
        return *this;
    }
    if (tag == "input" && type == "radio") return check(selector);
    if (tag == "button" || (tag == "input" && (type == "submit" || type == "image" || type == "button"))) {
        HtmlNode* form = nearestForm(chain);
        if (form == nullptr) {
            throw DuskError("click: ye button kisi <form> ke andar nahi hai: " + selector.toString());
        }
        const std::string target = buildFormTarget(*form, url_);
        if (findPage(pages_, target) == nullptr) {
            throw DuskError("click: form ka action registered nahi hai: " + target +
                            " — registerPage() karo");
        }
        return visit(target);
    }
    throw DuskError("click: is element par click ka koi action nahi (a[href], button/input[submit], "
                    "checkbox/radio hi chalte hain): <" + tag + ">");
}

DomBrowser& DomBrowser::submit(const Selector& selector)
{
    auto chains = queryChainsMutable(doc_, selector);
    if (chains.empty()) throw DuskError("submit: element nahi mila: " + selector.toString());
    std::vector<HtmlNode*>& chain = chains.front();
    HtmlNode* form = nearestForm(chain);
    if (form == nullptr) {
        throw DuskError("submit: diya hua element kisi <form> ke andar nahi hai: " + selector.toString());
    }
    const std::string target = buildFormTarget(*form, url_);
    if (findPage(pages_, target) == nullptr) {
        throw DuskError("submit: form ka action registered nahi hai: " + target +
                        " — registerPage() karo");
    }
    return visit(target);
}

// ============================================================
//  DomBrowser — assertions
// ============================================================

DomBrowser& DomBrowser::assertSee(const std::string& text)
{
    if (html().find(text) == std::string::npos) {
        assertionFailed("assertSee", "\"" + text + "\" html me nahi mila", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertDontSee(const std::string& text)
{
    if (html().find(text) != std::string::npos) {
        assertionFailed("assertDontSee", "\"" + text + "\" html me mil gaya (nahi hona chahiye tha)", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertSeeText(const std::string& text)
{
    std::string visible;
    visibleTextInto(doc_, visible);
    const std::string haystack = collapseWhitespace(visible);
    const std::string needle = collapseWhitespace(text);
    if (haystack.find(needle) == std::string::npos) {
        assertionFailed("assertSeeText", "text \"" + text + "\" page par dikhta nahi", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertDontSeeText(const std::string& text)
{
    std::string visible;
    visibleTextInto(doc_, visible);
    const std::string haystack = collapseWhitespace(visible);
    const std::string needle = collapseWhitespace(text);
    if (haystack.find(needle) != std::string::npos) {
        assertionFailed("assertDontSeeText", "text \"" + text + "\" page par dikh raha hai", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertSeeInOrder(const std::vector<std::string>& texts)
{
    std::string visible;
    visibleTextInto(doc_, visible);
    const std::string haystack = collapseWhitespace(visible);
    std::size_t pos = 0;
    for (const std::string& text : texts) {
        const std::string needle = collapseWhitespace(text);
        const std::size_t found = haystack.find(needle, pos);
        if (found == std::string::npos) {
            assertionFailed("assertSeeInOrder",
                            "\"" + text + "\" is order me nahi mila (index " +
                                std::to_string(pos) + " ke baad dhoonda)",
                            url_);
        }
        pos = found + needle.size();
    }
    return *this;
}

DomBrowser& DomBrowser::assertTitle(const std::string& title)
{
    const std::string actual = this->title();
    if (actual != title) {
        assertionFailed("assertTitle", "title \"" + actual + "\" hai, \"" + title + "\" chahiye", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertTitleContains(const std::string& part)
{
    const std::string actual = title();
    if (actual.find(part) == std::string::npos) {
        assertionFailed("assertTitleContains", "title \"" + actual + "\" me \"" + part + "\" nahi hai",
                        url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertPathIs(const std::string& path)
{
    const std::string actual = this->path();
    if (actual != path) {
        assertionFailed("assertPathIs", "path \"" + actual + "\" hai, \"" + path + "\" chahiye", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertPathBeginsWith(const std::string& prefix)
{
    const std::string actual = path();
    if (actual.compare(0, prefix.size(), prefix) != 0 || actual.size() < prefix.size()) {
        assertionFailed("assertPathBeginsWith",
                        "path \"" + actual + "\" \"" + prefix + "\" se shuru nahi hota", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertQueryStringHas(const std::string& key, const std::string& value)
{
    const std::string query = queryString();
    if (!QueryString::has(query, key)) {
        assertionFailed("assertQueryStringHas",
                        "query string me \"" + key + "\" nahi hai (query: \"" + query + "\")", url_);
    }
    if (!value.empty()) {
        const std::string actual = QueryString::get(query, key);
        if (actual != value) {
            assertionFailed("assertQueryStringHas",
                            "\"" + key + "\" ki value \"" + actual + "\" hai, \"" + value + "\" chahiye",
                            url_);
        }
    }
    return *this;
}

DomBrowser& DomBrowser::assertVisible(const Selector& selector)
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        assertionFailed("assertVisible", "element mila hi nahi: " + selector.toString(), url_);
    }
    if (!chainVisible(chains.front())) {
        assertionFailed("assertVisible",
                        "element visible nahi hai (hidden / display:none / type=hidden): " +
                            selector.toString(),
                        url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertMissing(const Selector& selector)
{
    if (!queryChains(doc_, selector).empty()) {
        assertionFailed("assertMissing", "element mil gaya (nahi hona chahiye tha): " + selector.toString(),
                        url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertPresent(const Selector& selector)
{
    if (queryChains(doc_, selector).empty()) {
        assertionFailed("assertPresent", "element nahi mila: " + selector.toString(), url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertChecked(const Selector& selector)
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        assertionFailed("assertChecked", "element nahi mila: " + selector.toString(), url_);
    }
    if (!chains.front().back()->hasAttribute("checked")) {
        assertionFailed("assertChecked", "element checked nahi hai: " + selector.toString(), url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertNotChecked(const Selector& selector)
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        assertionFailed("assertNotChecked", "element nahi mila: " + selector.toString(), url_);
    }
    if (chains.front().back()->hasAttribute("checked")) {
        assertionFailed("assertNotChecked", "element checked hai (nahi hona chahiye tha): " +
                                                selector.toString(),
                        url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertSelected(const Selector& selector, const std::string& value)
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        assertionFailed("assertSelected", "element nahi mila: " + selector.toString(), url_);
    }
    const HtmlNode& node = *chains.front().back();
    bool found = false;
    bool selected = false;
    if (lowerAscii(node.tag) == "option") {
        found = optionValue(node) == value;
        selected = found && node.hasAttribute("selected");
    } else {
        std::vector<const HtmlNode*> options;
        collectTags(node, std::string("option"), options);
        for (const HtmlNode* option : options) {
            if (optionValue(*option) == value) {
                found = true;
                selected = option->hasAttribute("selected");
                break;
            }
        }
    }
    if (!found) {
        assertionFailed("assertSelected", "option \"" + value + "\" hi nahi mili: " + selector.toString(),
                        url_);
    }
    if (!selected) {
        assertionFailed("assertSelected", "option \"" + value + "\" selected nahi hai: " +
                                              selector.toString(),
                        url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertInputValue(const Selector& selector, const std::string& value)
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        assertionFailed("assertInputValue", "element nahi mila: " + selector.toString(), url_);
    }
    const std::string actual = nodeValue(*chains.front().back());
    if (actual != value) {
        assertionFailed("assertInputValue", "value \"" + actual + "\" hai, \"" + value + "\" chahiye: " +
                                                selector.toString(),
                        url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertAttribute(const Selector& selector, const std::string& name,
                                        const std::string& value)
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        assertionFailed("assertAttribute", "element nahi mila: " + selector.toString(), url_);
    }
    std::string actual;
    if (!getAttribute(*chains.front().back(), name, actual)) {
        assertionFailed("assertAttribute", "element par \"" + name + "\" attribute hi nahi hai: " +
                                               selector.toString(),
                        url_);
    }
    if (actual != value) {
        assertionFailed("assertAttribute", name + "=\"" + actual + "\" hai, \"" + value +
                                               "\" chahiye: " + selector.toString(),
                        url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertHasClass(const Selector& selector, const std::string& className)
{
    const auto chains = queryChains(doc_, selector);
    if (chains.empty()) {
        assertionFailed("assertHasClass", "element nahi mila: " + selector.toString(), url_);
    }
    const HtmlNode& node = *chains.front().back();
    if (!node.hasClass(className)) {
        assertionFailed("assertHasClass", "class \"" + className + "\" nahi hai (class=\"" +
                                              node.attribute("class") + "\"): " + selector.toString(),
                        url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertSourceHas(const std::string& text)
{
    if (source_.find(text) == std::string::npos) {
        assertionFailed("assertSourceHas", "\"" + text + "\" page source me nahi mila", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertSourceMissing(const std::string& text)
{
    if (source_.find(text) != std::string::npos) {
        assertionFailed("assertSourceMissing", "\"" + text + "\" page source me mil gaya", url_);
    }
    return *this;
}

DomBrowser& DomBrowser::assertCount(const Selector& selector, std::size_t expected)
{
    const std::size_t actual = queryChains(doc_, selector).size();
    if (actual != expected) {
        assertionFailed("assertCount", "element " + std::to_string(actual) + " mile, " +
                                           std::to_string(expected) + " chahiye: " + selector.toString(),
                        url_);
    }
    return *this;
}

// ============================================================
//  DomBrowser — debugging
// ============================================================

DomSnapshot DomBrowser::snapshot() const
{
    DomSnapshot snapshot;
    snapshot.url = url_;
    snapshot.path = path();
    snapshot.title = title();
    snapshot.nodes = countNodes(doc_);
    collectSnapshot(doc_, snapshot);
    return snapshot;
}

std::string DomBrowser::describe() const
{
    return snapshot().describe();
}

} // namespace Dusk
} // namespace nova
