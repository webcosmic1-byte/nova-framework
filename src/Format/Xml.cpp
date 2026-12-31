// ============================================================
//  nova::Xml — implementation
// ============================================================

#include <nova/Format/Xml.hpp>
#include <nova/Format/FormatError.hpp>

#include <cctype>
#include <functional>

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
        else if (body.size() > 1 && body[0] == '#') {
            // std::stoul trailing junk ("&#x41zzz;") aur leading space/sign chupchap leta tha
            // -> hand-rolled digit loop, poora body hi valid digits hona chahiye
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
                if (cp > 0x10FFFFul) { ok = false; break; }   // bahut bada -> as-is chhodo
            }
            if (ok) {
                // NUL aur surrogates invalid hain -> U+FFFD (Html.cpp jaisa hi policy)
                if (cp == 0 || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
                if (cp < 0x80) out += static_cast<char>(cp);
                else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
                else if (cp < 0x10000) { out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
                else { out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }

        if (!ok) {
            out += text[i];
            continue;
        }
        i = semi;
    }
    return out;
}

std::string escapeXml(std::string_view text, bool attribute)
{
    std::string out;
    out.reserve(text.size());
    for (char ch : text) {
        switch (ch) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += attribute ? "&quot;" : "\""; break;
        default: out += ch; break;
        }
    }
    return out;
}

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    XmlNode parse()
    {
        // UTF-8 BOM wali file bhi valid hai — sirf shuru me ek baar skip karo
        // (skipMisc() do baar chalta hai, wahan rakhne se position wapas chali jati thi)
        if (text_.size() >= 3 && static_cast<unsigned char>(text_[0]) == 0xEF &&
            static_cast<unsigned char>(text_[1]) == 0xBB && static_cast<unsigned char>(text_[2]) == 0xBF) {
            pos_ = 3;
        }
        skipMisc();
        if (eof() || peek() != '<') throw FormatError("Xml::parse: root element nahi mila");
        XmlNode root = parseElement();
        skipMisc();
        if (!eof()) throw FormatError("Xml::parse: root element ke baad faltu text");
        return root;
    }

