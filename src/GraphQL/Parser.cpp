#include <nova/GraphQL/Parser.hpp>

#include <cstdlib>
#include <cstddef>

namespace nova {
namespace GraphQL {

// ============================================================
//  Document
// ============================================================

const FragmentDef* Document::findFragment(const std::string& name) const
{
    for (const FragmentDef& f : fragments) {
        if (f.name == name) return &f;
    }
    return nullptr;
}

const Operation* Document::findOperation(const std::string& name) const
{
    for (const Operation& o : operations) {
        if (o.name == name) return &o;
    }
    return nullptr;
}

namespace {

// ---- ek token ----
struct Token {
    enum class Type { End, Name, Int, Float, String, Punct };
    Type type = Type::End;
    std::string text;
    std::size_t pos = 0;
};

bool isNameStart(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}
bool isNameChar(char c)
{
    return isNameStart(c) || (c >= '0' && c <= '9');
}
bool isDigit(char c)
{
    return c >= '0' && c <= '9';
}

// \uXXXX -> UTF-8
void appendUtf8(std::string& out, unsigned int cp)
{
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// ---- lexer + parser ek hi class me (chhota rakhne ke liye) ----
class ParserImpl {
private:
    std::string src;
    std::size_t i = 0;
    Token cur;

    // nesting cap — GraphQL query attacker-controlled request body hota hai, aur
    // "{{{{..." / "[[[[" parser ko stack overflow kara deta tha (executor ka
    // depth > 32 check parse ke BAAD chalta hai, isliye parser me hi rokna padta hai)
    static const int kMaxDepth = 64;
    int depth_ = 0;

    void enterDepth()
    {
        if (++depth_ > kMaxDepth) fail("nesting bahut gehra hai (max 64)");
    }
    void leaveDepth() { --depth_; }

    // har recursive level par ek guard — exception par bhi depth wapas ho jati hai
    struct DepthGuard {
        ParserImpl& parser;
        explicit DepthGuard(ParserImpl& owner) : parser(owner) { parser.enterDepth(); }
        ~DepthGuard() { parser.leaveDepth(); }
        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;
    };

    [[noreturn]] void fail(const std::string& message) const
    {
        throw Error("GraphQL syntax error: " + message + " (at position " +
                    std::to_string(cur.pos) + ")");
    }

    void skipIgnored()
    {
        while (i < src.size()) {
            const char c = src[i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',' || c == '\f' ||
                c == '\v') {
                ++i;
            } else if (c == '#') {
                while (i < src.size() && src[i] != '\n') ++i;
            } else if (static_cast<unsigned char>(c) == 0xEF && i + 2 < src.size() &&
                       static_cast<unsigned char>(src[i + 1]) == 0xBB &&
                       static_cast<unsigned char>(src[i + 2]) == 0xBF) {
                i += 3;      // BOM
            } else {
                break;
            }
        }
    }

    std::string readString()
    {
        // opening " pe khada hai
        ++i;
        std::string out;
        while (true) {
            if (i >= src.size()) fail("unterminated string");
            const char c = src[i++];
            if (c == '"') break;
            if (c == '\n') fail("unterminated string");
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (i >= src.size()) fail("unterminated string escape");
            const char e = src[i++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (i + 4 > src.size()) fail("bad \\u escape");
                    unsigned int cp = 0;
                    for (int k = 0; k < 4; ++k) {
                        const char h = src[i + static_cast<std::size_t>(k)];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= static_cast<unsigned int>(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned int>(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned int>(h - 'A' + 10);
                        else fail("bad \\u escape");
                    }
                    i += 4;
                    // surrogate pair
                    if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= src.size() && src[i] == '\\' &&
                        src[i + 1] == 'u') {
                        unsigned int lo = 0;
                        bool ok = true;
                        for (int k = 0; k < 4; ++k) {
                            const char h = src[i + 2 + static_cast<std::size_t>(k)];
                            lo <<= 4;
                            if (h >= '0' && h <= '9') lo |= static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') lo |= static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') lo |= static_cast<unsigned int>(h - 'A' + 10);
                            else ok = false;
                        }
                        if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            i += 6;
                        }
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: fail("unknown escape sequence");
            }
        }
        return out;
    }

    Token next()
    {
        skipIgnored();
        Token t;
        t.pos = i;
        if (i >= src.size()) {
            t.type = Token::Type::End;
            return t;
        }
        const char c = src[i];
        if (isNameStart(c)) {
            const std::size_t start = i;
            while (i < src.size() && isNameChar(src[i])) ++i;
            t.type = Token::Type::Name;
            t.text = src.substr(start, i - start);
            return t;
        }
        if (isDigit(c) || c == '-') {
            const std::size_t start = i;
            bool isFloat = false;
            if (src[i] == '-') ++i;
            if (i >= src.size() || !isDigit(src[i])) fail("bad number");
            while (i < src.size() && isDigit(src[i])) ++i;
            if (i < src.size() && src[i] == '.') {
                isFloat = true;
                ++i;
                if (i >= src.size() || !isDigit(src[i])) fail("bad number");
                while (i < src.size() && isDigit(src[i])) ++i;
            }
            if (i < src.size() && (src[i] == 'e' || src[i] == 'E')) {
                isFloat = true;
                ++i;
                if (i < src.size() && (src[i] == '+' || src[i] == '-')) ++i;
                if (i >= src.size() || !isDigit(src[i])) fail("bad number");
                while (i < src.size() && isDigit(src[i])) ++i;
            }
            t.type = isFloat ? Token::Type::Float : Token::Type::Int;
            t.text = src.substr(start, i - start);
            return t;
        }
        if (c == '"') {
            t.type = Token::Type::String;
            t.text = readString();
            return t;
        }
        if (c == '.' && i + 2 < src.size() && src[i + 1] == '.' && src[i + 2] == '.') {
            i += 3;
            t.type = Token::Type::Punct;
            t.text = "...";
            return t;
        }
        static const char* kPunct = "!$&():=@[]{|}";
        for (const char* p = kPunct; *p; ++p) {
            if (*p == c) {
                ++i;
                t.type = Token::Type::Punct;
                t.text = std::string(1, c);
                return t;
            }
        }
        fail(std::string("unexpected character '") + c + "'");
    }

    void advance() { cur = next(); }

    bool isPunct(const char* p) const
    {
        return cur.type == Token::Type::Punct && cur.text == p;
    }
    bool isName(const char* n) const
    {
        return cur.type == Token::Type::Name && cur.text == n;
    }
    bool atEnd() const { return cur.type == Token::Type::End; }

    void expectPunct(const char* p)
    {
        if (!isPunct(p)) fail(std::string("expected '") + p + "'");
        advance();
    }

    std::string expectName(const char* what)
    {
        if (cur.type != Token::Type::Name) fail(std::string("expected ") + what);
        std::string s = cur.text;
        advance();
        return s;
    }

public:
    explicit ParserImpl(const std::string& source) : src(source) {}

    Document parseDocument()
    {
        Document doc;
        advance();
        while (!atEnd()) {
            if (isPunct("{")) {
                Operation op;
                op.type = "query";
                op.selections = parseSelectionSet();
                doc.operations.push_back(op);
            } else if (isName("query") || isName("mutation") || isName("subscription")) {
                doc.operations.push_back(parseOperation());
            } else if (isName("fragment")) {
                doc.fragments.push_back(parseFragment());
            } else {
                fail("expected query, mutation, fragment or '{'");
            }
        }
        if (doc.operations.empty()) fail("document has no operation");
        return doc;
    }

private:
    Operation parseOperation()
    {
        Operation op;
        op.type = cur.text;
        advance();
        if (cur.type == Token::Type::Name) {
            op.name = cur.text;
            advance();
        }
        if (isPunct("(")) op.variables = parseVariableDefs();
        op.directives = parseDirectives();
        op.selections = parseSelectionSet();
        return op;
    }

    std::vector<VariableDef> parseVariableDefs()
    {
        std::vector<VariableDef> out;
        expectPunct("(");
        while (!isPunct(")")) {
            if (atEnd()) fail("unterminated variable definitions");
            expectPunct("$");
            VariableDef v;
            v.name = expectName("variable name");
            expectPunct(":");
            v.type = parseType();
            if (isPunct("=")) {
                advance();
                v.hasDefault = true;
                v.defaultValue = parseValue();
            }
            out.push_back(v);
        }
        expectPunct(")");
        return out;
    }

    TypeRef parseType()
    {
        DepthGuard guard(*this);
        TypeRef t;
        if (isPunct("[")) {
            advance();
            TypeRef inner = parseType();
            expectPunct("]");
            t = TypeRef::list(inner);
        } else {
            t = TypeRef::named(expectName("type name"));
        }
        if (isPunct("!")) {
            advance();
            t = TypeRef::nonNull(t);
        }
        return t;
    }

    FragmentDef parseFragment()
    {
        FragmentDef f;
        advance();   // "fragment"
        f.name = expectName("fragment name");
        if (!isName("on")) fail("expected 'on' after fragment name");
        advance();
        f.typeCondition = expectName("type name");
        f.directives = parseDirectives();
        f.selections = parseSelectionSet();
        return f;
    }

    std::vector<Selection> parseSelectionSet()
    {
        DepthGuard guard(*this);
        std::vector<Selection> out;
        expectPunct("{");
        if (isPunct("}")) fail("empty selection set");
        while (!isPunct("}")) {
            if (atEnd()) fail("unterminated selection set");
            out.push_back(parseSelection());
        }
        expectPunct("}");
        return out;
    }

    Selection parseSelection()
    {
        if (isPunct("...")) {
            advance();
            Selection sel;
            if (isName("on")) {
                advance();
                sel.kind = Selection::Kind::InlineFragment;
                sel.typeCondition = expectName("type name");
            } else if (cur.type == Token::Type::Name) {
                sel.kind = Selection::Kind::FragmentSpread;
                sel.name = cur.text;
                advance();
                sel.directives = parseDirectives();
                return sel;
            } else {
                sel.kind = Selection::Kind::InlineFragment;   // ... { } (bina condition)
            }
            sel.directives = parseDirectives();
            sel.selections = parseSelectionSet();
            return sel;
        }

        Selection sel;
        sel.kind = Selection::Kind::Field;
        std::string first = expectName("field name");
        if (isPunct(":")) {
            advance();
            sel.alias = first;
            sel.name = expectName("field name");
        } else {
            sel.name = first;
        }
        if (isPunct("(")) sel.args = parseArguments();
        sel.directives = parseDirectives();
        if (isPunct("{")) sel.selections = parseSelectionSet();
        return sel;
    }

    std::vector<Argument> parseArguments()
    {
        std::vector<Argument> out;
        expectPunct("(");
        while (!isPunct(")")) {
            if (atEnd()) fail("unterminated arguments");
            Argument a;
            a.name = expectName("argument name");
            expectPunct(":");
            a.value = parseValue();
            out.push_back(a);
        }
        expectPunct(")");
        return out;
    }

    std::vector<Directive> parseDirectives()
    {
        std::vector<Directive> out;
        while (isPunct("@")) {
            advance();
            Directive d;
            d.name = expectName("directive name");
            if (isPunct("(")) d.args = parseArguments();
            out.push_back(d);
        }
        return out;
    }

    Value parseValue()
    {
        DepthGuard guard(*this);
        Value v;
        if (isPunct("$")) {
            advance();
            v.kind = Value::Kind::Variable;
            v.text = expectName("variable name");
            return v;
        }
        if (cur.type == Token::Type::String) {
            v.kind = Value::Kind::String;
            v.text = cur.text;
            advance();
            return v;
        }
        if (cur.type == Token::Type::Int) {
            v.kind = Value::Kind::Int;
            v.text = cur.text;
            advance();
            return v;
        }
        if (cur.type == Token::Type::Float) {
            v.kind = Value::Kind::Float;
            v.text = cur.text;
            advance();
            return v;
        }
        if (cur.type == Token::Type::Name) {
            if (cur.text == "true" || cur.text == "false") {
                v.kind = Value::Kind::Boolean;
                v.boolValue = (cur.text == "true");
                v.text = cur.text;
                advance();
                return v;
            }
            if (cur.text == "null") {
                v.kind = Value::Kind::Null;
                advance();
                return v;
            }
            v.kind = Value::Kind::Enum;
            v.text = cur.text;
            advance();
            return v;
        }
        if (isPunct("[")) {
            advance();
            v.kind = Value::Kind::List;
            while (!isPunct("]")) {
                if (atEnd()) fail("unterminated list value");
                v.list.push_back(parseValue());
            }
            expectPunct("]");
            return v;
        }
        if (isPunct("{")) {
            advance();
            v.kind = Value::Kind::Object;
            while (!isPunct("}")) {
                if (atEnd()) fail("unterminated object value");
                const std::string key = expectName("field name");
                expectPunct(":");
                v.object.push_back({key, parseValue()});
            }
            expectPunct("}");
            return v;
        }
        fail("expected a value");
    }
};

} // namespace

// ============================================================
//  parse / tryParse
// ============================================================

Document parse(const std::string& source)
{
    ParserImpl p(source);
    return p.parseDocument();
}

bool tryParse(const std::string& source, Document& out, std::string* errorMessage)
{
    if (errorMessage) errorMessage->clear();
    try {
        out = parse(source);
        return true;
    } catch (const Error& e) {
        if (errorMessage) *errorMessage = e.what();
        return false;
    }
}

} // namespace GraphQL
} // namespace nova
