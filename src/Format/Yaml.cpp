// ============================================================
//  nova::Yaml — implementation
// ============================================================

#include <nova/Format/Yaml.hpp>
#include <nova/Format/FormatError.hpp>

#include <cctype>
#include <cstdlib>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <vector>

namespace nova {

namespace {

std::string trim(const std::string& text)
{
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && (text[start] == ' ' || text[start] == '\t')) ++start;
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) --end;
    return text.substr(start, end - start);
}

bool isNullWord(const std::string& s)
{
    return s.empty() || s == "~" || s == "null" || s == "Null" || s == "NULL";
}

// number tabhi maano jab poora string number ho — pehle std::stod bina consumed
// length dekhe chalta tha, isliye "1e" jaisa adhura input bhi 1.0 ban jata tha
// (Toml.cpp bhi yahi `used == clean.size()` check karta hai)
bool parseNumberStrict(const std::string& raw, bool isFloat, Json& out)
{
    if (raw.empty()) return false;
    try {
        std::size_t used = 0;
        if (isFloat) {
            const double value = std::stod(raw, &used);
            if (used != raw.size()) return false;
            out = Json(value);
            return true;
        }
        const long long value = std::stoll(raw, &used);
        if (used != raw.size()) return false;
        out = Json(value);
        return true;
    } catch (...) {
        // bahut bada number -> string hi rehne do
        return false;
    }
}

// quoted string ke andar ka ':' na ho — simple check
std::size_t findMappingColon(const std::string& line)
{
    bool inSingle = false;
    bool inDouble = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        // double-quoted ke andar \" quote band nahi karta — warna "a\"b": x jaisi
        // key ka ':' hi nahi milta tha aur poori line scalar ban jati thi
        if (inDouble && ch == '\\' && i + 1 < line.size()) {
            ++i;
            continue;
        }
        if (ch == '"' && !inSingle) inDouble = !inDouble;
        else if (ch == '\'' && !inDouble) inSingle = !inSingle;
        else if (ch == ':' && !inSingle && !inDouble) {
            if (i + 1 == line.size() || line[i + 1] == ' ' || line[i + 1] == '\t') return i;
        }
    }
    return std::string::npos;
}

std::string stripComment(const std::string& text)
{
    bool inSingle = false;
    bool inDouble = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        // double-quoted string ke andar ka \" escape quote nahi band karta
        // (pehle "5\" # x" ka # comment maan liya jata tha -> parse throw)
        if (inDouble && ch == '\\' && i + 1 < text.size()) {
            ++i;
            continue;
        }
        if (ch == '"' && !inSingle) inDouble = !inDouble;
        else if (ch == '\'' && !inDouble) inSingle = !inSingle;
        else if (ch == '#' && !inSingle && !inDouble && (i == 0 || text[i - 1] == ' ' || text[i - 1] == '\t')) {
            return text.substr(0, i);
        }
    }
    return text;
}

// ---- flow values: [a, b] aur {a: 1} ----
class FlowParser {
public:
    explicit FlowParser(const std::string& text) : text_(text) {}

    Json parse()
    {
        const Json value = parseValue();
        skipSpaces();
        if (pos_ != text_.size()) throw FormatError("Yaml: flow value ke baad faltu text");
        return value;
    }

private:
    std::string text_;
    std::size_t pos_ = 0;

    void skipSpaces()
    {
        while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\t')) ++pos_;
    }

    Json parseValue()
    {
        skipSpaces();
        if (pos_ >= text_.size()) throw FormatError("Yaml: flow value adhura");
        const char ch = text_[pos_];
        if (ch == '[') return parseSequence();
        if (ch == '{') return parseMapping();
        if (ch == '"') return Json(parseDoubleQuoted());
        if (ch == '\'') return Json(parseSingleQuoted());
        return Json(plainScalar(readPlain()));
    }