private:
    static constexpr int kMaxDepth = 256;
    std::string_view text_;
    std::size_t pos_ = 0;

    bool eof() const { return pos_ >= text_.size(); }
    char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }
    bool startsWith(std::string_view s) const { return text_.compare(pos_, s.size(), s) == 0; }

    void skipWhitespace()
    {
        while (!eof() && std::isspace(static_cast<unsigned char>(peek()))) ++pos_;
    }

    // comments, <?...?>, <!DOCTYPE ...>
    void skipMisc()
    {
        for (;;) {
            skipWhitespace();
            if (startsWith("<!--")) {
                const std::size_t end = text_.find("-->", pos_ + 4);
                if (end == std::string_view::npos) throw FormatError("Xml::parse: comment band nahi hua");
                pos_ = end + 3;
                continue;
            }
            if (startsWith("<?")) {
                const std::size_t end = text_.find("?>", pos_ + 2);
                if (end == std::string_view::npos) throw FormatError("Xml::parse: processing instruction band nahi hua");
                pos_ = end + 2;
                continue;
            }
            if (startsWith("<!DOCTYPE") || startsWith("<!doctype")) {
                // pehla '>' dhoondhna galat tha — internal subset (<!ENTITY ...>) ka '>' bhi
                // wahi mil jata tha aur DOCTYPE adhura kat jata tha. Bracket depth aur
                // quotes ka dhyan rakho.
                std::size_t p = pos_;
                int brackets = 0;
                char quote = '\0';
                bool closed = false;
                while (p < text_.size()) {
                    const char ch = text_[p];
                    if (quote != '\0') {
                        if (ch == quote) quote = '\0';
                        ++p;
                        continue;
                    }
                    if (ch == '"' || ch == '\'') {
                        quote = ch;
                        ++p;
                        continue;
                    }
                    if (ch == '[') {
                        ++brackets;
                        ++p;
                        continue;
                    }
                    if (ch == ']') {
                        if (brackets > 0) --brackets;
                        ++p;
                        continue;
                    }
                    if (ch == '>' && brackets == 0) {
                        pos_ = p + 1;
                        closed = true;
                        break;
                    }
                    ++p;
                }
                if (!closed) throw FormatError("Xml::parse: DOCTYPE band nahi hua");
                continue;
            }
            break;
        }
    }

    std::string readName()
    {
        const std::size_t start = pos_;
        while (!eof()) {
            const char ch = peek();
            if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-' || ch == ':' || ch == '.') {
                ++pos_;
            } else {
                break;
            }
        }
        if (pos_ == start) throw FormatError("Xml::parse: tag ka naam nahi mila");
        return std::string(text_.substr(start, pos_ - start));
    }

    XmlNode parseElement(int depth = 0)
    {
        // har level ek stack frame hai — 20k nested tags stack overflow (SIGSEGV) kar dete the
        if (depth > kMaxDepth) throw FormatError("Xml::parse: nesting bahut gehri hai");
        if (peek() != '<') throw FormatError("Xml::parse: '<' expected");
        ++pos_;

        XmlNode node;
        node.name = readName();

        // attributes
        for (;;) {
            skipWhitespace();
            if (eof()) throw FormatError("Xml::parse: tag band nahi hua: <" + node.name + ">");
            if (startsWith("/>")) {
                pos_ += 2;
                return node;
            }
            if (peek() == '>') {
                ++pos_;
                break;
            }
            const std::string attrName = readName();
            skipWhitespace();
            if (peek() != '=') throw FormatError("Xml::parse: attribute me '=' chahiye: " + attrName);
            ++pos_;
            skipWhitespace();
            const char quote = peek();
            if (quote != '"' && quote != '\'') throw FormatError("Xml::parse: attribute value quote me honi chahiye");
            ++pos_;
            const std::size_t start = pos_;
            const std::size_t end = text_.find(quote, pos_);
            if (end == std::string_view::npos) throw FormatError("Xml::parse: attribute value band nahi hui");
            node.attributes.emplace_back(attrName, decodeEntities(text_.substr(start, end - start)));
            pos_ = end + 1;
        }

        // children + text
        for (;;) {
            if (eof()) throw FormatError("Xml::parse: closing tag nahi mila: </" + node.name + ">");

            if (startsWith("</")) {
                pos_ += 2;
                const std::string closeName = readName();
                skipWhitespace();
                if (peek() != '>') throw FormatError("Xml::parse: closing tag me '>' chahiye");
                ++pos_;
                if (closeName != node.name) {
                    throw FormatError("Xml::parse: closing tag mismatch: <" + node.name + "> vs </" + closeName + ">");
                }
                return node;
            }

            if (startsWith("<!--")) {
                const std::size_t end = text_.find("-->", pos_ + 4);
                if (end == std::string_view::npos) throw FormatError("Xml::parse: comment band nahi hua");
                pos_ = end + 3;
                continue;
            }

            if (startsWith("<![CDATA[")) {
                const std::size_t end = text_.find("]]>", pos_ + 9);
                if (end == std::string_view::npos) throw FormatError("Xml::parse: CDATA band nahi hua");
                node.text += text_.substr(pos_ + 9, end - pos_ - 9);
                pos_ = end + 3;
                continue;
            }

            if (startsWith("<?")) {
                const std::size_t end = text_.find("?>", pos_ + 2);
                if (end == std::string_view::npos) throw FormatError("Xml::parse: processing instruction band nahi hua");
                pos_ = end + 2;
                continue;
            }

            if (peek() == '<') {
                node.children.push_back(parseElement(depth + 1));
                continue;
            }

            // text
            const std::size_t start = pos_;
            while (!eof() && peek() != '<') ++pos_;
            node.text += decodeEntities(text_.substr(start, pos_ - start));
        }
    }
};

// ---- XPath (basic) ----

struct Step {
    bool descendant = false;
    std::string name;     // "*" = koi bhi
    std::string attr;     // "@id" wala
    int index = 0;        // [n], 1-based; 0 = koi nahi
    bool textNode = false;
};

