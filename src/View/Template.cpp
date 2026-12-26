// ============================================================
//  nova::Template — Blade-style template engine (parser + evaluator)
// ============================================================

#include <nova/View/Template.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include <nova/File/FileSystem.hpp>

namespace nova {

namespace {

// ---------- chhote helpers ----------

void skipSpace(const std::string& s, std::size_t& p)
{
    while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
}

std::string trimCopy(const std::string& text)
{
    std::size_t b = 0;
    std::size_t e = text.size();
    while (b < e && std::isspace(static_cast<unsigned char>(text[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(text[e - 1]))) --e;
    return text.substr(b, e - b);
}

bool truthy(const Json& v)
{
    if (v.isNull()) return false;
    if (v.isBoolean()) return v.toBool();
    if (v.isNumber()) return v.toDouble() != 0.0;
    if (v.isString()) return !v.asString().empty();
    return v.size() > 0;
}

std::string valueToString(const Json& v)
{
    if (v.isNull()) return "";
    if (v.isString()) return v.asString();
    if (v.isBoolean()) return v.toBool() ? "true" : "false";
    return v.dump();
}

double valueToNumber(const Json& v)
{
    if (v.isNumber()) return v.toDouble();
    if (v.isBoolean()) return v.toBool() ? 1.0 : 0.0;
    if (v.isString()) {
        try {
            return std::stod(v.asString());
        } catch (...) {
            return 0.0;
        }
    }
    return 0.0;
}

std::size_t valueSize(const Json& v)
{
    if (v.isString()) return v.asString().size();
    if (v.isArray() || v.isObject()) return v.size();
    return 0;
}

// ---------- C++ helpers registry ----------

std::map<std::string, Template::Helper>& helperRegistry()
{
    static std::map<std::string, Template::Helper> registry;
    return registry;
}

// @include recursion se bachne ke liye (thread-safe depth)
thread_local int gIncludeDepth = 0;

struct IncludeDepthGuard {
    IncludeDepthGuard()
    {
        if (++gIncludeDepth > 32) {
            --gIncludeDepth;
            throw TemplateError("Template: @include bahut gehra ho gaya (recursion?)");
        }
    }
    ~IncludeDepthGuard() { --gIncludeDepth; }
};

// ---------- expression parser ----------
//
//  Grammar:
//    or      := and ( '||' and )*
//    and     := not ( '&&' not )*
//    not     := '!' not | compare
//    compare := add ( ('=='|'!='|'<='|'>='|'<'|'>') add )?
//    add     := mul ( ('+'|'-') mul )*
//    mul     := unary ( ('*'|'/'|'%') unary )*
//    unary   := '-' unary | postfix
//    postfix := primary ( '.' ident | '[' expr ']' )*
//    primary := number | string | true | false | null | '$' ident
//             | ident '(' args ')' | '(' expr ')'

class ExpressionParser {
public:
    ExpressionParser(const std::string& text, const Json& context) : s_(text), ctx_(context) {}

    Json parse()
    {
        Json value = parseOr();
        skipSpace(s_, pos_);
        if (pos_ != s_.size()) {
            throw TemplateError("Template: expression samajh nahi aaya \"" + s_ + "\"");
        }
        return value;
    }

private:
    const std::string& s_;
    const Json& ctx_;
    std::size_t pos_ = 0;

    bool peek(const char* op)
    {
        skipSpace(s_, pos_);
        const std::size_t n = std::strlen(op);
        return s_.compare(pos_, n, op) == 0;
    }

    bool take(const char* op)
    {
        if (peek(op)) {
            pos_ += std::strlen(op);
            return true;
        }
        return false;
    }

    std::string readIdent()
    {
        skipSpace(s_, pos_);
        const std::size_t start = pos_;
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') ++pos_;
            else break;
        }
        return s_.substr(start, pos_ - start);
    }

    Json parseOr()
    {
        Json left = parseAnd();
        while (take("||")) {
            const Json right = parseAnd();
            left = Json(truthy(left) || truthy(right));
        }
        return left;
    }

    Json parseAnd()
    {
        Json left = parseNot();
        while (take("&&")) {
            const Json right = parseNot();
            left = Json(truthy(left) && truthy(right));
        }
        return left;
    }

    Json parseNot()
    {
        if (peek("!") && !peek("!=")) {
            pos_ += 1;
            return Json(!truthy(parseNot()));
        }
        return parseCompare();
    }

    Json parseCompare()
    {
        Json left = parseAdd();
        for (;;) {
            skipSpace(s_, pos_);
            if (take("==")) {
                left = Json(left == parseAdd());
            } else if (take("!=")) {
                left = Json(!(left == parseAdd()));
            } else if (take("<=")) {
                left = Json(left <= parseAdd());
            } else if (take(">=")) {
                left = Json(left >= parseAdd());
            } else if (take("<")) {
                left = Json(left < parseAdd());
            } else if (take(">")) {
                left = Json(left > parseAdd());
            } else {
                break;
            }
        }
        return left;
    }

    Json parseAdd()
    {
        Json left = parseMul();
        for (;;) {
            skipSpace(s_, pos_);
            if (take("+")) {
                const Json right = parseMul();
                if (left.isString() || right.isString()) {
                    left = Json(valueToString(left) + valueToString(right));
                } else if (left.isNumberInteger() && right.isNumberInteger()) {
                    left = Json(static_cast<long long>(left.toLong() + right.toLong()));
                } else {
                    left = Json(valueToNumber(left) + valueToNumber(right));
                }
            } else if (take("-")) {
                const Json right = parseMul();
                if (left.isNumberInteger() && right.isNumberInteger()) {
                    left = Json(static_cast<long long>(left.toLong() - right.toLong()));
                } else {
                    left = Json(valueToNumber(left) - valueToNumber(right));
                }
            } else {
                break;
            }
        }
        return left;
    }

    Json parseMul()
    {
        Json left = parseUnary();
        for (;;) {
            skipSpace(s_, pos_);
            if (take("*")) {
                const Json right = parseUnary();
                if (left.isNumberInteger() && right.isNumberInteger()) {
                    left = Json(static_cast<long long>(left.toLong() * right.toLong()));
                } else {
                    left = Json(valueToNumber(left) * valueToNumber(right));
                }
            } else if (take("/")) {
                const Json right = parseUnary();
                const double rv = valueToNumber(right);
                if (rv == 0.0) {
                    left = Json(0);
                } else if (left.isNumberInteger() && right.isNumberInteger() && right.toLong() != 0 &&
                           left.toLong() % right.toLong() == 0) {
                    left = Json(static_cast<long long>(left.toLong() / right.toLong()));
                } else {
                    left = Json(valueToNumber(left) / rv);
                }
            } else if (take("%")) {
                const Json right = parseUnary();
                const double rv = valueToNumber(right);
                if (rv == 0.0) {
                    left = Json(0);
                } else if (left.isNumberInteger() && right.isNumberInteger()) {
                    left = Json(static_cast<long long>(left.toLong() % right.toLong()));
                } else {
                    left = Json(std::fmod(valueToNumber(left), rv));
                }
            } else {
                break;
            }
        }
        return left;
    }

    Json parseUnary()
    {
        skipSpace(s_, pos_);
        if (pos_ < s_.size() && s_[pos_] == '-') {
            ++pos_;
            const Json value = parseUnary();
            if (value.isNumberInteger()) return Json(static_cast<long long>(-value.toLong()));
            return Json(-valueToNumber(value));
        }
        return parsePostfix();
    }

    Json parsePostfix()
    {
        Json value = parsePrimary();
        for (;;) {
            skipSpace(s_, pos_);
            if (pos_ < s_.size() && s_[pos_] == '.') {
                ++pos_;
                const std::string name = readIdent();
                if (name.empty()) throw TemplateError("Template: '.' ke baad naam chahiye");
                value = value[name];
            } else if (pos_ < s_.size() && s_[pos_] == '[') {
                ++pos_;
                const Json index = parseOr();
                skipSpace(s_, pos_);
                if (pos_ >= s_.size() || s_[pos_] != ']') {
                    throw TemplateError("Template: '[' band nahi hua");
                }
                ++pos_;
                if (index.isNumber()) {
                    const long long i = index.toLong();
                    if (i < 0) value = Json();
                    else value = value[static_cast<std::size_t>(i)];
                } else {
                    value = value[valueToString(index)];
                }
            } else {
                break;
            }
        }
        return value;
    }

    Json callFunction(const std::string& name, const std::vector<Json>& args)
    {
        const Json first = args.empty() ? Json() : args[0];
        if (name == "count" || name == "length" || name == "len" || name == "size") {
            return Json(static_cast<long long>(valueSize(first)));
        }
        if (name == "upper") {
            std::string text = valueToString(first);
            for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return Json(text);
        }
        if (name == "lower") {
            std::string text = valueToString(first);
            for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return Json(text);
        }
        if (name == "trim") {
            return Json(trimCopy(valueToString(first)));
        }
        if (name == "json") {
            return Json(first.dump());
        }
        if (name == "empty") {
            return Json(!truthy(first));
        }
        if (name == "string" || name == "str") {
            return Json(valueToString(first));
        }
        if (name == "int") {
            return Json(static_cast<long long>(valueToNumber(first)));
        }
        // user ke C++ helpers (Template::helper se register kiye hue)
        const auto& registry = helperRegistry();
        const auto it = registry.find(name);
        if (it != registry.end() && it->second) {
            return it->second(args);
        }
        throw TemplateError("Template: aisa function nahi hai: " + name + "()");
    }

    Json parsePrimary()
    {
        skipSpace(s_, pos_);
        if (pos_ >= s_.size()) {
            throw TemplateError("Template: expression adhoora hai \"" + s_ + "\"");
        }
        const char c = s_[pos_];

        if (c == '(') {
            ++pos_;
            const Json value = parseOr();
            skipSpace(s_, pos_);
            if (pos_ >= s_.size() || s_[pos_] != ')') {
                throw TemplateError("Template: '(' band nahi hua \"" + s_ + "\"");
            }
            ++pos_;
            return value;
        }

        if (c == '\'' || c == '"') {
            const char quote = c;
            ++pos_;
            std::string out;
            while (pos_ < s_.size() && s_[pos_] != quote) {
                if (s_[pos_] == '\\' && pos_ + 1 < s_.size()) {
                    ++pos_;
                    const char e = s_[pos_];
                    out += (e == 'n') ? '\n' : (e == 't') ? '\t' : e;
                } else {
                    out += s_[pos_];
                }
                ++pos_;
            }
            if (pos_ >= s_.size()) throw TemplateError("Template: string band nahi hui");
            ++pos_;
            return Json(out);
        }

        if (c == '$') {
            ++pos_;
            const std::string name = readIdent();
            if (name.empty()) throw TemplateError("Template: $ ke baad variable ka naam chahiye");
            return ctx_[name];
        }

        if (std::isdigit(static_cast<unsigned char>(c))) {
            const std::size_t start = pos_;
            bool isFloat = false;
            while (pos_ < s_.size() &&
                   (std::isdigit(static_cast<unsigned char>(s_[pos_])) || s_[pos_] == '.')) {
                if (s_[pos_] == '.') isFloat = true;
                ++pos_;
            }
            const std::string text = s_.substr(start, pos_ - start);
            if (isFloat) return Json(std::stod(text));
            return Json(static_cast<long long>(std::stoll(text)));
        }

        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            const std::string ident = readIdent();
            if (ident == "true") return Json(true);
            if (ident == "false") return Json(false);
            if (ident == "null") return Json();
            skipSpace(s_, pos_);
            if (pos_ < s_.size() && s_[pos_] == '(') {
                ++pos_;
                std::vector<Json> args;
                skipSpace(s_, pos_);
                if (pos_ < s_.size() && s_[pos_] == ')') {
                    ++pos_;
                } else {
                    for (;;) {
                        args.push_back(parseOr());
                        skipSpace(s_, pos_);
                        if (pos_ < s_.size() && s_[pos_] == ',') {
                            ++pos_;
                            continue;
                        }
                        if (pos_ < s_.size() && s_[pos_] == ')') {
                            ++pos_;
                            break;
                        }
                        throw TemplateError("Template: " + ident + "() ke arguments galat hain");
                    }
                }
                return callFunction(ident, args);
            }
            return ctx_[ident];
        }

        throw TemplateError(std::string("Template: expression me ajeeb character '") + c + "'");
    }
};

Json evaluateExpression(const std::string& expression, const Json& context)
{
    ExpressionParser parser(expression, context);
    return parser.parse();
}

// ---------- statement (@set, @for) ----------

void execStatement(const std::string& statement, Json& ctx)
{
    const std::string stmt = trimCopy(statement);
    if (stmt.empty() || stmt[0] != '$') {
        throw TemplateError("Template: statement '$name = ...' jaisa hona chahiye: \"" + stmt + "\"");
    }
    std::size_t pos = 1;
    std::string name;
    while (pos < stmt.size() && (std::isalnum(static_cast<unsigned char>(stmt[pos])) || stmt[pos] == '_')) {
        name += stmt[pos];
        ++pos;
    }
    if (name.empty()) throw TemplateError("Template: statement me variable ka naam nahi hai");
    skipSpace(stmt, pos);

    if (pos + 1 < stmt.size() && stmt[pos] == '+' && stmt[pos + 1] == '+') {
        ctx[name] = Json(static_cast<long long>(valueToNumber(ctx[name]) + 1));
        return;
    }
    if (pos + 1 < stmt.size() && stmt[pos] == '-' && stmt[pos + 1] == '-') {
        ctx[name] = Json(static_cast<long long>(valueToNumber(ctx[name]) - 1));
        return;
    }
    if (pos + 1 < stmt.size() && stmt[pos] == '+' && stmt[pos + 1] == '=') {
        const Json right = evaluateExpression(stmt.substr(pos + 2), ctx);
        const Json left = ctx[name];
        if (left.isNumberInteger() && right.isNumberInteger()) {
            ctx[name] = Json(static_cast<long long>(left.toLong() + right.toLong()));
        } else {
            ctx[name] = Json(valueToNumber(left) + valueToNumber(right));
        }
        return;
    }
    if (pos + 1 < stmt.size() && stmt[pos] == '-' && stmt[pos + 1] == '=') {
        const Json right = evaluateExpression(stmt.substr(pos + 2), ctx);
        const Json left = ctx[name];
        if (left.isNumberInteger() && right.isNumberInteger()) {
            ctx[name] = Json(static_cast<long long>(left.toLong() - right.toLong()));
        } else {
            ctx[name] = Json(valueToNumber(left) - valueToNumber(right));
        }
        return;
    }
    if (pos < stmt.size() && stmt[pos] == '=') {
        ctx[name] = evaluateExpression(stmt.substr(pos + 1), ctx);
        return;
    }
    throw TemplateError("Template: statement samajh nahi aaya: \"" + stmt + "\"");
}

// ---------- AST ----------

struct Node {
    enum class Kind { Text, Echo, RawEcho, JsonEcho, If, ForEach, For, While, Set, Include };
    Kind kind = Kind::Text;
    std::string text;                        // Text content / expression
    std::vector<std::string> conditions;     // If branches ("" = else)
    std::vector<std::vector<Node>> bodies;   // If branches / single body
    std::string varName;                     // ForEach item / For variable
    std::string keyName;                     // ForEach key (optional)
    std::string init;                        // For init statement
    std::string cond;                        // For / While condition
    std::string step;                        // For step statement
};

class TemplateParser {
public:
    explicit TemplateParser(const std::string& source) : src_(source) {}