    Json parseSequence()
    {
        ++pos_;
        Json arr = Json::array();
        skipSpaces();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return arr;
        }
        for (;;) {
            arr.pushBack(parseValue());
            skipSpaces();
            if (pos_ >= text_.size()) throw FormatError("Yaml: flow sequence band nahi hua");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                return arr;
            }
            throw FormatError("Yaml: flow sequence me ',' ya ']' chahiye");
        }
    }

    Json parseMapping()
    {
        ++pos_;
        Json obj = Json::object();
        skipSpaces();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return obj;
        }
        for (;;) {
            skipSpaces();
            std::string key;
            if (pos_ < text_.size() && text_[pos_] == '"') key = parseDoubleQuoted();
            else if (pos_ < text_.size() && text_[pos_] == '\'') key = parseSingleQuoted();
            else key = readPlain(true);

            skipSpaces();
            if (pos_ >= text_.size() || text_[pos_] != ':') throw FormatError("Yaml: flow map me ':' chahiye");
            ++pos_;
            obj[key] = parseValue();
            skipSpaces();
            if (pos_ >= text_.size()) throw FormatError("Yaml: flow map band nahi hua");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                return obj;
            }
            throw FormatError("Yaml: flow map me ',' ya '}' chahiye");
        }
    }

    // stopAtColon: flow-map ka key padhte waqt hi ':' par rukna hai;
    // value me ':' scalar ka hissa ho sakta hai ("[http://example.com]", "{t: 12:30}")
    std::string readPlain(bool stopAtColon = false)
    {
        const std::size_t start = pos_;
        while (pos_ < text_.size() && text_[pos_] != ',' && text_[pos_] != ']' && text_[pos_] != '}' &&
               !(stopAtColon && text_[pos_] == ':')) {
            ++pos_;
        }
        return trim(text_.substr(start, pos_ - start));
    }

    std::string parseDoubleQuoted()
    {
        ++pos_;
        std::string out;
        while (pos_ < text_.size()) {
            const char ch = text_[pos_++];
            if (ch == '"') return out;
            if (ch == '\\' && pos_ < text_.size()) {
                const char esc = text_[pos_++];
                switch (esc) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                default: out += esc; break;
                }
                continue;
            }
            out += ch;
        }
        throw FormatError("Yaml: double-quoted string band nahi hui");
    }

    std::string parseSingleQuoted()
    {
        ++pos_;
        std::string out;
        while (pos_ < text_.size()) {
            const char ch = text_[pos_++];
            if (ch == '\'') {
                if (pos_ < text_.size() && text_[pos_] == '\'') {
                    out += '\'';
                    ++pos_;
                    continue;
                }
                return out;
            }
            out += ch;
        }
        throw FormatError("Yaml: single-quoted string band nahi hui");
    }

    static Json plainScalar(const std::string& raw)
    {
        if (isNullWord(raw)) return Json();
        if (raw == "true" || raw == "True" || raw == "TRUE") return Json(true);
        if (raw == "false" || raw == "False" || raw == "FALSE") return Json(false);

        // number?
        bool numeric = !raw.empty();
        bool hasDot = false;
        bool hasExp = false;
        std::size_t start = (raw[0] == '-' || raw[0] == '+') ? 1 : 0;
        if (start >= raw.size()) numeric = false;
        for (std::size_t i = start; i < raw.size() && numeric; ++i) {
            const char ch = raw[i];
            if (std::isdigit(static_cast<unsigned char>(ch))) continue;
            if (ch == '.' && !hasDot && !hasExp) {
                hasDot = true;
                continue;
            }
            if ((ch == 'e' || ch == 'E') && !hasExp) {
                hasExp = true;
                if (i + 1 < raw.size() && (raw[i + 1] == '+' || raw[i + 1] == '-')) ++i;
                continue;
            }
            numeric = false;
        }
        if (numeric) {
            Json number;
            if (parseNumberStrict(raw, hasDot || hasExp, number)) return number;
        }
        return Json(raw);
    }
};

