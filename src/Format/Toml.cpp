// ============================================================
//  nova::Toml — implementation
// ============================================================

#include <nova/Format/Toml.hpp>
#include <nova/Format/FormatError.hpp>

#include <cctype>
#include <limits>
#include <cstdlib>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <vector>

namespace nova {

namespace {

struct Current {
    std::vector<std::string> keys;
    bool arrayElement = false;
    std::size_t index = 0;
};

// root se path tak (missing ko auto-create karta hai)
// NOTE: JsonRef ka `ref = ref[key]` value copy karta hai (rebind nahi) —
// isliye navigation recursion se hoti hai, assignment se nahi.
JsonRef descend(JsonRef node, const std::vector<std::string>& path, std::size_t index)
{
    try {
        // array-of-tables ke andar se guzar rahe hain -> uska current (aakhri) element
        // lo, tabhi [[a]] ke baad [a.b] chal jata hai (dump() bhi yahi shape likhta hai)
        if (node.isArray()) {
            if (node.size() == 0) throw JsonRangeError("Toml::parse: khaali array-of-tables");
            const std::size_t last = node.size() - 1;
            return descend(node[last], path, index);
        }
        if (index + 1 == path.size()) return node[path[index]];
        return descend(node[path[index]], path, index + 1);
    } catch (const JsonError& e) {
        // scalar ke andar table path -> JsonTypeError nahi, FormatError chahiye
        throw FormatError(std::string("Toml::parse: galat table path: ") + e.what());
    }
}

JsonRef at(Json& root, const std::vector<std::string>& path)
{
    try {
        if (path.size() == 1) return root[path[0]];
        return descend(root[path[0]], path, 1);
    } catch (const JsonError& e) {
        throw FormatError(std::string("Toml::parse: galat table path: ") + e.what());
    }
}

// nested key path ki value set karo (value copy nahi, asli jagah par)
void setAt(JsonRef node, const std::vector<std::string>& path, std::size_t index, const Json& value)
{
    if (index + 1 == path.size()) {
        node[path[index]] = value;
        return;
    }
    setAt(node[path[index]], path, index + 1, value);
}

bool isBareChar(char ch)
{
    return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-';
}

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text)
    {
        // UTF-8 BOM wali file bhi valid hai — use skip kar do
        if (text_.size() >= 3 && static_cast<unsigned char>(text_[0]) == 0xEF &&
            static_cast<unsigned char>(text_[1]) == 0xBB && static_cast<unsigned char>(text_[2]) == 0xBF) {
            pos_ = 3;
        }
    }

    Json parse()
    {
        Json root = Json::object();
        Current current;

        for (;;) {
            skipWhitespaceAndComments();
            if (eof()) break;

            if (peek() == '[') {
                advance();
                bool arrayTable = false;
                if (peek() == '[') {
                    arrayTable = true;
                    advance();
                }
                skipInlineSpaces();
                const std::vector<std::string> path = parseKeyPath();
                skipInlineSpaces();
                expect(']');
                if (arrayTable) expect(']');
                skipRestOfLine();

                JsonRef ref = at(root, path);
                if (arrayTable) {
                    if (ref.isNull()) ref = Json::array();
                    if (!ref.isArray()) throw FormatError("Toml::parse: array of tables expected: " + join(path));
                    ref.pushBack(Json::object());
                    current.keys = path;
                    current.arrayElement = true;
                    current.index = ref.size() - 1;
                } else {
                    if (ref.isNull()) ref = Json::object();
                    if (!ref.isObject()) throw FormatError("Toml::parse: table expected: " + join(path));
                    current.keys = path;
                    current.arrayElement = false;
                    current.index = 0;
                }
                continue;
            }

            const std::vector<std::string> keyPath = parseKeyPath();
            skipInlineSpaces();
            expect('=');
            skipInlineSpaces();
            const Json value = parseValue();
            skipRestOfLine();

            // value kahan jaayegi
            if (current.keys.empty()) {
                if (keyPath.size() == 1) root[keyPath[0]] = value;
                else setAt(root[keyPath[0]], keyPath, 1, value);
            } else {
                JsonRef tableRef = at(root, current.keys);
                JsonRef node = current.arrayElement ? tableRef[current.index] : tableRef;
                if (keyPath.size() == 1) node[keyPath[0]] = value;
                else setAt(node, keyPath, 0, value);
            }
        }
        return root;
    }

private:
    std::string_view text_;
    std::size_t pos_ = 0;