    std::vector<Node> parse()
    {
        std::string stop;
        std::vector<Node> nodes = parseBlock({}, stop);
        if (!stop.empty()) throw TemplateError("Template: extra @" + stop);
        return nodes;
    }

private:
    const std::string& src_;
    std::size_t pos_ = 0;
    std::string lastArg_;

    bool startsWith(const char* text) const
    {
        const std::size_t n = std::strlen(text);
        return src_.compare(pos_, n, text) == 0;
    }

    // '(' ... ')' — quotes ke andar ke parens ignore
    std::string readArgument()
    {
        skipSpace(src_, pos_);
        if (pos_ >= src_.size() || src_[pos_] != '(') return "";
        ++pos_;
        std::string out;
        int depth = 1;
        char quote = 0;
        while (pos_ < src_.size() && depth > 0) {
            const char c = src_[pos_];
            if (quote != 0) {
                out += c;
                if (c == '\\' && pos_ + 1 < src_.size()) {
                    out += src_[pos_ + 1];
                    pos_ += 2;
                    continue;
                }
                if (c == quote) quote = 0;
                ++pos_;
                continue;
            }
            if (c == '\'' || c == '"') {
                quote = c;
                out += c;
                ++pos_;
                continue;
            }
            if (c == '(') {
                ++depth;
                out += c;
            } else if (c == ')') {
                --depth;
                if (depth > 0) out += c;
            } else {
                out += c;
            }
            ++pos_;
        }
        if (depth != 0) throw TemplateError("Template: directive ka '(' band nahi hua");
        return out;
    }