Json parseScalarText(const std::string& rawIn)
{
    const std::string raw = trim(stripComment(rawIn));
    if (raw.empty()) return Json();

    if (raw[0] == '[' || raw[0] == '{') {
        FlowParser parser(raw);
        return parser.parse();
    }
    if (raw[0] == '"' || raw[0] == '\'') {
        FlowParser parser(raw);
        return parser.parse();
    }
    if (raw == "null" || raw == "~" || raw == "Null" || raw == "NULL") return Json();
    if (raw == "true" || raw == "True" || raw == "TRUE") return Json(true);
    if (raw == "false" || raw == "False" || raw == "FALSE") return Json(false);

    // number?
    {
        bool numeric = true;
        bool hasDot = false;
        bool hasExp = false;
        std::size_t start = (raw[0] == '-' || raw[0] == '+') ? 1 : 0;
        if (start >= raw.size()) numeric = false;
        for (std::size_t i = start; i < raw.size() && numeric; ++i) {
            const char ch = raw[i];
            if (std::isdigit(static_cast<unsigned char>(ch))) continue;
            if (ch == '.' && !hasDot && !hasExp) { hasDot = true; continue; }
            if ((ch == 'e' || ch == 'E') && !hasExp) {
                hasExp = true;
                if (i + 1 < raw.size() && (raw[i + 1] == '+' || raw[i + 1] == '-')) ++i;
                continue;
            }
            numeric = false;
        }
        if (numeric) {
            Json number;
            if (parseNumberStrict(raw, hasDot || hasExp, number)) return number;
        }
    }
    return Json(raw);
}

struct Line {
    int indent;
    std::string text;
    bool blank = false;     // khaali line
    bool comment = false;   // '#' se shuru comment line
};

// quoted key ko asli string me badlo — sirf quotes hataana kaafi nahi tha, escape bhi
// kholna padta hai (pehle "a\\b" / "a\nb" wale keys dump()->parse() me corrupt ho jate the)
std::string unquoteYamlKey(const std::string& quoted)
{
    if (quoted.size() < 2) return quoted;
    const char q = quoted.front();
    if (q != '"' && q != '\'') return quoted;
    if (quoted.back() != q) return quoted;

    std::string out;
    if (q == '\'') {
        // single-quoted me escape nahi hota, sirf '' ka matlab ' hota hai
        for (std::size_t i = 1; i + 1 < quoted.size(); ++i) {
            out += quoted[i];
            if (quoted[i] == '\'' && i + 2 < quoted.size() && quoted[i + 1] == '\'') ++i;
        }
        return out;
    }
    for (std::size_t i = 1; i + 1 < quoted.size(); ++i) {
        const char ch = quoted[i];
        if (ch == '\\' && i + 2 < quoted.size()) {
            const char esc = quoted[++i];
            switch (esc) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            default: out += esc; break;
            }
            continue;
        }
        out += ch;
    }
    return out;
}

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    Json parse()
    {
        splitLines();
        std::size_t i = 0;
        skipIgnorable(i);
        if (i >= lines_.size()) return Json();

        Json result = parseNode(i, lines_[i].indent);
        return result;
    }

