#include <nova/Security/Sanitizer.hpp>

#include <algorithm>
#include <cctype>

namespace nova {

namespace {

bool isNameStart(char c)
{
    return std::isalpha(static_cast<unsigned char>(c)) != 0;
}

bool isNameChar(char c)
{
    unsigned char u = static_cast<unsigned char>(c);
    return std::isalnum(u) != 0 || c == '-' || c == '_' || c == ':' || c == '.';
}

bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

// URL se wo noise hatao jo browser khud strip karta hai (TAB / CR / LF / control chars).
// "java\tscript:alert(1)" browser ke liye "javascript:alert(1)" hi hai — isliye
// scheme deciden se pehle yahi normalization karni padti hai.
std::string stripUrlNoise(const std::string& url)
{
    std::string out;
    out.reserve(url.size());
    for (char c : url) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u <= 0x20 || u == 0x7f) continue;      // control + space sab hatao
        out.push_back(c);
    }
    return out;
}

// schemeOf ka nateeja:
//   0 = koi scheme nahi (relative URL / anchor) -> allowed
//   1 = scheme mila (out me lowercase)            -> allow-list se check karo
//   2 = colon to hai par scheme ka naam kharab    -> reject
int schemeOf(const std::string& url, std::string& scheme)
{
    scheme.clear();
    const std::string norm = stripUrlNoise(url);   // browser jaisa normalize
    for (std::size_t i = 0; i < norm.size(); ++i) {
        const char c = norm[i];
        if (c == ':') {
            return scheme.empty() ? 2 : 1;          // ":foo" jaisa kuch -> reject
        }
        if (c == '/' || c == '?' || c == '#') {
            return 0;                              // path / query / fragment shuru -> relative
        }
        if (std::isalnum(static_cast<unsigned char>(c)) == 0 && c != '+' && c != '-' && c != '.') {
            return 2;                              // scheme me galat char -> reject
        }
        scheme.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return 0;                                      // colon hi nahi mila -> relative
}

} // namespace

HtmlSanitizer::HtmlSanitizer()
{
    const char* defaults[] = {"a",   "abbr",  "b",    "blockquote", "br",   "caption", "code",
                              "dd",  "del",   "div",  "dl",         "dt",   "em",      "figcaption",
                              "figure", "h1", "h2",   "h3",         "h4",   "h5",      "h6",
                              "hr",  "i",     "img",  "ins",        "li",   "ol",      "p",
                              "pre", "s",     "small", "span",      "strong", "sub",   "sup",
                              "table", "tbody", "td", "tfoot",      "th",   "thead",   "tr",
                              "u",   "ul"};
    for (const char* tag : defaults) {
        tags_.insert(tag);
    }
    for (const char* tag : {"script", "style", "iframe", "object", "embed", "noscript", "template",
                            "svg", "math", "applet", "form", "input", "button", "textarea",
                            "select", "meta", "link", "base", "frame", "frameset"}) {
        dropTags_.insert(tag);
    }
    for (const char* tag : {"area", "base", "br", "col", "embed", "hr", "img", "input", "link",
                            "meta", "param", "source", "track", "wbr"}) {
        voidTags_.insert(tag);
    }
    for (const char* attr : {"title", "class", "id", "dir", "lang"}) {
        globalAttrs_.insert(attr);
    }
    for (const char* attr : {"href", "src", "action", "formaction", "poster", "cite", "data",
                             "background", "xlink:href", "srcset"}) {
        urlAttrs_.insert(attr);
    }
    for (const char* scheme : {"http", "https", "mailto", "tel"}) {
        schemes_.insert(scheme);
    }
    dropAttrs_.insert("style");
    dropAttrs_.insert("srcdoc");
    dropAttrs_.insert("formaction");
    alwaysDrop_.insert("on");

    tagAttrs_.push_back({"a", {"href", "target", "rel", "name"}});
    tagAttrs_.push_back({"img", {"src", "alt", "width", "height"}});
    tagAttrs_.push_back({"td", {"colspan", "rowspan", "headers"}});
    tagAttrs_.push_back({"th", {"colspan", "rowspan", "scope", "headers"}});
    tagAttrs_.push_back({"ol", {"start", "type"}});
    tagAttrs_.push_back({"blockquote", {"cite"}});
    tagAttrs_.push_back({"table", {"border", "cellpadding", "cellspacing"}});
}

