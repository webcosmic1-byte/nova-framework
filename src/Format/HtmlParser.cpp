// ============================================================
//  nova::HtmlParser — implementation (lenient HTML + CSS-like selector)
// ============================================================

#include <nova/Format/HtmlParser.hpp>

#include <cctype>

namespace nova {

namespace {

std::string decodeEntities(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '&') {
            out += text[i];
            continue;
        }
        const std::size_t semi = text.find(';', i + 1);
        if (semi == std::string_view::npos || semi - i > 12) {
            out += text[i];
            continue;
        }
        const std::string_view body = text.substr(i + 1, semi - i - 1);
        bool ok = true;
        if (body == "amp") out += '&';
        else if (body == "lt") out += '<';
        else if (body == "gt") out += '>';
        else if (body == "quot") out += '"';
        else if (body == "apos") out += '\'';
        else if (body == "nbsp") out += ' ';
        else if (!body.empty() && body[0] == '#') {
            // std::stoul trailing junk ("&#x41zzz;") aur leading space/sign chupchap leta tha
            unsigned long cp = 0;
            const bool hex = body.size() > 2 && (body[1] == 'x' || body[1] == 'X');
            const std::string_view digits = hex ? body.substr(2) : body.substr(1);
            ok = !digits.empty();
            for (char ch : digits) {
                if (!ok) break;
                int d = -1;
                if (ch >= '0' && ch <= '9') d = ch - '0';
                else if (hex && ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
                else if (hex && ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
                if (d < 0) { ok = false; break; }
                cp = cp * static_cast<unsigned long>(hex ? 16 : 10) + static_cast<unsigned long>(d);
                if (cp > 0x10FFFFul) { ok = false; break; }
            }
            if (ok) {
                // NUL aur surrogates invalid hain -> U+FFFD (Html.cpp jaisa hi policy)
                if (cp == 0 || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
                if (cp < 0x80) out += static_cast<char>(cp);
                else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
                else if (cp < 0x10000) { out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
                else { out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
            } else ok = false;
        } else ok = false;

        if (!ok) { out += text[i]; continue; }
        i = semi;
    }
    return out;
}

bool isVoidTag(const std::string& tag)
{
    static const char* kVoid[] = {"area", "base", "br", "col", "embed", "hr", "img", "input",
                                  "link", "meta", "param", "source", "track", "wbr"};
    for (const char* v : kVoid) {
        if (tag == v) return true;
    }
    return false;
}

bool isRawTextTag(const std::string& tag) { return tag == "script" || tag == "style"; }

// <p> ke andar naya <p>, <li> ke andar naya <li> etc. — HTML jaisa auto close
bool autoCloses(const std::string& openTag, const std::string& parentTag)
{
    // same tag wala case: p/li/option/dt/dd/td/th/tr apna hi tag dekhte hi band ho jate hain
    // (pehle openTag == parentTag par early return tha, isliye niche wale td/th/tr rules
    //  kabhi chalte hi nahi the: <td>a<td>b nested ho jata tha)
    if (openTag == parentTag) {
        return openTag == "p" || openTag == "li" || openTag == "option" || openTag == "dt" ||
               openTag == "dd" || openTag == "td" || openTag == "th" || openTag == "tr";
    }
    if (parentTag == "p" && (openTag == "div" || openTag == "p" || openTag == "h1" || openTag == "ul" ||
                             openTag == "ol" || openTag == "table" || openTag == "section")) {
        return true;
    }
    if ((parentTag == "td" || parentTag == "th") && (openTag == "td" || openTag == "th" || openTag == "tr")) return true;
    if (parentTag == "tr" && (openTag == "tr" || openTag == "tbody" || openTag == "table")) return true;
    if (parentTag == "option" && openTag == "option") return true;
    return false;
}

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

class Parser {
public:
    explicit Parser(std::string_view html) : text_(html) {}

    HtmlNode parse()
    {
        HtmlNode root;
        root.tag = "#document";

        std::vector<HtmlNode*> stack;
        stack.push_back(&root);

        while (pos_ < text_.size()) {
            if (text_[pos_] == '<') {
                if (startsWith("<!--")) {
                    const std::size_t end = text_.find("-->", pos_ + 4);
                    pos_ = (end == std::string_view::npos) ? text_.size() : end + 3;
                    continue;
                }
                if (startsWith("<!") || startsWith("<?")) {
                    const std::size_t end = text_.find('>', pos_);
                    pos_ = (end == std::string_view::npos) ? text_.size() : end + 1;
                    continue;
                }
                if (startsWith("</")) {
                    pos_ += 2;
                    const std::string name = lower(readName());
                    skipTo('>');
                    if (pos_ < text_.size()) ++pos_;

                    // stack me jahan tak ye tag mile wahan tak pop karo
                    for (std::size_t i = stack.size(); i-- > 1;) {
                        if (stack[i]->tag == name) {
                            stack.resize(i);
                            break;
                        }
                    }
                    continue;
                }

                // opening tag
                ++pos_;
                const std::string name = lower(readName());
                if (name.empty()) {
                    // galat '<' — text ki tarah le lo
                    stack.back()->text += '<';
                    continue;
                }

                HtmlNode node;
                node.tag = name;
                bool selfClosing = false;

                // attributes
                while (pos_ < text_.size()) {
                    while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_]))) ++pos_;
                    if (pos_ >= text_.size()) break;
                    if (text_[pos_] == '>') { ++pos_; break; }
                    if (text_[pos_] == '/') { selfClosing = true; ++pos_; continue; }

                    const std::size_t nameStart = pos_;
                    while (pos_ < text_.size() && !std::isspace(static_cast<unsigned char>(text_[pos_])) &&
                           text_[pos_] != '=' && text_[pos_] != '>' && text_[pos_] != '/') ++pos_;
                    const std::string attrName = lower(text_.substr(nameStart, pos_ - nameStart));
                    if (attrName.empty()) { ++pos_; continue; }

                    std::string attrValue;
                    std::size_t save = pos_;
                    while (save < text_.size() && std::isspace(static_cast<unsigned char>(text_[save]))) ++save;
                    if (save < text_.size() && text_[save] == '=') {
                        pos_ = save + 1;
                        while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_]))) ++pos_;
                        if (pos_ < text_.size() && (text_[pos_] == '"' || text_[pos_] == '\'')) {
                            const char quote = text_[pos_++];
                            const std::size_t end = text_.find(quote, pos_);
                            const std::size_t stop = (end == std::string_view::npos) ? text_.size() : end;
                            attrValue = decodeEntities(text_.substr(pos_, stop - pos_));
                            pos_ = (end == std::string_view::npos) ? text_.size() : end + 1;
                        } else {
                            const std::size_t vStart = pos_;
                            while (pos_ < text_.size() && !std::isspace(static_cast<unsigned char>(text_[pos_])) &&
                                   text_[pos_] != '>') ++pos_;
                            attrValue = decodeEntities(text_.substr(vStart, pos_ - vStart));
                        }
                    }
                    node.attributes.emplace_back(attrName, attrValue);
                }