    static std::string join(const std::vector<std::string>& parts)
    {
        std::string out;
        for (const auto& p : parts) {
            if (!out.empty()) out += '.';
            out += p;
        }
        return out;
    }

    bool eof() const { return pos_ >= text_.size(); }
    char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }
    void advance() { if (pos_ < text_.size()) ++pos_; }

    void expect(char ch)
    {
        if (peek() != ch) throw FormatError(std::string("Toml::parse: '") + ch + "' expected");
        advance();
    }

    void skipInlineSpaces()
    {
        while (!eof() && (peek() == ' ' || peek() == '\t')) advance();
    }

    void skipWhitespaceAndComments()
    {
        for (;;) {
            while (!eof() && (peek() == ' ' || peek() == '\t' || peek() == '\n' || peek() == '\r')) advance();
            if (!eof() && peek() == '#') {
                while (!eof() && peek() != '\n') advance();
                continue;
            }
            break;
        }
    }

    void skipRestOfLine()
    {
        skipInlineSpaces();
        if (!eof() && peek() == '#') {
            while (!eof() && peek() != '\n') advance();
        }
        if (eof()) return;
        if (peek() == '\r') {
            advance();
            // EOF par akela CR bhi line terminator hai (pehle throw hota tha)
            if (eof()) return;
            if (peek() == '\n') advance();
            return;
        }
        if (!eof() && peek() == '\n') {
            advance();
            return;
        }
        throw FormatError("Toml::parse: line ke aakhir me faltu character");
    }

    // ---- strings ----
    std::string parseBasicString()
    {
        advance();   // "
        std::string out;
        while (!eof()) {
            const char ch = peek();
            if (ch == '"') {
                advance();
                return out;
            }
            if (ch == '\\') {
                advance();
                if (eof()) break;
                const char esc = peek();
                advance();
                switch (esc) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case 'u': {
                    if (pos_ + 4 > text_.size()) throw FormatError("Toml::parse: \\u escape adhura");
                    unsigned long cp = 0;
                    if (!parseHex4(text_.substr(pos_, 4), cp)) throw FormatError("Toml::parse: galat \\u escape");
                    pos_ += 4;
                    appendUtf8(out, cp);
                    break;
                }
                case 'U': {
                    if (pos_ + 8 > text_.size()) throw FormatError("Toml::parse: \\U escape adhura");
                    unsigned long cp = 0;
                    if (!parseHex4(text_.substr(pos_, 8), cp)) throw FormatError("Toml::parse: galat \\U escape");
                    pos_ += 8;
                    appendUtf8(out, cp);
                    break;
                }
                default: throw FormatError("Toml::parse: galat escape \\" + std::string(1, esc));
                }
                continue;
            }
            if (ch == '\n') throw FormatError("Toml::parse: string ke andar newline");
            out += ch;
            advance();
        }
        throw FormatError("Toml::parse: string band nahi hua");
    }

    // hex digits parse karo (std::stoul "ZZZZ" par std::invalid_argument throw karta tha)
    static bool parseHex4(std::string_view hex, unsigned long& out)
    {
        if (hex.empty() || hex.size() > 8) return false;
        unsigned long v = 0;
        for (char ch : hex) {
            int d;
            if (ch >= '0' && ch <= '9') d = ch - '0';
            else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
            else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
            else return false;
            v = (v << 4) | static_cast<unsigned long>(d);
        }
        out = v;
        return true;
    }

    static void appendUtf8(std::string& out, unsigned long cp)
    {
        // surrogates / range se bahar -> U+FFFD (invalid UTF-8 nahi)
        if (cp > 0x10FFFFul || (cp >= 0xD800ul && cp <= 0xDFFFul)) cp = 0xFFFDul;
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    std::string parseLiteralString()
    {
        advance();   // '
        std::string out;
        while (!eof()) {
            const char ch = peek();
            if (ch == '\'') {
                advance();
                return out;
            }
            if (ch == '\n') throw FormatError("Toml::parse: literal string ke andar newline");
            out += ch;
            advance();
        }
        throw FormatError("Toml::parse: literal string band nahi hua");
    }

    std::string parseMultilineString(bool literal)
    {
        pos_ += 3;   // """ ya '''
        // pehla newline turant aaye to chhod do
        if (!eof() && peek() == '\r') advance();
        if (!eof() && peek() == '\n') advance();

        std::string out;
        while (!eof()) {
            if (text_.compare(pos_, 3, literal ? "'''" : "\"\"\"") == 0) {
                pos_ += 3;
                return out;
            }
            const char ch = peek();
            if (!literal && ch == '\\') {
                advance();
                if (eof()) break;
                const char esc = peek();
                advance();
                switch (esc) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '\n': break;   // line continuation
                default: out += esc; break;
                }
                continue;
            }
            out += ch;
            advance();
        }
        throw FormatError("Toml::parse: multiline string band nahi hua");
    }

    // ---- keys ----
    std::string parseKey()
    {
        skipInlineSpaces();
        if (peek() == '"') return parseBasicString();
        if (peek() == '\'') return parseLiteralString();

        std::string key;
        while (!eof() && isBareChar(peek())) {
            key += peek();
            advance();
        }
        if (key.empty()) throw FormatError("Toml::parse: key expected");
        return key;
    }

    std::vector<std::string> parseKeyPath()
    {
        std::vector<std::string> path;
        path.push_back(parseKey());
        for (;;) {
            skipInlineSpaces();
            if (peek() != '.') break;
            advance();
            path.push_back(parseKey());
        }
        return path;
    }

    // ---- values ----
    Json parseValue()
    {
        skipInlineSpaces();
        if (eof()) throw FormatError("Toml::parse: value expected");

        const char ch = peek();

        if (ch == '"') {
            if (text_.compare(pos_, 3, "\"\"\"") == 0) return Json(parseMultilineString(false));
            return Json(parseBasicString());
        }
        if (ch == '\'') {
            if (text_.compare(pos_, 3, "'''") == 0) return Json(parseMultilineString(true));
            return Json(parseLiteralString());
        }
        if (ch == '[') return parseArray();
        if (ch == '{') return parseInlineTable();

        // token: number / bool / date-time
        std::string token;
        while (!eof()) {
            const char c = peek();
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',' || c == ']' || c == '}' || c == '#') break;
            token += c;
            advance();
        }
        if (token.empty()) throw FormatError("Toml::parse: value expected");

        return tokenToJson(token);
    }

    Json parseArray()
    {
        advance();   // [
        Json array = Json::array();
        for (;;) {
            skipWhitespaceAndComments();
            if (eof()) throw FormatError("Toml::parse: array band nahi hua");
            if (peek() == ']') {
                advance();
                return array;
            }
            array.pushBack(parseValue());
            skipWhitespaceAndComments();
            if (peek() == ',') {
                advance();
                continue;
            }
            if (peek() == ']') {
                advance();
                return array;
            }
            throw FormatError("Toml::parse: array me ',' ya ']' chahiye");
        }
    }

    Json parseInlineTable()
    {
        advance();   // {
        Json table = Json::object();
        for (;;) {
            skipInlineSpaces();
            if (peek() == '}') {
                advance();
                return table;
            }
            const std::vector<std::string> keyPath = parseKeyPath();
            skipInlineSpaces();
            expect('=');
            skipInlineSpaces();
            const Json value = parseValue();

            if (keyPath.size() == 1) table[keyPath[0]] = value;
            else setAt(table[keyPath[0]], keyPath, 1, value);

            skipInlineSpaces();
            if (peek() == ',') {
                advance();
                continue;
            }
            if (peek() == '}') {
                advance();
                return table;
            }
            throw FormatError("Toml::parse: inline table me ',' ya '}' chahiye");
        }
    }

    // base ke hisaab se valid digit?
    static bool isDigitInBase(char ch, int base)
    {
        if (ch >= '0' && ch <= '9') return (ch - '0') < base;
        if (base == 16) return (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
        return false;
    }

    static Json tokenToJson(const std::string& token)
    {
        if (token == "true") return Json(true);
        if (token == "false") return Json(false);
        // TOML spec: inf / nan float values hain — double hi rakho, warna
        // dump(parse("x = inf")) ka type badal jata tha
        if (token == "inf" || token == "+inf") return Json(std::numeric_limits<double>::infinity());
        if (token == "-inf") return Json(-std::numeric_limits<double>::infinity());
        if (token == "nan" || token == "+nan" || token == "-nan") {
            return Json(std::numeric_limits<double>::quiet_NaN());
        }

        // date / time (2024-01-01, 07:32:00, 2024-01-01T07:32:00Z) -> string
        if (token.find(':') != std::string::npos ||
            (token.size() >= 10 && token[4] == '-' && token[7] == '-')) {
            return Json(token);
        }

        // '_' sirf digits ke beech me allowed (1_000 ok, _1 / 1__2 / 0x_1 nahi)
        const bool prefixed = token.size() > 2 && token[0] == '0' &&
                              (token[1] == 'x' || token[1] == 'o' || token[1] == 'b');
        const int radix = prefixed ? (token[1] == 'x' ? 16 : (token[1] == 'o' ? 8 : 2)) : 10;
        for (std::size_t i = 0; i < token.size(); ++i) {
            if (token[i] != '_') continue;
            const bool leftOk = i > 0 && isDigitInBase(token[i - 1], radix);
            const bool rightOk = i + 1 < token.size() && isDigitInBase(token[i + 1], radix);
            if (!leftOk || !rightOk) throw FormatError("Toml::parse: galat number: " + token);
        }

        std::string clean;
        for (char c : token) {
            if (c != '_') clean += c;
        }

        // hex / oct / bin
        try {
            if (clean.size() > 2 && clean[0] == '0' && (clean[1] == 'x' || clean[1] == 'o' || clean[1] == 'b')) {
                const int base = (clean[1] == 'x') ? 16 : (clean[1] == 'o' ? 8 : 2);
                std::size_t used = 0;
                const unsigned long long value = std::stoull(clean.substr(2), &used, base);
                // "0x1G" / "0b12" pehle chupchap accept ho jate the
                if (used != clean.size() - 2) throw FormatError("Toml::parse: galat number: " + token);
                // 0xFFFFFFFFFFFFFFFF jaisa value long long me fit nahi hota — pehle wo
                // chupchap -1 ban jata tha (silent overflow), ab FormatError
                if (value > static_cast<unsigned long long>(std::numeric_limits<long long>::max())) {
                    throw FormatError("Toml::parse: number 64-bit signed se bahar: " + token);
                }
                return Json(static_cast<long long>(value));
            }

            // float?
            if (clean.find('.') != std::string::npos || clean.find('e') != std::string::npos ||
                clean.find('E') != std::string::npos) {
                std::size_t used = 0;
                const double value = std::stod(clean, &used);
                if (used != clean.size()) throw FormatError("Toml::parse: galat number: " + token);
                return Json(value);
            }

            std::size_t used = 0;
            const long long value = std::stoll(clean, &used, 10);
            if (used != clean.size()) throw FormatError("Toml::parse: galat number: " + token);
            return Json(value);
        } catch (const FormatError&) {
            throw;
        } catch (...) {
            throw FormatError("Toml::parse: galat value: " + token);
        }
    }
};