HtmlSanitizer& HtmlSanitizer::allowTag(const std::string& tag)
{
    const std::string name = lowercase(trim(tag));
    if (!name.empty()) {
        tags_.insert(name);
        dropTags_.erase(name);
    }
    return *this;
}

HtmlSanitizer& HtmlSanitizer::disallowTag(const std::string& tag)
{
    const std::string name = lowercase(trim(tag));
    if (!name.empty()) {
        tags_.erase(name);
    }
    return *this;
}

HtmlSanitizer& HtmlSanitizer::allowAttribute(const std::string& attribute, const std::string& tag)
{
    const std::string attr = lowercase(trim(attribute));
    const std::string tagName = lowercase(trim(tag));
    if (attr.empty()) {
        return *this;
    }
    if (tagName.empty() || tagName == "*") {
        globalAttrs_.insert(attr);
        return *this;
    }
    for (auto& entry : tagAttrs_) {
        if (entry.first == tagName) {
            entry.second.insert(attr);
            return *this;
        }
    }
    tagAttrs_.push_back({tagName, {attr}});
    return *this;
}

HtmlSanitizer& HtmlSanitizer::disallowAttribute(const std::string& attribute, const std::string& tag)
{
    const std::string attr = lowercase(trim(attribute));
    const std::string tagName = lowercase(trim(tag));
    if (attr.empty()) {
        return *this;
    }
    if (tagName.empty() || tagName == "*") {
        globalAttrs_.erase(attr);
        for (auto& entry : tagAttrs_) {
            entry.second.erase(attr);
        }
        dropAttrs_.insert(attr);
        return *this;
    }
    for (auto& entry : tagAttrs_) {
        if (entry.first == tagName) {
            entry.second.erase(attr);
        }
    }
    return *this;
}

HtmlSanitizer& HtmlSanitizer::allowUrlScheme(const std::string& scheme)
{
    const std::string name = lowercase(trim(scheme));
    if (!name.empty()) {
        schemes_.insert(name);
    }
    return *this;
}

HtmlSanitizer& HtmlSanitizer::setStripDisallowedContent(bool on)
{
    stripDisallowedContent_ = on;
    return *this;
}

bool HtmlSanitizer::isAllowedTag(const std::string& tag) const
{
    return tags_.count(lowercase(tag)) > 0;
}

bool HtmlSanitizer::isAllowedAttribute(const std::string& tag, const std::string& attribute) const
{
    const std::string attr = lowercase(attribute);
    const std::string tagName = lowercase(tag);
    if (attr.empty() || attr.compare(0, 2, "on") == 0) {
        return false;                     // on* event handler kabhi nahi
    }
    if (dropAttrs_.count(attr) > 0) {
        return false;
    }
    if (globalAttrs_.count(attr) > 0) {
        return true;
    }
    for (const auto& entry : tagAttrs_) {
        if (entry.first == tagName) {
            return entry.second.count(attr) > 0;
        }
    }
    return false;
}

bool HtmlSanitizer::isAllowedScheme(const std::string& scheme) const
{
    return schemes_.count(lowercase(scheme)) > 0;
}

std::vector<std::string> HtmlSanitizer::allowedTags() const
{
    return std::vector<std::string>(tags_.begin(), tags_.end());
}

bool HtmlSanitizer::isVoidTag(const std::string& tag)
{
    const std::string name = lowercase(tag);
    return name == "area" || name == "base" || name == "br" || name == "col" || name == "embed"
            || name == "hr" || name == "img" || name == "input" || name == "link"
            || name == "meta" || name == "param" || name == "source" || name == "track"
            || name == "wbr";
}

std::string HtmlSanitizer::lowercase(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

std::string HtmlSanitizer::trim(const std::string& text)
{
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && isSpace(text[start])) {
        ++start;
    }
    while (end > start && isSpace(text[end - 1])) {
        --end;
    }
    return text.substr(start, end - start);
}

