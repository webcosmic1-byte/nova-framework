// ============================================================
//  nova::Markdown — Markdown -> HTML (Section C)
//  Ek linear pass, koi regex nahi.
// ============================================================

#include <nova/Format/Markdown.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include <nova/Encoding/Html.hpp>

namespace nova {
namespace {

using Opt = Markdown::Options;

// recursion cap — ">>>>..." ya "*_*_*_..." jaisi lambi line stack overflow kara deti thi
// (Xml / Json / MessagePack / Bson ki tarah Markdown me bhi depth limit chahiye)
const int kMaxDepth = 64;

bool isSpaceCh(char c)
{
    return c == ' ' || c == '\t';
}

bool isAlphaNum(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) != 0;
}

std::string trimLeft(const std::string& s)
{
    std::size_t i = 0;
    while (i < s.size() && isSpaceCh(s[i])) ++i;
    return s.substr(i);
}

std::string rtrim(const std::string& s)
{
    std::size_t e = s.size();
    while (e > 0 && isSpaceCh(s[e - 1])) --e;
    return s.substr(0, e);
}

std::string trimBoth(const std::string& s)
{
    return rtrim(trimLeft(s));
}

std::size_t leadingSpaces(const std::string& s)
{
    std::size_t n = 0;
    for (char c : s) {
        if (c == ' ') ++n;
        else if (c == '\t') n += 4;
        else break;
    }
    return n;
}

bool isBlank(const std::string& s)
{
    for (char c : s) {
        if (!isSpaceCh(c)) return false;
    }
    return true;
}

bool isPunctCh(char c)
{
    static const std::string punct = "\\`*_{}[]()#+-.!>~|\"'<>&:";
    return punct.find(c) != std::string::npos;
}

bool isFence(const std::string& line, std::string& lang)
{
    const std::size_t ind = leadingSpaces(line);
    if (ind > 3 || line.size() - ind < 3) return false;
    const char c = line[ind];
    if (c != '`' && c != '~') return false;
    std::size_t p = ind;
    while (p < line.size() && line[p] == c) ++p;
    if (p - ind < 3) return false;
    std::string info = trimBoth(line.substr(p));
    std::size_t sp = info.find_first_of(" \t");
    if (sp != std::string::npos) info = info.substr(0, sp);
    lang = info;
    return true;
}

int headingLevel(const std::string& line, std::string& content)
{
    const std::size_t ind = leadingSpaces(line);
    if (ind > 3) return 0;
    std::size_t p = ind;
    int lvl = 0;
    while (p < line.size() && line[p] == '#') {
        ++lvl;
        ++p;
    }
    if (lvl == 0 || lvl > 6) return 0;
    if (p < line.size() && !isSpaceCh(line[p])) return 0;
    content = trimBoth(line.substr(p));
    while (!content.empty() && content.back() == '#') content.pop_back();
    content = trimBoth(content);
    return lvl;
}

bool isHr(const std::string& line)
{
    const std::string s = trimBoth(line);
    if (s.size() < 3) return false;
    const char c = s[0];
    if (c != '-' && c != '*' && c != '_') return false;
    std::size_t count = 0;
    for (char ch : s) {
        if (ch == c) ++count;
        else if (!isSpaceCh(ch)) return false;
    }
    return count >= 3;
}

bool isQuoteLine(const std::string& line)
{
    const std::size_t ind = leadingSpaces(line);
    return ind <= 3 && ind < line.size() && line[ind] == '>';
}

bool isListItem(const std::string& line, bool& ordered, std::string& content, std::size_t& indent,
                long& number)
{
    indent = leadingSpaces(line);
    if (indent >= line.size()) return false;
    const char c = line[indent];
    if ((c == '-' || c == '*' || c == '+') && indent + 1 < line.size() && isSpaceCh(line[indent + 1])) {
        ordered = false;
        number = 0;
        content = trimLeft(line.substr(indent + 2));
        return true;
    }
    if (std::isdigit(static_cast<unsigned char>(c))) {
        std::size_t q = indent;
        while (q < line.size() && std::isdigit(static_cast<unsigned char>(line[q]))) ++q;
        if (q < line.size() && (line[q] == '.' || line[q] == ')') && q + 1 < line.size() &&
            isSpaceCh(line[q + 1])) {
            long n = 0;
            for (std::size_t k = indent; k < q && n < 100000000L; ++k) n = n * 10 + (line[k] - '0');
            number = n;
            ordered = true;
            content = trimLeft(line.substr(q + 2));
            return true;
        }
    }
    return false;
}

std::vector<std::string> splitRow(const std::string& line)
{
    std::string s = trimBoth(line);
    if (!s.empty() && s.front() == '|') s.erase(s.begin());
    if (!s.empty() && s.back() == '|' && (s.size() < 2 || s[s.size() - 2] != '\\')) s.pop_back();
    std::vector<std::string> cells;
    std::string cur;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '|') {
            cur.push_back('|');
            ++i;
            continue;
        }
        if (s[i] == '|') {
            cells.push_back(trimBoth(cur));
            cur.clear();
            continue;
        }
        cur.push_back(s[i]);
    }
    cells.push_back(trimBoth(cur));
    return cells;
}