private:
    std::string_view text_;
    std::vector<Line> lines_;

    // khaali aur comment lines structure ke liye kuch nahi hain — sirf block scalar
    // (| aur >) ke andar wo content hote hain
    void skipIgnorable(std::size_t& i) const
    {
        while (i < lines_.size() && (lines_[i].blank || lines_[i].comment)) ++i;
    }

    // "---" ke baad sirf spaces ya '#' comment ho to wo document marker hai
    // ("--- # cfg" pehle ek scalar ban jata tha aur poora mapping ud jata tha)
    static bool isDocumentMarker(const std::string& content)
    {
        if (content.size() < 3 || content.compare(0, 3, "---") != 0) return false;
        std::size_t p = 3;
        while (p < content.size() && (content[p] == ' ' || content[p] == '\t')) ++p;
        return p == content.size() || content[p] == '#';
    }

    void splitLines()
    {
        std::size_t pos = 0;
        bool firstDoc = true;

        while (pos <= text_.size()) {
            std::size_t end = text_.find('\n', pos);
            if (end == std::string_view::npos) end = text_.size();
            std::string raw(text_.substr(pos, end - pos));
            pos = end + 1;

            if (!raw.empty() && raw.back() == '\r') raw.pop_back();

            int indent = 0;
            std::size_t k = 0;
            while (k < raw.size() && raw[k] == ' ') {
                ++indent;
                ++k;
            }
            if (k < raw.size() && raw[k] == '\t') throw FormatError("Yaml: tab se indent nahi hoti");

            const std::string content = raw.substr(k);
            // khaali aur comment lines bhi rakhte hain (flag ke saath) — block scalar ke
            // andar ye content hoti hain. Structure parsers inko skip kar dete hain.
            if (content.empty()) {
                lines_.push_back(Line{indent, std::string(), true, false});
                if (end == text_.size()) break;
                continue;
            }
            if (content[0] == '#') {
                lines_.push_back(Line{indent, content, false, true});
                if (end == text_.size()) break;
                continue;
            }
            if (isDocumentMarker(content)) {
                if (!firstDoc) break;   // pehla document hi lete hain
                if (end == text_.size()) break;
                continue;
            }
            if (content == "...") break;

            firstDoc = false;
            lines_.push_back(Line{indent, content, false, false});
            if (end == text_.size()) break;
        }
    }

    static bool isSequenceLine(const Line& line)
    {
        return line.text == "-" || line.text.rfind("- ", 0) == 0;
    }

    Json parseNode(std::size_t& i, int indent)
    {
        skipIgnorable(i);
        if (i >= lines_.size()) return Json();
        if (isSequenceLine(lines_[i])) return parseSequence(i, indent);
        // ek akela scalar bhi valid YAML document hai (dump() top-level scalar/null
        // ko yahi shape me likhta hai -> pehle wo wapas parse nahi hota tha)
        if (findMappingColon(lines_[i].text) == std::string::npos) {
            return parseScalarText(lines_[i++].text);
        }
        return parseMapping(i, indent);
    }

    Json parseSequence(std::size_t& i, int indent)
    {
        Json array = Json::array();

        while (i < lines_.size()) {
            skipIgnorable(i);
            if (i >= lines_.size() || lines_[i].indent != indent || !isSequenceLine(lines_[i])) break;
            std::string rest = lines_[i].text.substr(1);
            if (!rest.empty() && rest[0] == ' ') rest = rest.substr(1);
            rest = trim(rest);

            if (rest.empty() || rest[0] == '#') {
                ++i;
                std::size_t look = i;
                skipIgnorable(look);
                if (look < lines_.size() && lines_[look].indent > indent) {
                    i = look;
                    array.pushBack(parseNode(i, lines_[i].indent));
                } else {
                    array.pushBack(Json());
                }
                continue;
            }

            // "- key: value" -> usi line ko nested mapping maano
            if (rest[0] != '[' && rest[0] != '{' && rest[0] != '"' && rest[0] != '\'' &&
                findMappingColon(rest) != std::string::npos) {
                lines_[i].text = rest;
                lines_[i].indent = indent + 2;
                array.pushBack(parseMapping(i, indent + 2));
                continue;
            }

            // simple scalar (ya flow)
            array.pushBack(parseScalarText(rest));
            ++i;
        }
        return array;
    }

    Json parseMapping(std::size_t& i, int indent)
    {
        Json object = Json::object();

        while (i < lines_.size()) {
            skipIgnorable(i);
            if (i >= lines_.size() || lines_[i].indent != indent || isSequenceLine(lines_[i])) break;
            const std::string line = lines_[i].text;
            const std::size_t colon = findMappingColon(line);
            if (colon == std::string::npos) {
                throw FormatError("Yaml: mapping line me ':' nahi mila: " + line);
            }

            // quoted key ke andar ke escapes bhi kholo (sirf quotes hataane se
            // "a\"b" / "a\\b" / "a\nb" jaisi keys round-trip me bigad jati thin)
            std::string key = trim(line.substr(0, colon));
            if (key.size() >= 2 && ((key.front() == '"' && key.back() == '"') ||
                                    (key.front() == '\'' && key.back() == '\''))) {
                key = unquoteYamlKey(key);
            }
            std::string rest = trim(line.substr(colon + 1));
            ++i;

            if (rest.empty() || rest[0] == '#') {
                std::size_t look = i;
                skipIgnorable(look);
                if (look < lines_.size() && lines_[look].indent > indent) {
                    i = look;
                    object[key] = parseNode(i, lines_[i].indent);
                } else if (look < lines_.size() && lines_[look].indent == indent && isSequenceLine(lines_[look])) {
                    // YAML me sequence same indent par bhi ho sakti hai
                    i = look;
                    object[key] = parseSequence(i, indent);
                } else {
                    i = look;
                    object[key] = Json();
                }
                continue;
            }

            // block scalar: | ya >
            if (rest == "|" || rest == ">" || rest == "|-" || rest == ">-" || rest == "|+" || rest == ">+") {
                object[key] = parseBlockScalar(i, indent, rest);
                continue;
            }

            object[key] = parseScalarText(rest);
        }
        return object;
    }

    Json parseBlockScalar(std::size_t& i, int indent, const std::string& style)
    {
        const bool folded = style[0] == '>';
        const bool strip = style.size() > 1 && style[1] == '-';
        const bool keep = style.size() > 1 && style[1] == '+';

        std::vector<std::string> parts;
        int blockIndent = -1;

        while (i < lines_.size()) {
            const Line& line = lines_[i];
            if (line.blank) {
                // khaali line block ke andar content hai (pehle splitLines use phenk deta
                // tha, isliye "a\n\n  b" -> "a\nb" ho jata tha). Iska indent maayne nahi rakhta.
                parts.push_back(std::string());
                ++i;
                continue;
            }
            if (line.indent <= indent) break;
            // '#' wali line bhi yahan content hai, comment nahi
            if (blockIndent < 0) blockIndent = line.indent;
            // original indent se blockIndent tak ke spaces hata do
            const int extra = line.indent - blockIndent;
            parts.push_back(std::string(static_cast<std::size_t>(extra > 0 ? extra : 0), ' ') + line.text);
            ++i;
        }

        // aakhir wali khaali lines chomping se tay hoti hain
        const bool hasContent = !parts.empty();
        std::size_t trailing = 0;
        while (!parts.empty() && parts.back().empty()) {
            parts.pop_back();
            ++trailing;
        }

        std::string out;
        for (std::size_t k = 0; k < parts.size(); ++k) {
            if (k > 0) {
                // folded (>) me khaali line space se join nahi hoti — wo newline hai
                // (pehle "a\n\nb" -> "a  b" ban jata tha)
                const bool blankEdge = parts[k].empty() || parts[k - 1].empty();
                out += (folded && !blankEdge) ? " " : "\n";
            }
            out += parts[k];
        }
        if (strip) return Json(out);              // |- : koi aakhir newline nahi
        if (keep) {                               // |+ : saari khaali lines bani rehti hain
            out += '\n';
            out += std::string(trailing, '\n');
            return Json(out);
        }
        if (hasContent) out += '\n';              // clip (default): sirf ek newline
        return Json(out);
    }
};