std::string HtmlSanitizer::escape(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (char c : text) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default: out.push_back(c); break;
        }
    }
    return out;
}

std::string HtmlSanitizer::escapeText(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '<') {
            out += "&lt;";
        } else if (c == '>') {
            out += "&gt;";
        } else if (c == '&') {
            // pehle se escape hui entity (&amp; &#39; &lt;) ko chhedo mat
            std::size_t j = i + 1;
            bool entity = false;
            if (j < text.size() && text[j] == '#') {
                ++j;
                if (j < text.size() && (text[j] == 'x' || text[j] == 'X')) {
                    ++j;
                }
                const std::size_t digitsStart = j;
                while (j < text.size() && std::isxdigit(static_cast<unsigned char>(text[j])) != 0) {
                    ++j;
                }
                entity = j > digitsStart;
            } else {
                const std::size_t lettersStart = j;
                while (j < text.size() && std::isalpha(static_cast<unsigned char>(text[j])) != 0) {
                    ++j;
                }
                entity = j > lettersStart;
            }
            if (entity && j < text.size() && text[j] == ';') {
                out += text.substr(i, j - i + 1);
                i = j;
            } else {
                out += "&amp;";
            }
        } else {
            out.push_back(c);
        }
    }
    return out;
}

bool HtmlSanitizer::urlAllowed(const std::string& url) const
{
    std::string scheme;
    const int kind = schemeOf(url, scheme);
    if (kind == 0) {
        return true;                         // relative URL / anchor
    }
    if (kind == 2) {
        return false;                        // kharab scheme -> allow nahi
    }
    return schemes_.count(scheme) > 0;
}

bool HtmlSanitizer::isSafeUrl(const std::string& url)
{
    std::string scheme;
    const int kind = schemeOf(url, scheme);
    if (kind == 0) {
        return true;                         // relative URL / anchor
    }
    if (kind == 2) {
        return false;
    }
    return scheme == "http" || scheme == "https" || scheme == "mailto" || scheme == "tel";
}

std::string HtmlSanitizer::stripTags(const std::string& html)
{
    std::string out;
    bool inside = false;
    for (char c : html) {
        if (c == '<') {
            inside = true;
        } else if (c == '>') {
            inside = false;
        } else if (!inside) {
            out.push_back(c);
        }
    }
    return out;
}