bool isTableDelimiterRow(const std::string& line)
{
    if (line.find('|') == std::string::npos || line.find('-') == std::string::npos) return false;
    const std::vector<std::string> cells = splitRow(line);
    if (cells.empty()) return false;
    for (const std::string& cell : cells) {
        const std::string t = trimBoth(cell);
        if (t.empty()) return false;
        std::size_t dashes = 0;
        for (char c : t) {
            if (c == '-') ++dashes;
            else if (c != ':') return false;
        }
        if (dashes == 0) return false;
    }
    return true;
}

// ---------------- inline ----------------

// closing delimiter dhoondo (escape ke saath; '_' ke liye word boundary)
std::size_t findClosing(const std::string& s, std::size_t from, const std::string& delim,
                        bool wordBoundary)
{
    const std::size_t n = s.size();
    for (std::size_t p = from; p + delim.size() <= n; ++p) {
        if (s.compare(p, delim.size(), delim) != 0) continue;
        if (p == from) continue;                       // khali content nahi
        if (p > 0 && s[p - 1] == '\\') continue;        // escaped
        if (p > 0 && s[p - 1] == ' ') continue;         // closing space se pehle nahi
        if (wordBoundary && p + delim.size() < n && isAlphaNum(s[p + delim.size()])) continue;
        return p;
    }
    return std::string::npos;
}

// ---------------- URL scheme allow-list ----------------
//
// Markdown bahar se (user input) aata hai, to link ka scheme check karna
// zaroori hai. Sirf http / https / mailto / tel aur relative URL (koi scheme
// nahi) allowed hain; javascript:, data:, vbscript:, file: ... sab block.
// Blocked link ka sirf text render hota hai, <a> tag nahi banta.

int hexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// obfuscation hataa kar ek "check string" banao: HTML entities (&#115;,
// &#x6a;, &colon;), percent-encoding (%3A), whitespace aur control characters.
std::string urlCheckString(const std::string& raw)
{
    std::string decoded;
    decoded.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] != '&') {
            decoded.push_back(raw[i]);
            continue;
        }
        const std::size_t semi = raw.find(';', i + 1);
        bool replaced = false;
        if (semi != std::string::npos && semi > i + 1 && semi - i <= 12) {
            const std::string ent = raw.substr(i + 1, semi - i - 1);
            if (ent[0] == '#') {
                unsigned long code = 0;
                bool good = ent.size() > 1;
                std::size_t k = 1;
                const bool hexForm = good && (ent[1] == 'x' || ent[1] == 'X');
                if (hexForm) {
                    good = ent.size() > 2;
                    k = 2;
                }
                for (; k < ent.size() && good; ++k) {
                    const int d = hexForm ? hexDigit(ent[k]) : (ent[k] >= '0' && ent[k] <= '9' ? ent[k] - '0' : -1);
                    if (d < 0) { good = false; break; }
                    code = code * (hexForm ? 16u : 10u) + static_cast<unsigned long>(d);
                    if (code > 0x10FFFFul) good = false;
                }
                if (good) {
                    decoded.push_back(static_cast<char>(code & 0xFFul));
                    replaced = true;
                }
            } else if (ent == "amp") { decoded.push_back('&'); replaced = true; }
            else if (ent == "lt") { decoded.push_back('<'); replaced = true; }
            else if (ent == "gt") { decoded.push_back('>'); replaced = true; }
            else if (ent == "quot") { decoded.push_back('"'); replaced = true; }
            else if (ent == "apos") { decoded.push_back('\''); replaced = true; }
            else if (ent == "colon") { decoded.push_back(':'); replaced = true; }
            else if (ent == "tab") { decoded.push_back('\t'); replaced = true; }
            else if (ent == "newline") { decoded.push_back('\n'); replaced = true; }
        }
        if (replaced) {
            i = semi;
            continue;
        }
        decoded.push_back(raw[i]);
    }

    // percent-decoding (%3A -> ':')
    std::string pct;
    pct.reserve(decoded.size());
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        if (decoded[i] == '%' && i + 2 < decoded.size()) {
            const int hi = hexDigit(decoded[i + 1]);
            const int lo = hexDigit(decoded[i + 2]);
            if (hi >= 0 && lo >= 0) {
                pct.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        pct.push_back(decoded[i]);
    }

    // whitespace aur control characters hatao
    std::string out;
    out.reserve(pct.size());
    for (char c : pct) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (uc <= 0x20 || uc == 0x7F) continue;
        out.push_back(c);
    }
    return out;
}

bool isAllowedUrl(const std::string& raw)
{
    const std::string s = urlCheckString(raw);
    const std::size_t colon = s.find(':');
    if (colon == std::string::npos) return true;          // koi scheme nahi -> relative
    for (std::size_t i = 0; i < colon; ++i) {
        // ':' se pehle path/query/fragment aa gaya -> ye scheme nahi hai
        if (s[i] == '/' || s[i] == '?' || s[i] == '#') return true;
    }
    // scheme ka syntax: ALPHA *( ALPHA / DIGIT / '+' / '-' / '.' )
    bool looksLikeScheme = colon > 0;
    for (std::size_t i = 0; i < colon && looksLikeScheme; ++i) {
        const char c = s[i];
        const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool digit = (c >= '0' && c <= '9');
        if (i == 0) {
            if (!alpha) looksLikeScheme = false;
        } else if (!(alpha || digit || c == '+' || c == '-' || c == '.')) {
            looksLikeScheme = false;
        }
    }
    if (!looksLikeScheme) return true;                    // scheme jaisa kuch nahi -> relative

    std::string scheme;
    for (std::size_t i = 0; i < colon; ++i) {
        const char c = s[i];
        scheme.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c);
    }
    return scheme == "http" || scheme == "https" || scheme == "mailto" || scheme == "tel";
}

std::string inlineRender(const std::string& s, const Opt& opt, int depth);