                // auto close (p, li, td...): jo parent implied-end-tag se band hota hai use pop karo
                while (stack.size() > 1 && autoCloses(name, stack.back()->tag)) {
                    stack.pop_back();
                }

                HtmlNode* parent = stack.back();
                parent->children.push_back(std::move(node));
                HtmlNode* placed = &parent->children.back();

                if (selfClosing || isVoidTag(name)) continue;

                if (isRawTextTag(name)) {
                    // </script> / </style> tak sab text (closing tag ke bina)
                    const std::string closeTag = "</" + name;
                    const std::size_t found = text_.find(closeTag, pos_);
                    if (found == std::string_view::npos) {
                        placed->text = std::string(text_.substr(pos_));
                        pos_ = text_.size();
                        continue;
                    }
                    placed->text = std::string(text_.substr(pos_, found - pos_));
                    const std::size_t gt = text_.find('>', found);
                    pos_ = (gt == std::string_view::npos) ? text_.size() : gt + 1;
                    continue;
                }

                // nesting cap — "<div>" x 100k jaise untrusted HTML se 100k gehra
                // tree ban jata tha aur innerText()/collectMatches() recursion
                // stack overflow kar deti thi (Xml.cpp bhi depth 256 par rokta hai).
                // cap ke aage ke elements flatten ho jate hain (text waisa hi milta hai).
                if (stack.size() < kMaxNesting) stack.push_back(placed);
                continue;
            }

            // text
            const std::size_t start = pos_;
            while (pos_ < text_.size() && text_[pos_] != '<') ++pos_;
            stack.back()->text += decodeEntities(text_.substr(start, pos_ - start));
        }

        return root;
    }