std::string HtmlSanitizer::sanitize(const std::string& html) const
{
    std::string out;
    out.reserve(html.size());
    std::size_t i = 0;
    const std::size_t n = html.size();

    while (i < n) {
        if (html[i] != '<') {
            std::size_t j = i;
            while (j < n && html[j] != '<') {
                ++j;
            }
            out += escapeText(html.substr(i, j - i));
            i = j;
            continue;
        }

        // comment
        if (html.compare(i, 4, "<!--") == 0) {
            const std::size_t end = html.find("-->", i + 4);
            i = end == std::string::npos ? n : end + 3;
            continue;
        }
        // <!doctype>, <?xml ...?>
        if (i + 1 < n && (html[i + 1] == '!' || html[i + 1] == '?')) {
            const std::size_t end = html.find('>', i);
            i = end == std::string::npos ? n : end + 1;
            continue;
        }

        const std::size_t tagStart = i;
        std::size_t p = i + 1;
        bool closing = false;
        if (p < n && html[p] == '/') {
            closing = true;
            ++p;
        }
        if (p >= n || !isNameStart(html[p])) {
            // tag nahi hai — '<' ko text ki tarah escape karo
            out += "&lt;";
            i = tagStart + 1;
            continue;
        }
        std::size_t nameStart = p;
        while (p < n && isNameChar(html[p])) {
            ++p;
        }
        const std::string name = lowercase(html.substr(nameStart, p - nameStart));

        // tag ka end dhoondo (quotes ke andar '>' nahi ginte)
        const std::size_t attrStart = p;
        char quote = 0;
        while (p < n) {
            const char c = html[p];
            if (quote != 0) {
                if (c == quote) {
                    quote = 0;
                }
            } else if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == '>') {
                break;
            }
            ++p;
        }
        if (p >= n) {
            break;                       // adhura tag — baaki chhod do
        }
        const std::string attrText = html.substr(attrStart, p - attrStart);
        const std::size_t afterTag = p + 1;

        if (closing) {
            if (tags_.count(name) > 0 && !isVoidTag(name)) {
                out += "</" + name + ">";
            }
            i = afterTag;
            continue;
        }

        // <script> jaise tags: andar ka content bhi hatao
        if (dropTags_.count(name) > 0) {
            if (stripDisallowedContent_ && !isVoidTag(name)) {
                const std::string needle = "</" + name;
                // lowercase(html) ek hi baar banao — pehle har iteration me poori string
                // dobara ban rahi thi (quadratic).
                const std::string lowHtml = lowercase(html);
                std::size_t search = afterTag;
                std::size_t found = std::string::npos;
                while (true) {
                    const std::size_t pos = lowHtml.find(needle, search);
                    if (pos == std::string::npos) {
                        break;
                    }
                    const std::size_t nameEnd = pos + needle.size();
                    if (nameEnd < n && (html[nameEnd] == '>' || isSpace(html[nameEnd]))) {
                        found = pos;
                        break;
                    }
                    search = pos + 1;
                }
                if (found == std::string::npos) {
                    break;               // poora baaki content drop
                }
                const std::size_t close = html.find('>', found);
                i = close == std::string::npos ? n : close + 1;
            } else {
                i = afterTag;
            }
            continue;
        }

        if (tags_.count(name) == 0) {
            i = afterTag;                // tag hata do, andar ka text rehne do
            continue;
        }

        // attributes filter karo
        std::string built = "<" + name;
        std::size_t a = 0;
        while (a < attrText.size()) {
            while (a < attrText.size() && (isSpace(attrText[a]) || attrText[a] == '/')) {
                ++a;
            }
            if (a >= attrText.size()) {
                break;
            }
            const std::size_t attrNameStart = a;
            while (a < attrText.size() && isNameChar(attrText[a])) {
                ++a;
            }
            if (a == attrNameStart) {
                ++a;
                continue;
            }
            const std::string attrName = lowercase(attrText.substr(attrNameStart, a - attrNameStart));
            while (a < attrText.size() && isSpace(attrText[a])) {
                ++a;
            }
            std::string value;
            bool hasValue = false;
            if (a < attrText.size() && attrText[a] == '=') {
                hasValue = true;
                ++a;
                while (a < attrText.size() && isSpace(attrText[a])) {
                    ++a;
                }
                if (a < attrText.size() && (attrText[a] == '"' || attrText[a] == '\'')) {
                    const char q = attrText[a];
                    ++a;
                    const std::size_t valueStart = a;
                    while (a < attrText.size() && attrText[a] != q) {
                        ++a;
                    }
                    value = attrText.substr(valueStart, a - valueStart);
                    if (a < attrText.size()) {
                        ++a;
                    }
                } else {
                    const std::size_t valueStart = a;
                    while (a < attrText.size() && !isSpace(attrText[a])) {
                        ++a;
                    }
                    value = attrText.substr(valueStart, a - valueStart);
                }
            }
            if (!isAllowedAttribute(name, attrName)) {
                continue;
            }
            if (urlAttrs_.count(attrName) > 0) {
                if (!hasValue || !urlAllowed(value)) {
                    continue;             // javascript: / vbscript: / data: out
                }
                // "data:image/..." img ke liye bhi default me nahi (allowUrlScheme("data") se kholo)
                // tab/newline wala "da\tta:" bhi pakdo — browser isko strip kar deta hai
                // (scheme explicitly allow kiya ho to ye extra rejection skip karo —
                //  warna allowUrlScheme("data") ka koi asar hi nahi hota tha)
                if (schemes_.find("data") == schemes_.end()
                    && lowercase(stripUrlNoise(value)).compare(0, 5, "data:") == 0) {
                    continue;
                }
            }
            built += " " + attrName;
            if (hasValue) {
                built += "=\"" + escape(value) + "\"";
            }
        }
        built += ">";
        out += built;
        i = afterTag;
    }
    return out;
}

std::string HtmlSanitizer::clean(const std::string& html) const { return sanitize(html); }

} // namespace nova