bool parseLink(const std::string& s, std::size_t start, bool image, const Opt& opt, int nest,
               std::string& html, std::size_t& next)
{
    const std::size_t n = s.size();
    if (start >= n || s[start] != '[') return false;
    int depth = 0;
    std::size_t close = std::string::npos;
    for (std::size_t j = start; j < n; ++j) {
        if (s[j] == '\\') {
            ++j;
            continue;
        }
        if (s[j] == '[') ++depth;
        else if (s[j] == ']') {
            if (--depth == 0) {
                close = j;
                break;
            }
        }
    }
    if (close == std::string::npos || close + 1 >= n || s[close + 1] != '(') return false;
    int pdepth = 0;
    std::size_t pclose = std::string::npos;
    for (std::size_t k = close + 1; k < n; ++k) {
        if (s[k] == '(') ++pdepth;
        else if (s[k] == ')') {
            if (--pdepth == 0) {
                pclose = k;
                break;
            }
        }
    }
    if (pclose == std::string::npos) return false;

    const std::string label = s.substr(start + 1, close - start - 1);
    const std::string dest = trimBoth(s.substr(close + 2, pclose - close - 2));
    std::string url = dest;
    std::string title;
    const std::size_t sp = dest.find_first_of(" \t");
    if (sp != std::string::npos) {
        url = dest.substr(0, sp);
        const std::string rest = trimBoth(dest.substr(sp));
        if (rest.size() >= 2 && (rest.front() == '"' || rest.front() == '\'') && rest.back() == rest.front()) {
            title = rest.substr(1, rest.size() - 2);
        }
    }
    if (url.size() >= 2 && url.front() == '<' && url.back() == '>') url = url.substr(1, url.size() - 2);

    if (image) {
        // image ka src bhi wahi scheme allow-list se guzarta hai
        if (opt.allowUnsafeUrls || isAllowedUrl(url)) {
            html = "<img src=\"" + Html::escape(url) + "\" alt=\"" + Html::escape(label) + "\"";
            if (!title.empty()) html += " title=\"" + Html::escape(title) + "\"";
            html += ">";
        } else {
            html = Html::escape(label);            // blocked -> sirf alt text
        }
    } else if (opt.allowUnsafeUrls || isAllowedUrl(url)) {
        html = "<a href=\"" + Html::escape(url) + "\"";
        if (!title.empty()) html += " title=\"" + Html::escape(title) + "\"";
        html += ">" + inlineRender(label, opt, nest + 1) + "</a>";
    } else {
        // scheme allow-list me nahi (javascript:, data:, vbscript:, file: ...) ->
        // <a> tag banta hi nahi, sirf link ka text render hota hai
        html = inlineRender(label, opt, nest + 1);
    }
    next = pclose + 1;
    return true;
}