private:
    // tree ki max depth — isse gehra nesting flat siblings ban jati hai
    static const std::size_t kMaxNesting = 256;

    std::string_view text_;
    std::size_t pos_ = 0;

    bool startsWith(std::string_view s) const { return text_.compare(pos_, s.size(), s) == 0; }

    std::string readName()
    {
        const std::size_t start = pos_;
        while (pos_ < text_.size()) {
            const char ch = text_[pos_];
            if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_' || ch == ':' || ch == '.') ++pos_;
            else break;
        }
        return std::string(text_.substr(start, pos_ - start));
    }

    void skipTo(char ch)
    {
        const std::size_t end = text_.find(ch, pos_);
        pos_ = (end == std::string_view::npos) ? text_.size() : end;
    }
};

// ---- selector ----

struct SimpleSelector {
    std::string tag;   // "" ya "*" = koi bhi
    std::string id;
    std::vector<std::string> classes;

    // hasValue false = sirf attribute ka hona chahiye; true = value bhi match ho
    // (pehle "value empty" ka matlab "kuch bhi chalega" tha, isliye [attr=""] bhi
    //  har us element se match kar jata tha jisme attr hai — galat)
    struct AttrSel {
        std::string name;
        std::string value;
        bool hasValue = false;
    };
    std::vector<AttrSel> attrs;
};

struct Part {
    SimpleSelector simple;
    bool childCombinator = false;   // true = ye pichhle part ka direct child
};

std::vector<Part> parseSelector(const std::string& selector)
{
    std::vector<Part> parts;
    std::string token;
    bool nextIsChild = false;
    char quote = '\0';   // selector ke andar khula hua quote (attribute value ke liye)

    auto flush = [&] {
        if (token.empty()) return;
        Part part;
        part.childCombinator = nextIsChild;
        nextIsChild = false;

        std::size_t i = 0;
        // tag
        std::size_t start = i;
        while (i < token.size() && token[i] != '#' && token[i] != '.' && token[i] != '[') ++i;
        part.simple.tag = token.substr(start, i - start);

        while (i < token.size()) {
            if (token[i] == '#') {
                ++i;
                start = i;
                while (i < token.size() && token[i] != '#' && token[i] != '.' && token[i] != '[') ++i;
                part.simple.id = token.substr(start, i - start);
            } else if (token[i] == '.') {
                ++i;
                start = i;
                while (i < token.size() && token[i] != '#' && token[i] != '.' && token[i] != '[') ++i;
                part.simple.classes.push_back(token.substr(start, i - start));
            } else if (token[i] == '[') {
                ++i;
                const std::size_t close = token.find(']', i);
                const std::string inside = token.substr(i, (close == std::string::npos ? token.size() : close) - i);
                i = (close == std::string::npos) ? token.size() : close + 1;

                const std::size_t eq = inside.find('=');
                if (eq == std::string::npos) {
                    part.simple.attrs.push_back(SimpleSelector::AttrSel{inside, "", false});
                } else {
                    std::string value = inside.substr(eq + 1);
                    if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front()) {
                        value = value.substr(1, value.size() - 2);
                    }
                    part.simple.attrs.push_back(SimpleSelector::AttrSel{inside.substr(0, eq), value, true});
                }
            } else {
                ++i;
            }
        }
        parts.push_back(part);
        token.clear();
    };

    for (std::size_t i = 0; i < selector.size(); ++i) {
        const char ch = selector[i];
        // quoted attribute value ke andar ka space token nahi todta
        // (pehle a[title="hello world"] teen token me toot jata tha -> kuch match nahi)
        if (quote != '\0') {
            if (ch == quote) quote = '\0';
            token += ch;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            token += ch;
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(ch))) {
            flush();
            continue;
        }
        if (ch == '>') {
            flush();
            nextIsChild = true;
            continue;
        }
        token += ch;
    }
    flush();
    return parts;
}

bool matchesSimple(const HtmlNode& node, const SimpleSelector& sel)
{
    if (!sel.tag.empty() && sel.tag != "*" && node.tag != sel.tag) return false;
    if (!sel.id.empty() && node.attribute("id") != sel.id) return false;
    for (const auto& cls : sel.classes) {
        if (!node.hasClass(cls)) return false;
    }
    for (const auto& attr : sel.attrs) {
        if (!node.hasAttribute(attr.name)) return false;
        if (attr.hasValue && node.attribute(attr.name) != attr.value) return false;
    }
    return true;
}