// ---- dumper ----
std::string quoteKey(const std::string& key)
{
    bool bare = !key.empty();
    for (char ch : key) {
        if (!isBareChar(ch)) {
            bare = false;
            break;
        }
    }
    if (bare) return key;

    std::string out = "\"";
    for (char ch : key) {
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

std::string scalarToToml(const Json& value)
{
    if (value.isNull()) return "\"\"";   // TOML me null nahi hota
    if (value.isBoolean()) return value.toBool() ? "true" : "false";
    if (value.isString()) {
        std::string out = "\"";
        for (char ch : value.asString()) {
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
    if (value.isNumberInteger()) return value.dump();
    if (value.isNumber()) {
        std::ostringstream out;
        out << std::setprecision(17) << value.toDouble();   // 6 digits se precision udd jati thi
        std::string text = out.str();
        // "3" wapas parse hone par integer ban jata tha -> double ka type kho jata tha
        if (text.find('.') == std::string::npos && text.find('e') == std::string::npos &&
            text.find('E') == std::string::npos && text.find("inf") == std::string::npos &&
            text.find("nan") == std::string::npos) {
            text += ".0";
        }
        return text;
    }
    return value.dump();
}

std::string inlineValue(const Json& value)
{
    if (value.isArray()) {
        std::string out = "[";
        for (std::size_t i = 0; i < value.size(); ++i) {
            if (i > 0) out += ", ";
            out += inlineValue(value[i]);
        }
        out += "]";
        return out;
    }
    if (value.isObject()) {
        std::string out = "{";
        bool first = true;
        for (const auto& key : value.keys()) {
            if (!first) out += ", ";
            first = false;
            out += quoteKey(key) + " = " + inlineValue(value[key]);
        }
        out += "}";
        return out;
    }
    return scalarToToml(value);
}

bool isArrayOfTables(const Json& value)
{
    if (!value.isArray() || value.size() == 0) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (!value[i].isObject()) return false;
    }
    return true;
}

void dumpTable(const Json& table, const std::string& prefix, std::string& out)
{
    std::vector<std::string> scalars;
    std::vector<std::string> arrays;
    std::vector<std::string> tables;
    std::vector<std::string> arrayTables;

    for (const auto& key : table.keys()) {
        const Json value = table[key];
        if (value.isObject()) tables.push_back(key);
        else if (isArrayOfTables(value)) arrayTables.push_back(key);
        else if (value.isArray()) arrays.push_back(key);
        else scalars.push_back(key);
    }

    for (const auto& key : scalars) out += quoteKey(key) + " = " + scalarToToml(table[key]) + "\n";
    for (const auto& key : arrays) out += quoteKey(key) + " = " + inlineValue(table[key]) + "\n";

    for (const auto& key : tables) {
        const std::string path = prefix.empty() ? quoteKey(key) : prefix + "." + quoteKey(key);
        if (!out.empty()) out += "\n";
        out += "[" + path + "]\n";
        dumpTable(table[key], path, out);
    }
    for (const auto& key : arrayTables) {
        const std::string path = prefix.empty() ? quoteKey(key) : prefix + "." + quoteKey(key);
        for (std::size_t i = 0; i < table[key].size(); ++i) {
            if (!out.empty()) out += "\n";
            out += "[[" + path + "]]\n";
            dumpTable(table[key][i], path, out);
        }
    }
}

} // namespace

Json Toml::parse(std::string_view text)
{
    Parser parser(text);
    return parser.parse();
}

Json Toml::parseFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw FormatError("Toml::parseFile: file nahi khuli: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return parse(buffer.str());
}

std::string Toml::dump(const Json& value)
{
    if (!value.isObject()) throw FormatError("Toml::dump: object chahiye");
    std::string out;
    dumpTable(value, "", out);
    return out;
}

} // namespace nova