std::string inlineRender(const std::string& s, const Opt& opt, int depth)
{
    // bahut gehra nested emphasis -> aage recurse mat karo, plain text (escaped) hi do
    if (depth > kMaxDepth) return Html::escape(s);

    std::string out;
    out.reserve(s.size() + 16);
    std::string text;
    auto flush = [&out, &text, &opt]() {
        if (!text.empty()) {
            // escapeHtml = false par raw HTML jaane do (pehle dono branch ek jaise the)
            out += opt.escapeHtml ? Html::escape(text) : text;
            text.clear();
        }
    };

    const std::size_t n = s.size();
    std::size_t i = 0;
    while (i < n) {
        const char c = s[i];

        // backslash escape
        if (c == '\\' && i + 1 < n && isPunctCh(s[i + 1])) {
            text.push_back(s[i + 1]);
            i += 2;
            continue;
        }

        // inline code
        if (c == '`') {
            std::size_t run = 0;
            while (i + run < n && s[i + run] == '`') ++run;
            std::size_t j = i + run;
            std::size_t close = std::string::npos;
            while (j < n) {
                if (s[j] == '`') {
                    std::size_t r2 = 0;
                    while (j + r2 < n && s[j + r2] == '`') ++r2;
                    if (r2 == run) {
                        close = j;
                        break;
                    }
                    j += r2;
                } else {
                    ++j;
                }
            }
            if (close != std::string::npos) {
                flush();
                std::string code = s.substr(i + run, close - (i + run));
                if (code.size() >= 2 && code.front() == ' ' && code.back() == ' ') {
                    code = code.substr(1, code.size() - 2);
                }
                out += "<code>" + Html::escape(code) + "</code>";
                i = close + run;
                continue;
            }
            text.append(run, '`');
            i += run;
            continue;
        }

        // image / link
        if (c == '!' && i + 1 < n && s[i + 1] == '[') {
            std::string html;
            std::size_t next = 0;
            if (parseLink(s, i + 1, true, opt, depth, html, next)) {
                flush();
                out += html;
                i = next;
                continue;
            }
            text.push_back('!');
            ++i;
            continue;
        }
        if (c == '[') {
            std::string html;
            std::size_t next = 0;
            if (parseLink(s, i, false, opt, depth, html, next)) {
                flush();
                out += html;
                i = next;
                continue;
            }
            text.push_back('[');
            ++i;
            continue;
        }

        // autolink
        if (c == '<') {
            const std::size_t gt = s.find('>', i + 1);
            if (gt != std::string::npos && gt - i - 1 > 0 && gt - i - 1 <= 256) {
                const std::string inner = s.substr(i + 1, gt - i - 1);
                if (inner.find(' ') == std::string::npos && inner.find('\t') == std::string::npos) {
                    std::string low = inner;
                    for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    const bool scheme = low.rfind("http://", 0) == 0 || low.rfind("https://", 0) == 0 ||
                                        low.rfind("mailto:", 0) == 0;
                    const bool email = !scheme && inner.find('@') != std::string::npos &&
                                       inner.find('/') == std::string::npos;
                    if (scheme || email) {
                        flush();
                        const std::string href = scheme ? inner : ("mailto:" + inner);
                        out += "<a href=\"" + Html::escape(href) + "\">" + Html::escape(inner) + "</a>";
                        i = gt + 1;
                        continue;
                    }
                }
            }
            if (opt.escapeHtml) {
                text.push_back('<');          // flush par escape ho jayega
            } else {
                flush();
                out.push_back('<');           // raw HTML allowed hai
            }
            ++i;
            continue;
        }

        // emphasis / strike
        if (c == '*' || c == '_' || c == '~') {
            std::size_t run = 0;
            while (i + run < n && s[i + run] == c) ++run;
            if (c == '~' && run != 2) {
                text.append(run, c);
                i += run;
                continue;
            }
            const bool wordBoundary = (c == '_');
            if (wordBoundary && i > 0 && isAlphaNum(s[i - 1])) {
                text.append(run, c);
                i += run;
                continue;
            }
            const std::size_t maxDelim = std::min<std::size_t>(run, 3);
            bool matched = false;
            for (std::size_t d = maxDelim; d > 0; --d) {
                const std::string delim(d, c);
                if (i + d >= n) continue;
                if (s[i + d] == ' ' || s[i + d] == '\t') continue;
                const std::size_t close = findClosing(s, i + d, delim, wordBoundary);
                if (close == std::string::npos) continue;
                const std::string inner = s.substr(i + d, close - (i + d));
                flush();
                const std::string innerHtml = inlineRender(inner, opt, depth + 1);
                if (c == '~') out += "<del>" + innerHtml + "</del>";
                else if (d == 1) out += "<em>" + innerHtml + "</em>";
                else if (d == 2) out += "<strong>" + innerHtml + "</strong>";
                else out += "<strong><em>" + innerHtml + "</em></strong>";
                i = close + d;
                matched = true;
                break;
            }
            if (matched) continue;
            text.append(run, c);
            i += run;
            continue;
        }

        text.push_back(c);
        ++i;
    }
    flush();
    return out;
}

// ---------------- blocks ----------------

std::string renderBlocks(const std::vector<std::string>& lines, const Opt& opt, int depth);

std::string renderParagraph(const std::vector<std::string>& para, const Opt& opt, int depth)
{
    std::string html;
    for (std::size_t k = 0; k < para.size(); ++k) {
        const std::string& raw = para[k];
        bool hard = false;
        std::string body = rtrim(raw);
        if (raw.size() >= body.size() + 2) hard = true;   // do trailing spaces
        if (!body.empty() && body.back() == '\\') {
            hard = true;
            body.pop_back();
        }
        html += inlineRender(trimBoth(body), opt, depth + 1);
        if (k + 1 < para.size()) html += (hard || opt.hardBreaks) ? "<br>\n" : "\n";
    }
    return "<p>" + html + "</p>\n";
}