bool matchesChain(const HtmlNode& node, const std::vector<const HtmlNode*>& ancestors, const std::vector<Part>& parts)
{
    if (parts.empty()) return false;
    if (!matchesSimple(node, parts.back().simple)) return false;

    std::size_t partIndex = parts.size() - 1;
    std::size_t ancestorIndex = ancestors.size() - 1;

    while (partIndex > 0) {
        const bool childCombinator = parts[partIndex].childCombinator;
        --partIndex;

        bool matched = false;
        if (childCombinator) {
            if (ancestorIndex < ancestors.size() && matchesSimple(*ancestors[ancestorIndex], parts[partIndex].simple)) {
                matched = true;
                --ancestorIndex;
            }
        } else {
            while (ancestorIndex < ancestors.size()) {
                if (matchesSimple(*ancestors[ancestorIndex], parts[partIndex].simple)) {
                    matched = true;
                    --ancestorIndex;
                    break;
                }
                --ancestorIndex;
            }
        }
        if (!matched) return false;
    }
    return true;
}

void collectMatches(const HtmlNode& node, std::vector<const HtmlNode*>& ancestors, const std::vector<Part>& parts,
                    std::vector<const HtmlNode*>& out)
{
    if (node.tag != "#document" && matchesChain(node, ancestors, parts)) out.push_back(&node);

    ancestors.push_back(&node);
    for (const auto& child : node.children) collectMatches(child, ancestors, parts, out);
    ancestors.pop_back();
}

} // namespace

// ---- HtmlNode ----

bool HtmlNode::hasAttribute(std::string_view key) const
{
    for (const auto& a : attributes) {
        if (a.first == key) return true;
    }
    return false;
}

std::string HtmlNode::attribute(std::string_view key, const std::string& fallback) const
{
    for (const auto& a : attributes) {
        if (a.first == key) return a.second;
    }
    return fallback;
}

bool HtmlNode::hasClass(std::string_view className) const
{
    const std::string classes = attribute("class");
    std::size_t pos = 0;
    // class list me sirf ' ' nahi, tab/newline jaise whitespace bhi ho sakte hain
    // (pehle "a\tb" me "b" kabhi match nahi karta tha)
    while (pos <= classes.size()) {
        while (pos < classes.size() && std::isspace(static_cast<unsigned char>(classes[pos]))) ++pos;
        std::size_t end = pos;
        while (end < classes.size() && !std::isspace(static_cast<unsigned char>(classes[end]))) ++end;
        if (end - pos == className.size() && classes.compare(pos, end - pos, className) == 0) return true;
        pos = end + 1;
    }
    return false;
}

std::vector<HtmlNode> HtmlNode::childrenNamed(std::string_view childTag) const
{
    std::vector<HtmlNode> out;
    for (const auto& child : children) {
        if (child.tag == childTag) out.push_back(child);
    }
    return out;
}

std::string HtmlNode::innerText() const
{
    std::string out = text;
    for (const auto& child : children) out += child.innerText();
    return out;
}

// ---- HtmlParser ----

HtmlNode HtmlParser::parse(std::string_view html)
{
    Parser parser(html);
    return parser.parse();
}

std::vector<HtmlNode> HtmlParser::query(const HtmlNode& root, std::string_view selector)
{
    std::vector<HtmlNode> out;

    // comma se alag-alag selectors
    std::size_t start = 0;
    const std::string text(selector);
    while (start <= text.size()) {
        std::size_t comma = text.find(',', start);
        if (comma == std::string::npos) comma = text.size();
        const std::string one = text.substr(start, comma - start);
        start = comma + 1;

        const std::vector<Part> parts = parseSelector(one);
        if (parts.empty()) continue;

        std::vector<const HtmlNode*> ancestors;
        std::vector<const HtmlNode*> matched;
        collectMatches(root, ancestors, parts, matched);
        for (const HtmlNode* node : matched) out.push_back(*node);
    }
    return out;
}

HtmlNode HtmlParser::queryFirst(const HtmlNode& root, std::string_view selector)
{
    const std::vector<HtmlNode> all = query(root, selector);
    if (all.empty()) return HtmlNode{};
    return all.front();
}

} // namespace nova