// ---- dumper ----
bool needsQuotes(const std::string& s)
{
    if (s.empty()) return true;
    if (s.front() == ' ' || s.back() == ' ') return true;
    {
        // parser True/TRUE/Null/NULL bhi maanta hai — wahi case-insensitive check
        std::string low;
        low.reserve(s.size());
        for (char ch : s) low += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (low == "true" || low == "false" || low == "null" || low == "~" || low == "yes" || low == "no") return true;
    }
    // number jaisa? to quote karo (string hi rehni chahiye)
    char first = s[0];
    if (std::isdigit(static_cast<unsigned char>(first)) || first == '-' || first == '+' || first == '.') return true;
    for (char ch : s) {
        if (ch == ':' || ch == '#' || ch == '\n' || ch == '\t' || ch == '"' || ch == '\'' || ch == '{' ||
            ch == '}' || ch == '[' || ch == ']' || ch == ',' || ch == '&' || ch == '*' || ch == '!' ||
            ch == '|' || ch == '>' || ch == '%' || ch == '@' || ch == '`') {
            return true;
        }
    }
    return false;
}

std::string quoteYaml(const std::string& s)
{
    if (!needsQuotes(s)) return s;
    std::string out = "\"";
    for (char ch : s) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        default: out += ch; break;
        }
    }
    out += '"';
    return out;
}