std::string renderList(const std::vector<std::string>& lines, std::size_t& i, const Opt& opt, int depth)
{
    struct Item {
        std::string text;
        std::vector<std::string> sub;
    };
    const std::size_t base = leadingSpaces(lines[i]);
    bool ordered = false;
    std::string content;
    std::size_t indent = 0;
    long number = 0;
    isListItem(lines[i], ordered, content, indent, number);
    const long startNumber = number;

    std::vector<Item> items;
    while (i < lines.size()) {
        if (isBlank(lines[i])) {
            std::size_t k = i;
            while (k < lines.size() && isBlank(lines[k])) ++k;
            if (k < lines.size()) {
                bool o2 = false;
                std::string c2;
                std::size_t ind2 = 0;
                long n2 = 0;
                if (isListItem(lines[k], o2, c2, ind2, n2) && ind2 >= base) {
                    i = k;
                    continue;
                }
            }
            break;
        }
        bool o = false;
        std::string c;
        std::size_t ind = 0;
        long num = 0;
        if (isListItem(lines[i], o, c, ind, num) && ind <= base) {
            if (!items.empty() && o != ordered) break;   // doosri list type -> nayi list
            items.push_back({c, {}});
            ++i;
            continue;
        }
        if (items.empty()) break;
        const std::size_t lineInd = leadingSpaces(lines[i]);
        const std::size_t strip = std::min(lineInd, base + 2);
        items.back().sub.push_back(lines[i].substr(std::min(strip, lines[i].size())));
        ++i;
    }

    std::string out;
    if (ordered) {
        if (startNumber != 1 && startNumber > 0) {
            out += "<ol start=\"" + std::to_string(startNumber) + "\">\n";
        } else {
            out += "<ol>\n";
        }
    } else {
        out += "<ul>\n";
    }
    for (const Item& item : items) {
        out += "<li>";
        out += inlineRender(trimBoth(item.text), opt, depth + 1);
        if (!item.sub.empty()) {
            out += "\n" + renderBlocks(item.sub, opt, depth + 1);
        }
        out += "</li>\n";
    }
    out += ordered ? "</ol>\n" : "</ul>\n";
    return out;
}

std::string renderTable(const std::vector<std::string>& lines, std::size_t& i, const Opt& opt, int depth)
{
    const std::vector<std::string> header = splitRow(lines[i]);
    const std::vector<std::string> delim = splitRow(lines[i + 1]);
    const std::size_t cols = header.size();
    std::vector<std::string> align(cols);
    for (std::size_t k = 0; k < cols && k < delim.size(); ++k) {
        const std::string t = trimBoth(delim[k]);
        const bool left = !t.empty() && t.front() == ':';
        const bool right = !t.empty() && t.back() == ':';
        align[k] = (left && right) ? "center" : (left ? "left" : (right ? "right" : ""));
    }
    i += 2;
    std::vector<std::vector<std::string>> rows;
    while (i < lines.size() && !isBlank(lines[i]) && lines[i].find('|') != std::string::npos) {
        rows.push_back(splitRow(lines[i]));
        ++i;
    }

    auto cellOpen = [&align](std::size_t k, bool head) {
        std::string tag = head ? "th" : "td";
        std::string open = "<" + tag;
        if (k < align.size() && !align[k].empty()) open += " style=\"text-align:" + align[k] + "\"";
        open += ">";
        return open;
    };

    std::string out = "<table>\n<thead>\n<tr>";
    for (std::size_t k = 0; k < cols; ++k) {
        out += cellOpen(k, true) + inlineRender(trimBoth(header[k]), opt, depth + 1) + "</th>";
    }
    out += "</tr>\n</thead>\n<tbody>\n";
    for (const std::vector<std::string>& row : rows) {
        out += "<tr>";
        for (std::size_t k = 0; k < cols; ++k) {
            const std::string cell = k < row.size() ? row[k] : std::string();
            out += cellOpen(k, false) + inlineRender(trimBoth(cell), opt, depth + 1) + "</td>";
        }
        out += "</tr>\n";
    }
    out += "</tbody>\n</table>\n";
    return out;
}