    std::vector<Node> parseBlock(const std::vector<std::string>& stops, std::string& stopOut)
    {
        std::vector<Node> nodes;
        std::string text;

        auto flushText = [&]() {
            if (!text.empty()) {
                Node node;
                node.kind = Node::Kind::Text;
                node.text = text;
                nodes.push_back(std::move(node));
                text.clear();
            }
        };

        while (pos_ < src_.size()) {
            // ---- comment: {{-- ... --}} ----
            if (startsWith("{{--")) {
                const std::size_t end = src_.find("--}}", pos_ + 4);
                if (end == std::string::npos) throw TemplateError("Template: {{-- comment band nahi hua");
                pos_ = end + 4;
                continue;
            }
            // ---- raw echo: {!! ... !!} ----
            if (startsWith("{!!")) {
                const std::size_t end = src_.find("!!}", pos_ + 3);
                if (end == std::string::npos) throw TemplateError("Template: {!! band nahi hua");
                flushText();
                Node node;
                node.kind = Node::Kind::RawEcho;
                node.text = trimCopy(src_.substr(pos_ + 3, end - pos_ - 3));
                nodes.push_back(std::move(node));
                pos_ = end + 3;
                continue;
            }
            // ---- echo: {{ ... }} ----
            if (startsWith("{{")) {
                const std::size_t end = src_.find("}}", pos_ + 2);
                if (end == std::string::npos) throw TemplateError("Template: {{ band nahi hua");
                flushText();
                Node node;
                node.kind = Node::Kind::Echo;
                node.text = trimCopy(src_.substr(pos_ + 2, end - pos_ - 2));
                nodes.push_back(std::move(node));
                pos_ = end + 2;
                continue;
            }
            // ---- directive: @word / @word(...) ----
            if (src_[pos_] == '@' && pos_ + 1 < src_.size() &&
                std::isalpha(static_cast<unsigned char>(src_[pos_ + 1]))) {
                pos_++;
                std::string word;
                while (pos_ < src_.size() &&
                       (std::isalnum(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_')) {
                    word += src_[pos_];
                    ++pos_;
                }
                // '@@' -> literal '@' (email jaise text ke liye)
                if (word.empty()) {
                    text += '@';
                    continue;
                }
                std::string arg;
                const std::size_t afterWord = pos_;
                skipSpace(src_, pos_);
                if (pos_ < src_.size() && src_[pos_] == '(') {
                    arg = readArgument();
                } else {
                    pos_ = afterWord;      // "@else no" me space text ka hissa hai
                }

                if (std::find(stops.begin(), stops.end(), word) != stops.end()) {
                    stopOut = word;
                    lastArg_ = arg;
                    flushText();
                    return nodes;
                }

                flushText();

                if (word == "if") {
                    Node node;
                    node.kind = Node::Kind::If;
                    node.conditions.push_back(arg);
                    for (;;) {
                        std::string stop;
                        std::vector<Node> body = parseBlock({"elseif", "else", "endif"}, stop);
                        node.bodies.push_back(std::move(body));
                        if (stop == "elseif") {
                            node.conditions.push_back(lastArg_);
                            continue;
                        }
                        if (stop == "else") {
                            node.conditions.push_back("");
                            std::string endStop;
                            node.bodies.push_back(parseBlock({"endif"}, endStop));
                            if (endStop != "endif") {
                                throw TemplateError("Template: @if band nahi hua (@endif missing)");
                            }
                            break;
                        }
                        if (stop == "endif") break;
                        throw TemplateError("Template: @if band nahi hua (@endif missing)");
                    }
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "foreach") {
                    Node node;
                    node.kind = Node::Kind::ForEach;
                    const std::size_t asPos = arg.find(" as ");
                    if (asPos == std::string::npos) {
                        throw TemplateError("Template: @foreach me 'as' chahiye: @foreach($items as $item)");
                    }
                    node.text = trimCopy(arg.substr(0, asPos));
                    std::string target = trimCopy(arg.substr(asPos + 4));
                    const std::size_t arrow = target.find("=>");
                    if (arrow != std::string::npos) {
                        node.keyName = trimCopy(target.substr(0, arrow));
                        node.varName = trimCopy(target.substr(arrow + 2));
                    } else {
                        node.varName = target;
                    }
                    if (!node.varName.empty() && node.varName[0] == '$') node.varName = node.varName.substr(1);
                    if (!node.keyName.empty() && node.keyName[0] == '$') node.keyName = node.keyName.substr(1);
                    if (node.varName.empty()) throw TemplateError("Template: @foreach me variable ka naam nahi hai");

                    std::string stop;
                    node.bodies.push_back(parseBlock({"endforeach"}, stop));
                    if (stop != "endforeach") throw TemplateError("Template: @foreach band nahi hua (@endforeach missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "for") {
                    Node node;
                    node.kind = Node::Kind::For;
                    const std::size_t s1 = arg.find(';');
                    const std::size_t s2 = (s1 == std::string::npos) ? std::string::npos : arg.find(';', s1 + 1);
                    if (s1 == std::string::npos || s2 == std::string::npos) {
                        throw TemplateError("Template: @for me teen hisse chahiye: @for($i = 0; $i < 3; $i++)");
                    }
                    node.init = trimCopy(arg.substr(0, s1));
                    node.cond = trimCopy(arg.substr(s1 + 1, s2 - s1 - 1));
                    node.step = trimCopy(arg.substr(s2 + 1));
                    std::string stop;
                    node.bodies.push_back(parseBlock({"endfor"}, stop));
                    if (stop != "endfor") throw TemplateError("Template: @for band nahi hua (@endfor missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "while") {
                    Node node;
                    node.kind = Node::Kind::While;
                    node.cond = arg;
                    std::string stop;
                    node.bodies.push_back(parseBlock({"endwhile"}, stop));
                    if (stop != "endwhile") throw TemplateError("Template: @while band nahi hua (@endwhile missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "set") {
                    Node node;
                    node.kind = Node::Kind::Set;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "include") {
                    Node node;
                    node.kind = Node::Kind::Include;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "json") {
                    Node node;
                    node.kind = Node::Kind::JsonEcho;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                throw TemplateError("Template: aisa directive nahi hai: @" + word);
            }

            text += src_[pos_];
            ++pos_;
        }

        flushText();
        return nodes;
    }
};

// ---------- render ----------

std::string escapeHtml(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += c; break;
        }
    }
    return out;
}

void renderNodes(const std::vector<Node>& nodes, Json& ctx, std::string& out,
                 const Template& tpl, int depth);

void renderBody(const std::vector<Node>& body, Json& ctx, std::string& out,
                const Template& tpl, int depth)
{
    renderNodes(body, ctx, out, tpl, depth);
}

void renderNodes(const std::vector<Node>& nodes, Json& ctx, std::string& out,
                 const Template& tpl, int depth)
{
    for (const Node& node : nodes) {
        switch (node.kind) {
            case Node::Kind::Text:
                out += node.text;
                break;
            case Node::Kind::Echo: {
                const std::string text = valueToString(evaluateExpression(node.text, ctx));
                out += tpl.escapeEnabled() ? escapeHtml(text) : text;
                break;
            }
            case Node::Kind::RawEcho:
                out += valueToString(evaluateExpression(node.text, ctx));
                break;
            case Node::Kind::JsonEcho:
                out += evaluateExpression(node.text, ctx).dump();
                break;
            case Node::Kind::If: {
                for (std::size_t i = 0; i < node.conditions.size() && i < node.bodies.size(); ++i) {
                    if (node.conditions[i].empty() || truthy(evaluateExpression(node.conditions[i], ctx))) {
                        renderBody(node.bodies[i], ctx, out, tpl, depth);
                        break;
                    }
                }
                break;
            }
            case Node::Kind::ForEach: {
                const Json collection = evaluateExpression(node.text, ctx);
                const bool hadVar = ctx.contains(node.varName);
                const Json oldVar = hadVar ? ctx[node.varName] : Json();
                const bool hadKey = !node.keyName.empty() && ctx.contains(node.keyName);
                const Json oldKey = hadKey ? ctx[node.keyName] : Json();
                const bool hadLoop = ctx.contains("loop");
                const Json oldLoop = hadLoop ? ctx["loop"] : Json();

                if (collection.isArray()) {
                    const std::size_t total = collection.size();
                    for (std::size_t i = 0; i < total; ++i) {
                        ctx[node.varName] = collection[i];
                        Json loop = Json::object();
                        loop["index"] = static_cast<long long>(i + 1);
                        loop["index0"] = static_cast<long long>(i);
                        loop["first"] = (i == 0);
                        loop["last"] = (i + 1 == total);
                        loop["count"] = static_cast<long long>(total);
                        ctx["loop"] = loop;
                        if (!node.keyName.empty()) ctx[node.keyName] = static_cast<long long>(i);
                        renderBody(node.bodies[0], ctx, out, tpl, depth);
                    }
                } else if (collection.isObject()) {
                    const auto items = collection.items();
                    const std::size_t total = items.size();
                    for (std::size_t i = 0; i < total; ++i) {
                        if (!node.keyName.empty()) {
                            ctx[node.keyName] = items[i].first;
                            ctx[node.varName] = items[i].second;
                        } else {
                            ctx[node.varName] = items[i].second;
                        }
                        Json loop = Json::object();
                        loop["index"] = static_cast<long long>(i + 1);
                        loop["index0"] = static_cast<long long>(i);
                        loop["first"] = (i == 0);
                        loop["last"] = (i + 1 == total);
                        loop["count"] = static_cast<long long>(total);
                        ctx["loop"] = loop;
                        renderBody(node.bodies[0], ctx, out, tpl, depth);
                    }
                }

                if (hadVar) ctx[node.varName] = oldVar; else ctx.erase(node.varName);
                if (!node.keyName.empty()) {
                    if (hadKey) ctx[node.keyName] = oldKey; else ctx.erase(node.keyName);
                }
                if (hadLoop) ctx["loop"] = oldLoop; else ctx.erase("loop");
                break;
            }
            case Node::Kind::For: {
                execStatement(node.init, ctx);
                int guard = 0;
                while (truthy(evaluateExpression(node.cond, ctx))) {
                    if (++guard > 100000) throw TemplateError("Template: @for bahut lamba chal raha hai (infinite loop?)");
                    renderBody(node.bodies[0], ctx, out, tpl, depth);
                    execStatement(node.step, ctx);
                }
                break;
            }
            case Node::Kind::While: {
                int guard = 0;
                while (truthy(evaluateExpression(node.cond, ctx))) {
                    if (++guard > 100000) throw TemplateError("Template: @while bahut lamba chal raha hai (infinite loop?)");
                    renderBody(node.bodies[0], ctx, out, tpl, depth);
                }
                break;
            }
            case Node::Kind::Set:
                execStatement(node.text, ctx);
                break;
            case Node::Kind::Include: {
                const std::string name = valueToString(evaluateExpression(node.text, ctx));
                out += tpl.renderNamed(name, ctx);
                break;
            }
        }
    }
}

} // namespace

// ============================================================
//  Template
// ============================================================

Template::Template() = default;

Template::Template(const std::string& directory) : path_(directory) {}

Template& Template::setPath(const std::string& directory)
{
    path_ = directory;
    return *this;
}

const std::string& Template::path() const
{
    return path_;
}

Template& Template::setExtension(const std::string& extension)
{
    extensions_.clear();
    if (!extension.empty()) extensions_.push_back(extension);
    return *this;
}

Template& Template::setExtensions(const std::vector<std::string>& list)
{
    extensions_ = list;
    return *this;
}

const std::vector<std::string>& Template::extensions() const
{
    return extensions_;
}

const std::string& Template::extension() const
{
    static const std::string empty;
    return extensions_.empty() ? empty : extensions_.front();
}

std::vector<std::string> Template::defaultExtensions()
{
    return {".nova", ".tpl", ".html"};
}

Template& Template::setEscape(bool on)
{
    escape_ = on;
    return *this;
}

bool Template::escapeEnabled() const
{
    return escape_;
}

std::string Template::filePath(const std::string& name) const
{
    const std::string prefix = path_.empty() ? std::string() : path_ + "/";

    // naam me pehle se koi extension hai? ("home.nova" / "home.tpl" / "home.html")
    for (const std::string& ext : extensions_) {
        if (!ext.empty() && name.size() >= ext.size() &&
            name.compare(name.size() - ext.size(), ext.size(), ext) == 0) {
            return prefix + name;
        }
    }

    // jo file pehle mile wahi lo (search order: .nova, .tpl, .html)
    for (const std::string& ext : extensions_) {
        if (FileSystem::exists(prefix + name + ext)) return prefix + name + ext;
    }

    // kuch nahi mila -> main (pehla) extension ke saath path batao
    const std::string mainExt = extensions_.empty() ? std::string() : extensions_.front();
    return prefix + name + mainExt;
}

bool Template::exists(const std::string& name) const
{
    return FileSystem::exists(filePath(name));
}

std::string Template::render(const std::string& source, const Json& data) const
{
    TemplateParser parser(source);
    const std::vector<Node> nodes = parser.parse();

    Json ctx = data.isObject() ? data : Json::object();
    std::string out;
    renderNodes(nodes, ctx, out, *this, 0);
    return out;
}

std::string Template::renderFile(const std::string& file, const Json& data) const
{
    if (!FileSystem::exists(file)) {
        throw TemplateError("Template: file nahi mili \"" + file + "\"");
    }
    return render(FileSystem::readAll(file), data);
}

std::string Template::renderNamed(const std::string& name, const Json& data) const
{
    IncludeDepthGuard guard;
    return renderFile(filePath(name), data);
}

// ============================================================
//  C++ helpers / expression API
// ============================================================

void Template::helper(const std::string& name, Helper fn)
{
    helperRegistry()[name] = std::move(fn);
}

bool Template::hasHelper(const std::string& name)
{
    return helperRegistry().find(name) != helperRegistry().end();
}

void Template::clearHelpers()
{
    helperRegistry().clear();
}

Json Template::evaluate(const std::string& expression, const Json& data)
{
    const Json ctx = data.isObject() ? data : Json::object();
    return evaluateExpression(expression, ctx);
}

std::string Template::evaluateText(const std::string& expression, const Json& data, bool escape)
{
    const std::string text = valueToString(evaluateExpression(expression, data));
    return escape ? escapeHtml(text) : text;
}

std::string Template::text(const Json& value)
{
    return valueToString(value);
}

// ============================================================
//  static helpers
// ============================================================

std::string Template::escape(const std::string& text)
{
    return escapeHtml(text);
}

std::string Template::unescape(const std::string& text)
{
    std::string out = text;
    struct Pair { const char* from; const char* to; };
    static const Pair pairs[] = {
        {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&amp;", "&"}
    };
    for (const auto& p : pairs) {
        std::size_t pos = 0;
        const std::string from = p.from;
        const std::string to = p.to;
        while ((pos = out.find(from, pos)) != std::string::npos) {
            out.replace(pos, from.size(), to);
            pos += to.size();
        }
    }
    return out;
}

bool Template::validate(const std::string& source, std::string* error)
{
    try {
        TemplateParser parser(source);
        (void)parser.parse();
        return true;
    } catch (const std::exception& e) {
        if (error != nullptr) *error = e.what();
        return false;
    }
}

std::vector<std::string> Template::variables(const std::string& source)
{
    std::vector<std::string> out;
    for (std::size_t i = 0; i + 1 < source.size(); ++i) {
        if (source[i] != '$') continue;
        if (!std::isalpha(static_cast<unsigned char>(source[i + 1])) && source[i + 1] != '_') continue;
        std::size_t end = i + 1;
        while (end < source.size() &&
               (std::isalnum(static_cast<unsigned char>(source[end])) || source[end] == '_')) {
            ++end;
        }
        const std::string name = source.substr(i + 1, end - i - 1);
        if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
        i = end - 1;
    }
    return out;
}

std::string Template::stripComments(const std::string& source)
{
    std::string out;
    std::size_t pos = 0;
    while (pos < source.size()) {
        const std::size_t start = source.find("{{--", pos);
        if (start == std::string::npos) {
            out += source.substr(pos);
            break;
        }
        out += source.substr(pos, start - pos);
        const std::size_t end = source.find("--}}", start + 4);
        if (end == std::string::npos) break;
        pos = end + 4;
    }
    return out;
}

bool Template::hasDirective(const std::string& source, const std::string& directive)
{
    const std::string needle = "@" + directive;
    std::size_t pos = 0;
    while ((pos = source.find(needle, pos)) != std::string::npos) {
        const std::size_t after = pos + needle.size();
        const bool boundary = after >= source.size() ||
                              (!std::isalnum(static_cast<unsigned char>(source[after])) && source[after] != '_');
        if (boundary) return true;
        pos = after;
    }
    return false;
}

} // namespace nova