std::string scalarYaml(const Json& value)
{
    if (value.isNull()) return "null";
    if (value.isBoolean()) return value.toBool() ? "true" : "false";
    if (value.isString()) return quoteYaml(value.asString());
    if (value.isNumberInteger()) return value.dump();
    if (value.isNumber()) {
        std::ostringstream out;
        out << std::setprecision(17) << value.toDouble();   // 6 digits se precision udd jati thi
        return out.str();
    }
    // khaali object/array: quote nahi (pehle "{}" quoted string ban jata tha)
    if (value.isObject() && value.empty()) return "{}";
    if (value.isArray() && value.empty()) return "[]";
    return quoteYaml(value.dump());
}

void dumpNode(const Json& value, int indent, std::string& out)
{
    const std::string pad(static_cast<std::size_t>(indent), ' ');

    if (value.isObject()) {
        if (value.empty()) {
            out += "{}\n";
            return;
        }
        for (const auto& key : value.keys()) {
            const Json child = value[key];
            out += pad + quoteYaml(key) + ":";
            if (child.isObject() && !child.empty()) {
                out += "\n";
                dumpNode(child, indent + 2, out);
            } else if (child.isArray() && !child.empty()) {
                out += "\n";
                dumpNode(child, indent + 2, out);
            } else if (child.isObject() || child.isArray()) {
                out += " " + scalarYaml(child) + "\n";
            } else {
                out += " " + scalarYaml(child) + "\n";
            }
        }
        return;
    }

    if (value.isArray()) {
        if (value.empty()) {
            out += "[]\n";
            return;
        }
        for (std::size_t i = 0; i < value.size(); ++i) {
            const Json child = value[i];
            if (child.isObject() && !child.empty()) {
                out += pad + "- ";
                bool first = true;
                for (const auto& key : child.keys()) {
                    if (!first) out += pad + "  ";
                    first = false;
                    const Json grand = child[key];
                    out += quoteYaml(key) + ":";
                    if ((grand.isObject() || grand.isArray()) && grand.size() > 0) {
                        out += "\n";
                        dumpNode(grand, indent + 4, out);
                    } else {
                        out += " " + scalarYaml(grand) + "\n";
                    }
                }
            } else if (child.isArray() && !child.empty()) {
                out += pad + "-\n";
                dumpNode(child, indent + 2, out);
            } else {
                out += pad + "- " + scalarYaml(child) + "\n";
            }
        }
        return;
    }

    out += pad + scalarYaml(value) + "\n";
}

} // namespace

Json Yaml::parse(std::string_view text)
{
    Parser parser(text);
    return parser.parse();
}

Json Yaml::parseFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw FormatError("Yaml::parseFile: file nahi khuli: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return parse(buffer.str());
}

std::string Yaml::dump(const Json& value)
{
    std::string out;
    dumpNode(value, 0, out);
    return out;
}

} // namespace nova