bool startsBlock(const std::vector<std::string>& lines, std::size_t i, const Opt& opt)
{
    const std::string& line = lines[i];
    if (isBlank(line)) return true;
    std::string tmp;
    if (isFence(line, tmp)) return true;
    if (headingLevel(line, tmp) > 0) return true;
    if (isHr(line)) return true;
    if (isQuoteLine(line)) return true;
    bool o = false;
    std::size_t ind = 0;
    long num = 0;
    if (isListItem(line, o, tmp, ind, num)) return true;
    if (opt.tables && i + 1 < lines.size() && line.find('|') != std::string::npos &&
        isTableDelimiterRow(lines[i + 1]))
        return true;
    return false;
}

std::string renderBlocks(const std::vector<std::string>& lines, const Opt& opt, int depth)
{
    if (depth > kMaxDepth) {
        // itna gehra nesting? aage parse mat karo — seedha escaped text de do
        std::string flat;
        for (std::size_t k = 0; k < lines.size(); ++k) {
            if (k > 0) flat += "\n";
            flat += Html::escape(lines[k]);
        }
        return flat;
    }

    std::string out;
    std::size_t i = 0;
    while (i < lines.size()) {
        const std::string& line = lines[i];
        if (isBlank(line)) {
            ++i;
            continue;
        }

        std::string lang;
        if (isFence(line, lang)) {
            ++i;
            std::string code;
            std::string dummy;
            while (i < lines.size() && !isFence(lines[i], dummy)) {
                code += lines[i];
                code += '\n';
                ++i;
            }
            if (i < lines.size()) ++i;   // closing fence
            out += "<pre><code";
            if (opt.codeLanguageClass && !lang.empty()) {
                out += " class=\"language-" + Html::escape(lang) + "\"";
            }
            out += ">" + Html::escape(code) + "</code></pre>\n";
            continue;
        }

        std::string content;
        const int hl = headingLevel(line, content);
        if (hl > 0) {
            const std::string tag = std::to_string(hl);
            out += "<h" + tag + ">" + inlineRender(content, opt, depth + 1) + "</h" + tag + ">\n";
            ++i;
            continue;
        }

        if (isHr(line)) {
            out += "<hr>\n";
            ++i;
            continue;
        }

        if (isQuoteLine(line)) {
            std::vector<std::string> inner;
            while (i < lines.size()) {
                if (isQuoteLine(lines[i])) {
                    std::string rest = trimLeft(lines[i]).substr(1);
                    if (!rest.empty() && rest[0] == ' ') rest.erase(rest.begin());
                    inner.push_back(rest);
                    ++i;
                } else if (!isBlank(lines[i]) && !inner.empty() && !startsBlock(lines, i, opt)) {
                    inner.push_back(lines[i]);   // lazy continuation
                    ++i;
                } else {
                    break;
                }
            }
            out += "<blockquote>\n" + renderBlocks(inner, opt, depth + 1) + "</blockquote>\n";
            continue;
        }

        if (opt.tables && i + 1 < lines.size() && line.find('|') != std::string::npos &&
            isTableDelimiterRow(lines[i + 1])) {
            out += renderTable(lines, i, opt, depth);
            continue;
        }

        bool o = false;
        std::string c;
        std::size_t ind = 0;
        long num = 0;
        if (isListItem(line, o, c, ind, num)) {
            out += renderList(lines, i, opt, depth);
            continue;
        }

        // paragraph
        std::vector<std::string> para;
        while (i < lines.size() && !startsBlock(lines, i, opt)) {
            para.push_back(lines[i]);
            ++i;
        }
        if (!para.empty()) out += renderParagraph(para, opt, depth);
    }
    return out;
}

std::vector<std::string> splitLines(const std::string& text)
{
    std::vector<std::string> lines;
    std::string cur;
    for (char c : text) {
        if (c == '\r') continue;
        if (c == '\n') {
            lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

} // namespace

// ---------------- public ----------------

std::string Markdown::render(const std::string& markdown, const Options& options)
{
    return renderBlocks(splitLines(markdown), options, 0);
}

std::string Markdown::render(const std::string& markdown)
{
    return render(markdown, Options{});
}

std::string Markdown::renderToHtml(const std::string& markdown)
{
    return render(markdown, Options{});
}

std::string Markdown::renderInline(const std::string& text)
{
    return inlineRender(text, Options{}, 0);
}

} // namespace nova