std::string trimCopy(std::string_view s)
{
    std::size_t a = 0;
    std::size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::vector<Step> parsePath(std::string_view xpath, bool& absolute)
{
    std::vector<Step> steps;
    absolute = false;
    std::size_t pos = 0;
    bool leadingDescendant = false;

    if (xpath.size() >= 2 && xpath[0] == '/' && xpath[1] == '/') {
        absolute = true;
        leadingDescendant = true;   // "//x" = koi bhi neeche x
        pos = 2;
    } else if (!xpath.empty() && xpath[0] == '/') {
        absolute = true;
        pos = 1;
    }

    while (pos < xpath.size()) {
        Step step;
        if (xpath.size() >= pos + 2 && xpath[pos] == '/' && xpath[pos + 1] == '/') {
            step.descendant = true;
            pos += 2;
        } else if (xpath[pos] == '/') {
            ++pos;
        }

        std::size_t start = pos;
        while (pos < xpath.size() && xpath[pos] != '/') ++pos;
        std::string piece = trimCopy(xpath.substr(start, pos - start));
        if (piece.empty()) continue;

        // [n] index
        const std::size_t lb = piece.find('[');
        if (lb != std::string::npos) {
            const std::size_t rb = piece.find(']', lb);
            if (rb == std::string::npos) throw FormatError("Xml::select: ']' missing in xpath");
            try {
                step.index = std::stoi(piece.substr(lb + 1, rb - lb - 1));
            } catch (...) {
                throw FormatError("Xml::select: galat index in xpath");
            }
            piece = piece.substr(0, lb);
        }

        if (piece == "text()") {
            step.textNode = true;
        } else if (!piece.empty() && piece[0] == '@') {
            step.attr = piece.substr(1);
        } else {
            step.name = piece;
        }
        steps.push_back(step);
    }

    if (leadingDescendant && !steps.empty()) steps[0].descendant = true;
    return steps;
}

void collectDescendants(const XmlNode& node, const Step& step, std::vector<const XmlNode*>& out)
{
    for (const auto& child : node.children) {
        const bool nameOk = step.name.empty() || step.name == "*" || step.name == child.name;
        if (nameOk) out.push_back(&child);
        collectDescendants(child, step, out);
    }
}

void collectChildren(const XmlNode& node, const Step& step, std::vector<const XmlNode*>& out)
{
    for (const auto& child : node.children) {
        const bool nameOk = step.name.empty() || step.name == "*" || step.name == child.name;
        if (nameOk) out.push_back(&child);
    }
}

void applyIndex(std::vector<const XmlNode*>& nodes, int index)
{
    if (index <= 0) return;
    if (index > static_cast<int>(nodes.size())) {
        nodes.clear();
        return;
    }
    const XmlNode* picked = nodes[static_cast<std::size_t>(index - 1)];
    nodes.clear();
    nodes.push_back(picked);
}

} // namespace

// ---- XmlNode ----

bool XmlNode::hasAttribute(std::string_view key) const
{
    for (const auto& a : attributes) {
        if (a.first == key) return true;
    }
    return false;
}

std::string XmlNode::attribute(std::string_view key, const std::string& fallback) const
{
    for (const auto& a : attributes) {
        if (a.first == key) return a.second;
    }
    return fallback;
}

void XmlNode::setAttribute(const std::string& key, const std::string& value)
{
    for (auto& a : attributes) {
        if (a.first == key) {
            a.second = value;
            return;
        }
    }
    attributes.emplace_back(key, value);
}

std::vector<XmlNode> XmlNode::childrenNamed(std::string_view childName) const
{
    std::vector<XmlNode> out;
    for (const auto& child : children) {
        if (child.name == childName) out.push_back(child);
    }
    return out;
}

XmlNode* XmlNode::firstChild(std::string_view childName)
{
    for (auto& child : children) {
        if (child.name == childName) return &child;
    }
    return nullptr;
}

const XmlNode* XmlNode::firstChild(std::string_view childName) const
{
    for (const auto& child : children) {
        if (child.name == childName) return &child;
    }
    return nullptr;
}

std::string XmlNode::innerText() const
{
    std::string out = text;
    for (const auto& child : children) out += child.innerText();
    return out;
}

// ---- Xml ----

XmlNode Xml::parse(std::string_view text)
{
    Parser parser(text);
    return parser.parse();
}

std::string Xml::dump(const XmlNode& node, bool pretty)
{
    std::string out;

    std::function<void(const XmlNode&, int)> write = [&](const XmlNode& n, int depth) {
        const std::string pad = pretty ? std::string(static_cast<std::size_t>(depth) * 2, ' ') : "";
        const std::string newline = pretty ? "\n" : "";

        out += pad + "<" + n.name;
        for (const auto& a : n.attributes) {
            out += " " + a.first + "=\"" + escapeXml(a.second, true) + "\"";
        }

        // pretty=false par text ko chhoona nahi (whitespace data hai);
        // pretty=true par bhi sirf tab trim karo jab element children ho
        const std::string shownText = (pretty && !n.children.empty()) ? trimCopy(n.text) : n.text;
        if (n.children.empty() && shownText.empty()) {
            out += "/>" + newline;
            return;
        }
        out += ">";
        if (!shownText.empty()) out += escapeXml(shownText, false);
        if (!n.children.empty()) {
            out += newline;
            for (const auto& child : n.children) write(child, depth + 1);
            out += pad;
        }
        out += "</" + n.name + ">" + newline;
    };

    write(node, 0);
    return out;
}

std::vector<XmlNode> Xml::select(const XmlNode& root, std::string_view xpath)
{
    bool absolute = false;
    const std::vector<Step> steps = parsePath(xpath, absolute);
    if (steps.empty()) return {};

    std::vector<const XmlNode*> current;
    std::size_t start = 0;

    if (absolute && !steps[0].descendant) {
        // pehla step root par hi lagta hai
        const Step& first = steps[0];
        const bool nameOk = first.name.empty() || first.name == "*" || first.name == root.name;
        if (nameOk) current.push_back(&root);
        start = 1;
    } else {
        current.push_back(&root);
    }

    for (std::size_t i = start; i < steps.size(); ++i) {
        const Step& step = steps[i];
        std::vector<const XmlNode*> next;

        // text() / @attr element nodes nahi dete — chupchap element return karna galat tha
        if (step.textNode || !step.attr.empty()) {
            throw FormatError("Xml::select: text()/@attr step ke liye selectText/selectAttribute use karo");
        }

        // [n] har parent ke apne result par lagta hai, poore flattened set par nahi
        // (pehle "a/b[1]" do parents ke bachchon me se sirf ek hi nikaalta tha)
        for (const XmlNode* node : current) {
            std::vector<const XmlNode*> mine;
            if (step.descendant) collectDescendants(*node, step, mine);
            else collectChildren(*node, step, mine);
            applyIndex(mine, step.index);
            next.insert(next.end(), mine.begin(), mine.end());
        }
        current = next;
        if (current.empty()) break;
    }

    std::vector<XmlNode> out;
    for (const XmlNode* node : current) out.push_back(*node);
    return out;
}

std::vector<std::string> Xml::selectText(const XmlNode& root, std::string_view xpath)
{
    bool absolute = false;
    std::vector<Step> steps = parsePath(xpath, absolute);

    bool wantText = false;
    std::string wantAttr;
    if (!steps.empty() && steps.back().textNode) {
        wantText = true;
        steps.pop_back();
    } else if (!steps.empty() && !steps.back().attr.empty()) {
        wantAttr = steps.back().attr;   // "a/@id" -> a elements ke id attributes
        steps.pop_back();
    }

    // path ko wapas jodo (text() hata kar) aur select karo
    std::string path;
    for (std::size_t i = 0; i < steps.size(); ++i) {
        if (i == 0 && !absolute) {
            if (steps[i].descendant) path += "//";
            path += steps[i].name.empty() ? "*" : steps[i].name;
        } else {
            path += steps[i].descendant ? "//" : "/";
            path += steps[i].name.empty() ? "*" : steps[i].name;
        }
        if (steps[i].index > 0) path += "[" + std::to_string(steps[i].index) + "]";
    }

    const std::vector<XmlNode> nodes = select(root, path);
    std::vector<std::string> out;
    for (const XmlNode& node : nodes) {
        if (!wantAttr.empty()) {
            if (node.hasAttribute(wantAttr)) out.push_back(node.attribute(wantAttr));
            continue;
        }
        out.push_back(wantText ? node.text : node.innerText());
    }
    return out;
}

std::vector<std::string> Xml::selectAttribute(const XmlNode& root, std::string_view xpath,
                                              std::string_view attribute)
{
    const std::vector<XmlNode> nodes = select(root, xpath);
    std::vector<std::string> out;
    for (const XmlNode& node : nodes) {
        if (node.hasAttribute(attribute)) out.push_back(node.attribute(attribute));
    }
    return out;
}

} // namespace nova
