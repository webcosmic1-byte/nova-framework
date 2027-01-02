// ============================================================
//  nova::Template — Blade-style template engine (parser + evaluator)
// ============================================================

#include <nova/View/Template.hpp>

#include <algorithm>
#include <atomic>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <cctype>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include <nova/File/FileSystem.hpp>
#include <nova/Log.hpp>
#include <nova/Uuid.hpp>

// nova::Live directives (@live / @this / @script / ... ) — engine sirf
// halka header dekhta hai, asli kaam src/Live/Directives.cpp me hai.
#include <nova/Live/Directives.hpp>

namespace nova {

namespace {

// ---------- chhote helpers ----------

void skipSpace(const std::string& s, std::size_t& p)
{
    while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
}

// sirf ek hi line ke space/tab — newline paar nahi karta
// (directive ke baad '(' dhoondhte waqt chahiye: @endif\n(world) ka (world) arg nahi hai)
void skipInlineSpace(const std::string& s, std::size_t& p)
{
    while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
}

// long long arithmetic — signed overflow UB hai, isliye checked helpers.
// Portable (MSVC par __builtin_*_overflow nahi hote), isliye limits se check karte hain.
bool checkedAdd(long long a, long long b, long long& out)
{
    const long long maxV = std::numeric_limits<long long>::max();
    const long long minV = std::numeric_limits<long long>::min();
    if ((b > 0 && a > maxV - b) || (b < 0 && a < minV - b)) { return false; }
    out = a + b;
    return true;
}

bool checkedSub(long long a, long long b, long long& out)
{
    const long long maxV = std::numeric_limits<long long>::max();
    const long long minV = std::numeric_limits<long long>::min();
    if ((b < 0 && a > maxV + b) || (b > 0 && a < minV + b)) { return false; }
    out = a - b;
    return true;
}

bool checkedMul(long long a, long long b, long long& out)
{
    const long long maxV = std::numeric_limits<long long>::max();
    const long long minV = std::numeric_limits<long long>::min();
    if (a == 0 || b == 0) {
        out = 0;
        return true;
    }
    if ((a == -1 && b == minV) || (b == -1 && a == minV)) { return false; }
    if (a > 0) {
        if (b > 0) {
            if (a > maxV / b) { return false; }
        } else if (b < minV / a) {
            return false;
        }
    } else if (b > 0) {
        if (a < minV / b) { return false; }
    } else if (b < maxV / a) {
        return false;      // dono negative -> product positive
    }
    out = a * b;
    return true;
}

// LLONG_MIN / -1 aur LLONG_MIN % -1 bhi UB hai
bool isIntDivOverflow(long long a, long long b)
{
    return a == std::numeric_limits<long long>::min() && b == -1;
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

// Json value -> long long, bina UB ke (double bahut bada / NaN ho to false)
bool valueToLongChecked(const Json& v, long long& out)
{
    if (v.isNumberInteger()) {
        try {
            out = v.toLong();
            return true;
        } catch (const JsonError&) {
            return false;
        }
    }
    const double d = valueToNumber(v);
    if (!std::isfinite(d)) return false;
    if (d < -9223372036854775808.0 || d >= 9223372036854775808.0) return false;
    out = static_cast<long long>(d);
    return true;
}

// array index: sirf poora integer (1.5 / NaN / bahut bada -> false)
bool indexToInt(const Json& v, long long& out)
{
    if (v.isNumberFloat()) {
        const double d = v.toDouble();
        if (!std::isfinite(d) || std::floor(d) != d) return false;
    }
    return valueToLongChecked(v, out);
}

// ---------- C++ helpers registry ----------

std::map<std::string, Template::Helper>& helperRegistry()
{
    static std::map<std::string, Template::Helper> registry;
    return registry;
}

// helper registry process-global hai aur server worker pool se padha jata hai — lock zaroori
std::mutex& helperMutex()
{
    static std::mutex m;
    return m;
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
        Json value = parseOr(true);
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

    Json parseOr(bool eval)
    {
        Json left = parseAnd(eval);
        while (take("||")) {
            // short-circuit: left sach ho to RHS evaluate hi nahi hota (Blade/PHP jaisa)
            const bool needRight = eval && !truthy(left);
            const Json right = parseAnd(needRight);
            if (eval) left = Json(truthy(left) || truthy(right));
        }
        return left;
    }

    Json parseAnd(bool eval)
    {
        Json left = parseNot(eval);
        while (take("&&")) {
            const bool needRight = eval && truthy(left);
            const Json right = parseNot(needRight);
            if (eval) left = Json(truthy(left) && truthy(right));
        }
        return left;
    }

    Json parseNot(bool eval)
    {
        if (peek("!") && !peek("!=")) {
            pos_ += 1;
            const Json inner = parseNot(eval);
            return eval ? Json(!truthy(inner)) : Json();
        }
        return parseCompare(eval);
    }

    Json parseCompare(bool eval)
    {
        Json left = parseAdd(eval);
        for (;;) {
            skipSpace(s_, pos_);
            if (take("==")) {
                const Json right = parseAdd(eval);
                if (eval) left = Json(left == right);
            } else if (take("!=")) {
                const Json right = parseAdd(eval);
                if (eval) left = Json(!(left == right));
            } else if (take("<=")) {
                const Json right = parseAdd(eval);
                if (eval) left = Json(left <= right);
            } else if (take(">=")) {
                const Json right = parseAdd(eval);
                if (eval) left = Json(left >= right);
            } else if (take("<")) {
                const Json right = parseAdd(eval);
                if (eval) left = Json(left < right);
            } else if (take(">")) {
                const Json right = parseAdd(eval);
                if (eval) left = Json(left > right);
            } else {
                break;
            }
        }
        return left;
    }

    Json parseAdd(bool eval)
    {
        Json left = parseMul(eval);
        for (;;) {
            skipSpace(s_, pos_);
            if (take("+")) {
                const Json right = parseMul(eval);
                if (!eval) continue;
                if (left.isString() || right.isString()) {
                    left = Json(valueToString(left) + valueToString(right));
                } else if (left.isNumberInteger() && right.isNumberInteger()) {
                    long long sum = 0;
                    if (!checkedAdd(left.toLong(), right.toLong(), sum)) {
                        throw TemplateError("Template: integer overflow (+): " + s_);
                    }
                    left = Json(sum);
                } else {
                    left = Json(valueToNumber(left) + valueToNumber(right));
                }
            } else if (take("-")) {
                const Json right = parseMul(eval);
                if (!eval) continue;
                if (left.isNumberInteger() && right.isNumberInteger()) {
                    long long diff = 0;
                    if (!checkedSub(left.toLong(), right.toLong(), diff)) {
                        throw TemplateError("Template: integer overflow (-): " + s_);
                    }
                    left = Json(diff);
                } else {
                    left = Json(valueToNumber(left) - valueToNumber(right));
                }
            } else {
                break;
            }
        }
        return left;
    }

    Json parseMul(bool eval)
    {
        Json left = parseUnary(eval);
        for (;;) {
            skipSpace(s_, pos_);
            if (take("*")) {
                const Json right = parseUnary(eval);
                if (!eval) continue;
                if (left.isNumberInteger() && right.isNumberInteger()) {
                    long long product = 0;
                    if (!checkedMul(left.toLong(), right.toLong(), product)) {
                        throw TemplateError("Template: integer overflow (*): " + s_);
                    }
                    left = Json(product);
                } else {
                    left = Json(valueToNumber(left) * valueToNumber(right));
                }
            } else if (take("/")) {
                const Json right = parseUnary(eval);
                if (!eval) continue;
                const double rv = valueToNumber(right);
                if (rv == 0.0) {
                    left = Json(0);
                } else if (left.isNumberInteger() && right.isNumberInteger() && right.toLong() != 0 &&
                           !isIntDivOverflow(left.toLong(), right.toLong()) &&
                           left.toLong() % right.toLong() == 0) {
                    left = Json(static_cast<long long>(left.toLong() / right.toLong()));
                } else {
                    left = Json(valueToNumber(left) / rv);
                }
            } else if (take("%")) {
                const Json right = parseUnary(eval);
                if (!eval) continue;
                const double rv = valueToNumber(right);
                if (rv == 0.0) {
                    left = Json(0);
                } else if (left.isNumberInteger() && right.isNumberInteger() &&
                           !isIntDivOverflow(left.toLong(), right.toLong())) {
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

    Json parseUnary(bool eval)
    {
        skipSpace(s_, pos_);
        if (pos_ < s_.size() && s_[pos_] == '-') {
            ++pos_;
            const Json value = parseUnary(eval);
            if (!eval) return Json();
            if (value.isNumberInteger()) {
                long long negated = 0;
                if (!checkedSub(0, value.toLong(), negated)) {
                    throw TemplateError("Template: integer overflow (unary -): " + s_);
                }
                return Json(negated);
            }
            return Json(-valueToNumber(value));
        }
        return parsePostfix(eval);
    }

    Json parsePostfix(bool eval)
    {
        Json value = parsePrimary(eval);
        for (;;) {
            skipSpace(s_, pos_);
            if (pos_ < s_.size() && s_[pos_] == '.') {
                ++pos_;
                const std::string name = readIdent();
                if (name.empty()) throw TemplateError("Template: '.' ke baad naam chahiye");
                // member access sirf object par. Pehle Json::operator[] seedha
                // nlohmann par jata tha aur non-object par JsonTypeError throw karta
                // tha jo render() se bahar nikal jata tha -> ab null.
                if (eval && value.isObject() && value.contains(name)) value = value[name];
                else value = Json();
            } else if (pos_ < s_.size() && s_[pos_] == '[') {
                ++pos_;
                const Json index = parseOr(eval);
                skipSpace(s_, pos_);
                if (pos_ >= s_.size() || s_[pos_] != ']') {
                    throw TemplateError("Template: '[' band nahi hua");
                }
                ++pos_;
                if (!eval) {
                    value = Json();
                } else if (index.isNumber()) {
                    long long i = 0;
                    if (!indexToInt(index, i) || i < 0) {
                        value = Json();
                    } else if (value.isArray()) {
                        const std::size_t idx = static_cast<std::size_t>(i);
                        value = (idx < value.size()) ? value[idx] : Json();
                    } else if (value.isObject()) {
                        const std::string key = std::to_string(i);
                        value = value.contains(key) ? value[key] : Json();
                    } else {
                        value = Json();
                    }
                } else {
                    const std::string key = valueToString(index);
                    if (value.isObject() && value.contains(key)) value = value[key];
                    else value = Json();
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
        Template::Helper helperFn;
        {
            std::lock_guard<std::mutex> lock(helperMutex());
            const auto it = helperRegistry().find(name);
            if (it != helperRegistry().end()) helperFn = it->second;
        }
        if (helperFn) return helperFn(args);   // lock ke bahar call (helper khud register kar sake)
        throw TemplateError("Template: aisa function nahi hai: " + name + "()");
    }

    Json parsePrimary(bool eval)
    {
        skipSpace(s_, pos_);
        if (pos_ >= s_.size()) {
            throw TemplateError("Template: expression adhoora hai \"" + s_ + "\"");
        }
        const char c = s_[pos_];

        if (c == '[') {
            // array literal: [a, b] -> Json array;  ['class' => $cond, 'other'] -> Json object
            ++pos_;
            std::vector<std::pair<std::string, Json>> entries;   // key khali = positional
            bool keyed = false;
            skipSpace(s_, pos_);
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return Json::array();
            }
            for (;;) {
                const Json first = parseOr(eval);
                skipSpace(s_, pos_);
                if (peek("=>")) {
                    pos_ += 2;
                    const Json value = parseOr(eval);
                    entries.emplace_back(valueToString(first), value);
                    keyed = true;
                } else {
                    entries.emplace_back(std::string(), first);
                }
                skipSpace(s_, pos_);
                if (pos_ < s_.size() && s_[pos_] == ',') {
                    ++pos_;
                    skipSpace(s_, pos_);
                    if (pos_ < s_.size() && s_[pos_] == ']') {
                        ++pos_;
                        break;
                    }
                    continue;
                }
                if (pos_ < s_.size() && s_[pos_] == ']') {
                    ++pos_;
                    break;
                }
                throw TemplateError("Template: array literal band nahi hua (']' missing)");
            }
            if (!eval) return Json();
            if (!keyed) {
                std::vector<Json> values;
                values.reserve(entries.size());
                for (const auto& entry : entries) values.push_back(entry.second);
                return Json(values);
            }
            Json object = Json::object();
            long long index = 0;
            for (const auto& entry : entries) {
                if (entry.first.empty()) object[std::to_string(index++)] = entry.second;
                else object[entry.first] = entry.second;
            }
            return object;
        }

        if (c == '(') {
            ++pos_;
            const Json value = parseOr(eval);
            skipSpace(s_, pos_);
            if (pos_ >= s_.size() || s_[pos_] != ')') {
                throw TemplateError("Template: '(' band nahi hua \"" + s_ + "\"");
            }
            ++pos_;
            return eval ? value : Json();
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
            if (!eval) return Json();
            // dev-mode: data me na ho to chup-chaap khali mat chhodo — warn karo.
            // (compiled template bhi isi parser se guzarta hai)
            if (ctx_.isObject() && !ctx_.contains(name)) Template::noteMissingKey(name);
            return ctx_[name];
        }

        if (std::isdigit(static_cast<unsigned char>(c))) {
            const std::size_t start = pos_;
            bool isFloat = false;
            while (pos_ < s_.size() &&
                   (std::isdigit(static_cast<unsigned char>(s_[pos_])) || s_[pos_] == '.')) {
                if (s_[pos_] == '.') {
                    if (isFloat) throw TemplateError("Template: galat number literal (do '.')");
                    isFloat = true;
                }
                ++pos_;
            }
            const std::string text = s_.substr(start, pos_ - start);
            try {
                if (isFloat) return Json(std::stod(text));
                return Json(static_cast<long long>(std::stoll(text)));
            } catch (const std::exception&) {
                // std::out_of_range / invalid_argument TemplateError contract se bahar tha
                throw TemplateError("Template: number literal range se bahar: " + text);
            }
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
                        args.push_back(parseOr(eval));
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
                // short-circuit wali dead branch me helper call mat karo
                if (!eval) return Json();
                return callFunction(ident, args);
            }
            if (!eval) return Json();
            return ctx_[ident];
        }

        throw TemplateError(std::string("Template: expression me ajeeb character '") + c + "'");
    }
};

Json evaluateExpression(const std::string& expression, const Json& context)
{
    try {
        ExpressionParser parser(expression, context);
        return parser.parse();
    } catch (const JsonError& e) {
        // module ka contract: expression evaluation se sirf TemplateError bahar aata hai
        throw TemplateError(std::string("Template: expression error: ") + e.what());
    }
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

    // compound assignment / ++ / -- : checked arithmetic (signed overflow UB tha,
    // aur double -> long long cast range se bahar bhi UB hai)
    if (pos + 1 < stmt.size() && stmt[pos] == '+' && stmt[pos + 1] == '+') {
        long long current = 0;
        long long next = 0;
        if (!valueToLongChecked(ctx[name], current) || !checkedAdd(current, 1, next)) {
            throw TemplateError("Template: " + name + "++ overflow / number nahi hai");
        }
        ctx[name] = Json(next);
        return;
    }
    if (pos + 1 < stmt.size() && stmt[pos] == '-' && stmt[pos + 1] == '-') {
        long long current = 0;
        long long next = 0;
        if (!valueToLongChecked(ctx[name], current) || !checkedSub(current, 1, next)) {
            throw TemplateError("Template: " + name + "-- overflow / number nahi hai");
        }
        ctx[name] = Json(next);
        return;
    }
    if (pos + 1 < stmt.size() && stmt[pos] == '+' && stmt[pos + 1] == '=') {
        const Json right = evaluateExpression(stmt.substr(pos + 2), ctx);
        const Json left = ctx[name];
        if (left.isNumberInteger() && right.isNumberInteger()) {
            long long sum = 0;
            if (!checkedAdd(left.toLong(), right.toLong(), sum)) {
                throw TemplateError("Template: integer overflow (+=) " + name);
            }
            ctx[name] = Json(sum);
        } else {
            ctx[name] = Json(valueToNumber(left) + valueToNumber(right));
        }
        return;
    }
    if (pos + 1 < stmt.size() && stmt[pos] == '-' && stmt[pos + 1] == '=') {
        const Json right = evaluateExpression(stmt.substr(pos + 2), ctx);
        const Json left = ctx[name];
        if (left.isNumberInteger() && right.isNumberInteger()) {
            long long diff = 0;
            if (!checkedSub(left.toLong(), right.toLong(), diff)) {
                throw TemplateError("Template: integer overflow (-=) " + name);
            }
            ctx[name] = Json(diff);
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
    enum class Kind {
        Text, Echo, RawEcho, JsonEcho, If, ForEach, For, While, Set, Include,
        Extends, Section, Yield, Parent, Push, Stack, Forelse, Unless, Isset, EmptyDir,
        Switch, Break, Continue, Php, Verbatim, Once, HasSection, SectionMissing,
        ClassAttr, StyleAttr, AttrFlag, Dump, Method, Csrf, ErrorDir, Each,
        // nova::Live directives (include/nova/Live/Directives.hpp)
        LiveComponent, LiveThis, LiveEntangle, LiveScript, LiveAssets,
        LiveTeleport, LivePersist, LiveIsland, LiveStyles, LiveScripts
    };
    Kind kind = Kind::Text;
    std::string text;                        // Text content / expression
    std::string text2;                       // doosra argument (yield default, section value, ...)
    std::vector<std::string> conditions;     // If branches / args / switch cases
    std::vector<std::vector<Node>> bodies;   // If branches / single body
    std::string varName;                     // ForEach item / For variable
    std::string keyName;                     // ForEach key (optional)
    std::string init;                        // For init statement
    std::string cond;                        // For / While / Unless condition
    std::string step;                        // For step statement
    int mode = 0;                            // section: 0 normal,1 append,2 overwrite,3 show; push: 0/1; include: 0..4
    int id = 0;                              // @once ke liye
};

// "a, b, 'c'" -> {"a", "b", "'c'"} (top-level comma par, quotes/brackets ke andar nahi)
std::vector<std::string> splitArgs(const std::string& text)
{
    std::vector<std::string> out;
    std::string current;
    int depth = 0;
    char quote = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quote != 0) {
            current += c;
            if (c == '\\' && i + 1 < text.size()) {
                current += text[++i];
                continue;
            }
            if (c == quote) quote = 0;
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
            current += c;
            continue;
        }
        if (c == '(' || c == '[' || c == '{') {
            ++depth;
            current += c;
            continue;
        }
        if (c == ')' || c == ']' || c == '}') {
            --depth;
            current += c;
            continue;
        }
        if (c == ',' && depth == 0) {
            out.push_back(trimCopy(current));
            current.clear();
            continue;
        }
        current += c;
    }
    // trailing comma ('a', 'b',) ka phantom khali argument mat banao
    if (!trimCopy(current).empty()) out.push_back(trimCopy(current));
    return out;
}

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

    // "($items as $item)" -> text="$items", varName="item", keyName=""
    static void parseLoopArg(const std::string& arg, Node& node, const std::string& directive)
    {
        const std::size_t asPos = arg.find(" as ");
        if (asPos == std::string::npos) {
            throw TemplateError("Template: @" + directive + " me 'as' chahiye: @" + directive + "($items as $item)");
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
        if (node.varName.empty()) throw TemplateError("Template: @" + directive + " me variable ka naam nahi hai");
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
            // ---- '@@' -> literal '@' (email jaise text ke liye) ----
            // (ye branch pehle directive branch ke andar tha jahan word kabhi khaali
            //  nahi hota -> @@ pahuncha hi nahi jata tha, a@@b.com me TemplateError aata tha)
            if (src_[pos_] == '@' && pos_ + 1 < src_.size() && src_[pos_ + 1] == '@') {
                text += '@';
                pos_ += 2;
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
                std::string arg;
                const std::size_t afterWord = pos_;
                skipInlineSpace(src_, pos_);   // newline paar nahi karo (warna @endif\n(world) me (world) arg ban jata tha)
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
                    if (trimCopy(arg).empty()) {
                        throw TemplateError("Template: @if me condition khaali hai");
                    }
                    Node node;
                    node.kind = Node::Kind::If;
                    node.conditions.push_back(arg);
                    for (;;) {
                        std::string stop;
                        std::vector<Node> body = parseBlock({"elseif", "else", "endif"}, stop);
                        node.bodies.push_back(std::move(body));
                        if (stop == "elseif") {
                            if (trimCopy(lastArg_).empty()) {
                                throw TemplateError("Template: @elseif me condition khaali hai");
                            }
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
                    parseLoopArg(arg, node, "foreach");
                    std::string stop;
                    node.bodies.push_back(parseBlock({"endforeach"}, stop));
                    if (stop != "endforeach") throw TemplateError("Template: @foreach band nahi hua (@endforeach missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "forelse") {
                    Node node;
                    node.kind = Node::Kind::Forelse;
                    parseLoopArg(arg, node, "forelse");
                    std::string stop;
                    node.bodies.push_back(parseBlock({"empty", "endforelse"}, stop));
                    if (stop == "empty") {
                        std::string endStop;
                        node.bodies.push_back(parseBlock({"endforelse"}, endStop));
                        if (endStop != "endforelse") throw TemplateError("Template: @forelse band nahi hua (@endforelse missing)");
                    } else if (stop != "endforelse") {
                        throw TemplateError("Template: @forelse band nahi hua (@endforelse missing)");
                    }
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

                if (word == "json") {
                    Node node;
                    node.kind = Node::Kind::JsonEcho;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                // ---------------- Blade: layouts ----------------

                if (word == "extends") {
                    Node node;
                    node.kind = Node::Kind::Extends;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "section") {
                    const std::vector<std::string> parts = splitArgs(arg);
                    Node node;
                    node.kind = Node::Kind::Section;
                    node.text = parts.empty() ? "" : parts[0];
                    if (parts.size() > 1) {
                        node.text2 = parts[1];          // @section('name', 'value')
                        nodes.push_back(std::move(node));
                        continue;
                    }
                    std::string stop;
                    node.bodies.push_back(parseBlock({"endsection", "stop", "show", "append", "overwrite"}, stop));
                    if (stop == "append") node.mode = 1;
                    else if (stop == "overwrite") node.mode = 2;
                    else if (stop == "show") node.mode = 3;
                    else if (stop != "endsection" && stop != "stop") {
                        throw TemplateError("Template: @section band nahi hua (@endsection / @show missing)");
                    }
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "yield") {
                    const std::vector<std::string> parts = splitArgs(arg);
                    Node node;
                    node.kind = Node::Kind::Yield;
                    node.text = parts.empty() ? "" : parts[0];
                    if (parts.size() > 1) node.text2 = parts[1];
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "parent") {
                    Node node;
                    node.kind = Node::Kind::Parent;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "push" || word == "prepend") {
                    Node node;
                    node.kind = Node::Kind::Push;
                    node.text = arg;
                    node.mode = (word == "prepend") ? 1 : 0;
                    const std::string endWord = (word == "prepend") ? "endprepend" : "endpush";
                    std::string stop;
                    node.bodies.push_back(parseBlock({endWord}, stop));
                    if (stop != endWord) throw TemplateError("Template: @" + word + " band nahi hua (@" + endWord + " missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "stack") {
                    Node node;
                    node.kind = Node::Kind::Stack;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                // ---------------- Blade: conditions ----------------

                if (word == "unless") {
                    Node node;
                    node.kind = Node::Kind::Unless;
                    node.cond = arg;
                    std::string stop;
                    node.bodies.push_back(parseBlock({"else", "endunless"}, stop));
                    if (stop == "else") {
                        std::string endStop;
                        node.bodies.push_back(parseBlock({"endunless"}, endStop));
                        stop = endStop;
                    }
                    if (stop != "endunless") throw TemplateError("Template: @unless band nahi hua (@endunless missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "isset") {
                    Node node;
                    node.kind = Node::Kind::Isset;
                    node.text = arg;
                    std::string stop;
                    node.bodies.push_back(parseBlock({"endisset"}, stop));
                    if (stop != "endisset") throw TemplateError("Template: @isset band nahi hua (@endisset missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "empty") {
                    Node node;
                    node.kind = Node::Kind::EmptyDir;
                    node.text = arg;
                    std::string stop;
                    node.bodies.push_back(parseBlock({"else", "endempty"}, stop));
                    if (stop == "else") {
                        std::string endStop;
                        node.bodies.push_back(parseBlock({"endempty"}, endStop));
                        stop = endStop;
                    }
                    if (stop != "endempty") throw TemplateError("Template: @empty band nahi hua (@endempty missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "hasSection" || word == "sectionMissing") {
                    Node node;
                    node.kind = (word == "hasSection") ? Node::Kind::HasSection : Node::Kind::SectionMissing;
                    node.text = arg;
                    std::string stop;
                    node.bodies.push_back(parseBlock({"else", "endif"}, stop));
                    if (stop == "else") {
                        std::string endStop;
                        node.bodies.push_back(parseBlock({"endif"}, endStop));
                        stop = endStop;
                    }
                    if (stop != "endif") throw TemplateError("Template: @" + word + " band nahi hua (@endif missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "switch") {
                    Node node;
                    node.kind = Node::Kind::Switch;
                    node.text = arg;
                    std::string stop;
                    (void)parseBlock({"case", "default", "endswitch"}, stop);   // pehle case se pehle ka text ignore
                    while (stop == "case") {
                        node.conditions.push_back(lastArg_);
                        std::string nextStop;
                        node.bodies.push_back(parseBlock({"case", "default", "endswitch"}, nextStop));
                        stop = nextStop;
                    }
                    if (stop == "default") {
                        node.conditions.push_back("");
                        std::string endStop;
                        node.bodies.push_back(parseBlock({"endswitch"}, endStop));
                        stop = endStop;
                    }
                    if (stop != "endswitch") throw TemplateError("Template: @switch band nahi hua (@endswitch missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "break" || word == "continue") {
                    Node node;
                    node.kind = (word == "break") ? Node::Kind::Break : Node::Kind::Continue;
                    node.text = arg;                     // optional condition: @break($i == 3)
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "php") {
                    Node node;
                    node.kind = Node::Kind::Php;
                    if (!arg.empty()) {                  // @php($x = 1)
                        node.text = arg;
                        nodes.push_back(std::move(node));
                        continue;
                    }
                    const std::size_t end = src_.find("@endphp", pos_);
                    if (end == std::string::npos) throw TemplateError("Template: @php band nahi hua (@endphp missing)");
                    node.text = src_.substr(pos_, end - pos_);
                    pos_ = end + 7;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "verbatim") {
                    const std::size_t end = src_.find("@endverbatim", pos_);
                    if (end == std::string::npos) throw TemplateError("Template: @verbatim band nahi hua (@endverbatim missing)");
                    Node node;
                    node.kind = Node::Kind::Verbatim;
                    node.text = src_.substr(pos_, end - pos_);
                    pos_ = end + 12;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "once") {
                    Node node;
                    node.kind = Node::Kind::Once;
                    // id block ke content se banao (parse counter se nahi): partial
                    // @include par dobara parse hota hai, aur counter se naya id
                    // milta tha -> @once har include par ek baar chal jata tha.
                    const std::size_t bodyStart = pos_;
                    std::string stop;
                    node.bodies.push_back(parseBlock({"endonce"}, stop));
                    if (stop != "endonce") throw TemplateError("Template: @once band nahi hua (@endonce missing)");
                    const std::string body = src_.substr(bodyStart, pos_ - bodyStart);
                    node.id = static_cast<int>(std::hash<std::string>{}(body) & 0x7FFFFFFFu);
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "error") {
                    Node node;
                    node.kind = Node::Kind::ErrorDir;
                    node.text = arg;
                    std::string stop;
                    node.bodies.push_back(parseBlock({"enderror"}, stop));
                    if (stop != "enderror") throw TemplateError("Template: @error band nahi hua (@enderror missing)");
                    nodes.push_back(std::move(node));
                    continue;
                }

                // ---------------- Blade: helpers ----------------

                if (word == "class" || word == "style") {
                    Node node;
                    node.kind = (word == "class") ? Node::Kind::ClassAttr : Node::Kind::StyleAttr;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "checked" || word == "selected" || word == "disabled" ||
                    word == "readonly" || word == "required") {
                    Node node;
                    node.kind = Node::Kind::AttrFlag;
                    node.text = arg;
                    node.text2 = word;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "dump") {
                    Node node;
                    node.kind = Node::Kind::Dump;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "method") {
                    Node node;
                    node.kind = Node::Kind::Method;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "csrf") {
                    Node node;
                    node.kind = Node::Kind::Csrf;
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "each") {
                    Node node;
                    node.kind = Node::Kind::Each;
                    node.conditions = splitArgs(arg);
                    nodes.push_back(std::move(node));
                    continue;
                }

                if (word == "include" || word == "includeWhen" || word == "includeUnless" ||
                    word == "includeIf" || word == "includeFirst") {
                    Node node;
                    node.kind = Node::Kind::Include;
                    node.conditions = splitArgs(arg);
                    if (word == "includeWhen") node.mode = 1;
                    else if (word == "includeUnless") node.mode = 2;
                    else if (word == "includeIf") node.mode = 3;
                    else if (word == "includeFirst") node.mode = 4;
                    else node.mode = 0;
                    nodes.push_back(std::move(node));
                    continue;
                }

                // ---------------- nova::Live directives ----------------

                // @live('name', ['prop' => value]) / @livewire(...) — dono ek hi cheez
                if (word == "live" || word == "livewire") {
                    Node node;
                    node.kind = Node::Kind::LiveComponent;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                // @this -> JS me current component ka $wire
                if (word == "this") {
                    Node node;
                    node.kind = Node::Kind::LiveThis;
                    nodes.push_back(std::move(node));
                    continue;
                }

                // @entangle('prop') -> $wire.entangle('prop')
                if (word == "entangle") {
                    Node node;
                    node.kind = Node::Kind::LiveEntangle;
                    node.text = arg;
                    nodes.push_back(std::move(node));
                    continue;
                }

                // @script ... @endscript / @assets ... @endassets
                // Body raw hai (JS/CSS hai, template nahi) — @verbatim jaisa.
                if (word == "script" || word == "assets") {
                    const bool isScript = (word == "script");
                    const std::string endWord = isScript ? "@endscript" : "@endassets";
                    const std::size_t end = src_.find(endWord, pos_);
                    if (end == std::string::npos) {
                        throw TemplateError("Template: @" + word + " band nahi hua (@" +
                                            endWord.substr(1) + " missing)");
                    }
                    Node node;
                    node.kind = isScript ? Node::Kind::LiveScript : Node::Kind::LiveAssets;
                    node.text = src_.substr(pos_, end - pos_);   // raw body
                    node.text2 = arg;                            // optional naam: @script('counter')
                    pos_ = end + endWord.size();
                    nodes.push_back(std::move(node));
                    continue;
                }

                // @teleport('sel') / @persist('name') / @island — wrapper divs
                if (word == "teleport" || word == "persist" || word == "island") {
                    Node node;
                    node.kind = (word == "teleport") ? Node::Kind::LiveTeleport
                              : (word == "persist") ? Node::Kind::LivePersist
                                                     : Node::Kind::LiveIsland;
                    node.text = arg;
                    const std::string endWord = "end" + word;
                    std::string stop;
                    node.bodies.push_back(parseBlock({endWord}, stop));
                    if (stop != endWord) {
                        throw TemplateError("Template: @" + word + " band nahi hua (@" + endWord +
                                            " missing)");
                    }
                    nodes.push_back(std::move(node));
                    continue;
                }

                // @liveStyles / @liveScripts — client runtime
                if (word == "liveStyles" || word == "liveScripts") {
                    Node node;
                    node.kind = (word == "liveStyles") ? Node::Kind::LiveStyles : Node::Kind::LiveScripts;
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

// JSON dump ko HTML-safe banao: quotes structural hain (unko chhedna nahi),
// par <, >, &, ' ko \uXXXX escape me badal do taaki markup inject na ho.
// (valid JSON bhi rehta hai, jaise Laravel ka @json / json_encode flags)
std::string escapeJsonForHtml(const std::string& json)
{
    std::string out;
    out.reserve(json.size());
    for (char c : json) {
        switch (c) {
            case '<': out += "\\u003C"; break;
            case '>': out += "\\u003E"; break;
            case '&': out += "\\u0026"; break;
            case '\'': out += "\\u0027"; break;
            default: out += c; break;
        }
    }
    return out;
}

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    if (from.empty()) return;
    std::size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
}

// @parent ka placeholder — @show / @yield par asli content se badal jata hai
const char* const kParentMarker = "\x01NOVA_PARENT\x01";

// ek render ke dauraan ek hi state (sections, stacks, @extends) sab nested render me share hoti hai
struct RenderState {
    std::map<std::string, std::string> sections;
    std::map<std::string, std::vector<std::string>> stacks;
    std::string extendsName;
    std::set<int> onceDone;
    // is render ke liye ek hi csrf token (process-global nahi)
    std::string csrfToken;
    // jo sections inline @section('name', $value) se bane hain -> @yield par escape
    std::set<std::string> inlineSections;
};

thread_local RenderState* gState = nullptr;
// sabse aakhri render me jo csrf token use hua (caller ise session me rakh sakta hai)
thread_local std::string gLastCsrfToken;

// @break / @continue ke liye control signals. Pehle ye khali struct the —
// std::exception nahi, isliye loop ke bahar nikalne par caller ka
// catch (const std::exception&) inhe pakad hi nahi pata tha.
struct ControlSignal : std::exception {
    const char* what() const noexcept override { return "nova::Template: control signal"; }
};
struct BreakSignal : ControlSignal {};
struct ContinueSignal : ControlSignal {};

void renderNodes(const std::vector<Node>& nodes, Json& ctx, std::string& out,
                 const Template& tpl, int depth);

void renderBody(const std::vector<Node>& body, Json& ctx, std::string& out,
                const Template& tpl, int depth)
{
    renderNodes(body, ctx, out, tpl, depth);
}

// @php ... @endphp ke liye: ';' se alag kiye statements
void execStatements(const std::string& code, Json& ctx)
{
    std::string current;
    int depth = 0;
    char quote = 0;
    for (std::size_t i = 0; i < code.size(); ++i) {
        const char c = code[i];
        if (quote != 0) {
            current += c;
            if (c == '\\' && i + 1 < code.size()) {
                current += code[++i];
                continue;
            }
            if (c == quote) quote = 0;
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
            current += c;
            continue;
        }
        if (c == '(' || c == '[') {
            ++depth;
            current += c;
            continue;
        }
        if (c == ')' || c == ']') {
            --depth;
            current += c;
            continue;
        }
        if (c == ';' && depth == 0) {
            if (!trimCopy(current).empty()) execStatement(current, ctx);
            current.clear();
            continue;
        }
        current += c;
    }
    if (!trimCopy(current).empty()) execStatement(current, ctx);
}

std::string classAttrValue(const Json& spec, const std::string& separator)
{
    std::string value;
    auto add = [&value, &separator](const std::string& piece) {
        if (piece.empty()) return;
        if (!value.empty()) value += separator;
        value += piece;
    };
    if (spec.isObject()) {
        for (const auto& item : spec.items()) {
            bool numericKey = !item.first.empty();
            for (char c : item.first) {
                if (!std::isdigit(static_cast<unsigned char>(c))) {
                    numericKey = false;
                    break;
                }
            }
            if (numericKey) add(valueToString(item.second));
            else if (truthy(item.second)) add(item.first);
        }
    } else if (spec.isArray()) {
        for (const auto& item : spec.getArray()) add(valueToString(item));
    } else if (spec.isString()) {
        add(spec.asString());
    }
    return value;
}

void renderNodes(const std::vector<Node>& nodes, Json& ctx, std::string& out,
                 const Template& tpl, int depth)
{
    RenderState& state = *gState;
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
                // docs: "Json dump (escaped)" -> raw dump XSS tha
                out += escapeJsonForHtml(evaluateExpression(node.text, ctx).dump());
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
            case Node::Kind::ForEach:
            case Node::Kind::Forelse: {
                const Json collection = evaluateExpression(node.text, ctx);
                const bool hadVar = ctx.contains(node.varName);
                const Json oldVar = hadVar ? ctx[node.varName] : Json();
                const bool hadKey = !node.keyName.empty() && ctx.contains(node.keyName);
                const Json oldKey = hadKey ? ctx[node.keyName] : Json();
                const bool hadLoop = ctx.contains("loop");
                const Json oldLoop = hadLoop ? ctx["loop"] : Json();

                std::size_t visited = 0;
                bool stopLoop = false;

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
                        ++visited;
                        try {
                            renderBody(node.bodies[0], ctx, out, tpl, depth);
                        } catch (const ContinueSignal&) {
                            continue;
                        } catch (const BreakSignal&) {
                            stopLoop = true;
                            break;
                        }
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
                        ++visited;
                        try {
                            renderBody(node.bodies[0], ctx, out, tpl, depth);
                        } catch (const ContinueSignal&) {
                            continue;
                        } catch (const BreakSignal&) {
                            stopLoop = true;
                            break;
                        }
                    }
                }
                (void)stopLoop;

                if (visited == 0 && node.kind == Node::Kind::Forelse && node.bodies.size() > 1) {
                    renderBody(node.bodies[1], ctx, out, tpl, depth);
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
                    try {
                        renderBody(node.bodies[0], ctx, out, tpl, depth);
                    } catch (const ContinueSignal&) {
                        execStatement(node.step, ctx);
                        continue;
                    } catch (const BreakSignal&) {
                        break;
                    }
                    execStatement(node.step, ctx);
                }
                break;
            }
            case Node::Kind::While: {
                int guard = 0;
                while (truthy(evaluateExpression(node.cond, ctx))) {
                    if (++guard > 100000) throw TemplateError("Template: @while bahut lamba chal raha hai (infinite loop?)");
                    try {
                        renderBody(node.bodies[0], ctx, out, tpl, depth);
                    } catch (const ContinueSignal&) {
                        continue;
                    } catch (const BreakSignal&) {
                        break;
                    }
                }
                break;
            }
            case Node::Kind::Set:
                execStatement(node.text, ctx);
                break;
            case Node::Kind::Unless: {
                if (!truthy(evaluateExpression(node.cond, ctx))) {
                    renderBody(node.bodies[0], ctx, out, tpl, depth);
                } else if (node.bodies.size() > 1) {
                    renderBody(node.bodies[1], ctx, out, tpl, depth);
                }
                break;
            }
            case Node::Kind::Isset: {
                if (!evaluateExpression(node.text, ctx).isNull()) {
                    renderBody(node.bodies[0], ctx, out, tpl, depth);
                }
                break;
            }
            case Node::Kind::EmptyDir: {
                if (!truthy(evaluateExpression(node.text, ctx))) {
                    renderBody(node.bodies[0], ctx, out, tpl, depth);
                } else if (node.bodies.size() > 1) {
                    renderBody(node.bodies[1], ctx, out, tpl, depth);
                }
                break;
            }
            case Node::Kind::HasSection:
            case Node::Kind::SectionMissing: {
                const std::string name = valueToString(evaluateExpression(node.text, ctx));
                const auto it = state.sections.find(name);
                const bool exists = it != state.sections.end() && !it->second.empty();
                const bool want = (node.kind == Node::Kind::HasSection) ? exists : !exists;
                if (want) {
                    renderBody(node.bodies[0], ctx, out, tpl, depth);
                } else if (node.bodies.size() > 1) {
                    renderBody(node.bodies[1], ctx, out, tpl, depth);
                }
                break;
            }
            case Node::Kind::Switch: {
                const Json value = evaluateExpression(node.text, ctx);
                int chosen = -1;
                for (std::size_t i = 0; i < node.conditions.size(); ++i) {
                    if (node.conditions[i].empty()) continue;
                    if (evaluateExpression(node.conditions[i], ctx) == value) {
                        chosen = static_cast<int>(i);
                        break;
                    }
                }
                if (chosen < 0) {
                    for (std::size_t i = 0; i < node.conditions.size(); ++i) {
                        if (node.conditions[i].empty()) {
                            chosen = static_cast<int>(i);
                            break;
                        }
                    }
                }
                if (chosen >= 0) {
                    try {
                        renderBody(node.bodies[static_cast<std::size_t>(chosen)], ctx, out, tpl, depth);
                    } catch (const BreakSignal&) {
                        // @break = switch khatam
                    }
                }
                break;
            }
            case Node::Kind::Break: {
                if (node.text.empty() || truthy(evaluateExpression(node.text, ctx))) throw BreakSignal();
                break;
            }
            case Node::Kind::Continue: {
                if (node.text.empty() || truthy(evaluateExpression(node.text, ctx))) throw ContinueSignal();
                break;
            }
            case Node::Kind::Php:
                execStatements(node.text, ctx);
                break;
            case Node::Kind::Verbatim:
                out += node.text;
                break;
            case Node::Kind::Once: {
                if (state.onceDone.insert(node.id).second) {
                    renderBody(node.bodies[0], ctx, out, tpl, depth);
                }
                break;
            }
            case Node::Kind::Extends:
                state.extendsName = valueToString(evaluateExpression(node.text, ctx));
                break;
            case Node::Kind::Section: {
                const std::string name = valueToString(evaluateExpression(node.text, ctx));
                if (!node.text2.empty()) {
                    state.sections[name] = valueToString(evaluateExpression(node.text2, ctx));
                    // inline value escape-able hai (block body HTML hai, ye data hai)
                    state.inlineSections.insert(name);
                    break;
                }
                std::string body;
                renderBody(node.bodies[0], ctx, body, tpl, depth);
                // pehle se pada section data tha (@section('name', $value))? flag erase
                // karne se pehle yaad rakho — @show ko yahi chahiye
                const bool sectionWasInline = state.inlineSections.count(name) != 0;
                state.inlineSections.erase(name);      // block body = HTML, escape nahi
                if (node.mode == 1) {
                    state.sections[name] += body;                  // @append
                } else if (node.mode == 2) {
                    state.sections[name] = body;                   // @overwrite
                } else if (node.mode == 3) {                       // @show (layout)
                    const auto it = state.sections.find(name);
                    if (it != state.sections.end() && !it->second.empty()) {
                        std::string merged = it->second;
                        replaceAll(merged, kParentMarker, body);
                        replaceAll(merged, kParentMarker, "");
                        state.sections[name] = merged;
                        // @yield ki tarah: @section('name', $value) data hai -> escape
                        // (pehle @show raw HTML chhaap deta tha -> XSS)
                        out += (sectionWasInline && tpl.escapeEnabled()) ? escapeHtml(merged) : merged;
                    } else {
                        state.sections[name] = body;
                        out += body;
                    }
                } else {                                           // @section ... @endsection
                    state.sections[name] = body;
                }
                break;
            }
            case Node::Kind::Yield: {
                const std::string name = valueToString(evaluateExpression(node.text, ctx));
                const auto it = state.sections.find(name);
                if (it != state.sections.end() && !it->second.empty()) {
                    std::string value = it->second;
                    replaceAll(value, kParentMarker, "");
                    // @section('name', $value) data hai -> Echo ki tarah escape
                    out += (state.inlineSections.count(name) != 0 && tpl.escapeEnabled())
                               ? escapeHtml(value)
                               : value;
                } else if (!node.text2.empty()) {
                    // default value bhi Echo ki tarah escape (pehle raw XSS sink tha)
                    const std::string text = valueToString(evaluateExpression(node.text2, ctx));
                    out += tpl.escapeEnabled() ? escapeHtml(text) : text;
                }
                break;
            }
            case Node::Kind::Parent:
                out += kParentMarker;
                break;
            case Node::Kind::Push: {
                const std::string name = valueToString(evaluateExpression(node.text, ctx));
                std::string body;
                renderBody(node.bodies[0], ctx, body, tpl, depth);
                auto& pieces = state.stacks[name];
                if (node.mode == 1) pieces.insert(pieces.begin(), body);   // @prepend
                else pieces.push_back(body);                              // @push
                break;
            }
            case Node::Kind::Stack: {
                const std::string name = valueToString(evaluateExpression(node.text, ctx));
                const auto it = state.stacks.find(name);
                if (it != state.stacks.end()) {
                    for (const std::string& piece : it->second) out += piece;
                }
                break;
            }
            case Node::Kind::ClassAttr:
            case Node::Kind::StyleAttr: {
                const bool isClass = (node.kind == Node::Kind::ClassAttr);
                const std::string value = classAttrValue(evaluateExpression(node.text, ctx), isClass ? " " : "; ");
                out += (isClass ? "class=\"" : "style=\"");
                out += escapeHtml(value);
                out += "\"";
                break;
            }
            case Node::Kind::AttrFlag: {
                if (truthy(evaluateExpression(node.text, ctx))) out += node.text2;
                break;
            }
            case Node::Kind::Dump: {
                // @json ki tarah HTML-safe JSON (pehle raw dump XSS sink tha)
                out += escapeJsonForHtml(evaluateExpression(node.text, ctx).dump());
                break;
            }
            case Node::Kind::Method: {
                const std::string method = valueToString(evaluateExpression(node.text, ctx));
                out += "<input type=\"hidden\" name=\"_method\" value=\"" + escapeHtml(method) + "\">";
                break;
            }
            case Node::Kind::Csrf: {
                // token render() me tay hota hai (data ka "_token", ya explicit
                // setCsrfToken, warna is render ka naya random token).
                // Process-wide shared token kabhi nahi.
                out += "<input type=\"hidden\" name=\"_token\" value=\"" + escapeHtml(state.csrfToken) +
                       "\">";
                break;
            }
            case Node::Kind::ErrorDir: {
                const std::string field = valueToString(evaluateExpression(node.text, ctx));
                const Json errors = ctx["errors"];
                if (errors.isObject() && errors.contains(field)) {
                    const Json errorValue = errors[field];
                    const std::string message = errorValue.isString() ? errorValue.asString() : valueToString(errorValue);
                    const bool hadMessage = ctx.contains("message");
                    const Json oldMessage = hadMessage ? ctx["message"] : Json();
                    ctx["message"] = message;
                    renderBody(node.bodies[0], ctx, out, tpl, depth);
                    if (hadMessage) ctx["message"] = oldMessage; else ctx.erase("message");
                }
                break;
            }
            case Node::Kind::Each: {
                const auto& args = node.conditions;
                if (args.size() < 3) throw TemplateError("Template: @each('view', $items, 'item', 'empty') chahiye");
                const std::string viewName = valueToString(evaluateExpression(args[0], ctx));
                const Json items = evaluateExpression(args[1], ctx);
                std::string itemVar = valueToString(evaluateExpression(args[2], ctx));
                if (!itemVar.empty() && itemVar[0] == '$') itemVar = itemVar.substr(1);
                std::vector<Json> list;
                if (items.isArray()) list = items.getArray();
                else if (items.isObject()) {
                    // object bhi chalega: uski values par iterate (pehle khali branch
                    // me chala jata tha aur koi error bhi nahi aata tha)
                    for (const auto& kv : items.getObject()) list.push_back(kv.second);
                }
                if (list.empty()) {
                    if (args.size() > 3) {
                        out += tpl.renderNamed(valueToString(evaluateExpression(args[3], ctx)), ctx);
                    }
                    break;
                }
                const bool had = ctx.contains(itemVar);
                const Json old = had ? ctx[itemVar] : Json();
                for (const Json& item : list) {
                    ctx[itemVar] = item;
                    out += tpl.renderNamed(viewName, ctx);
                }
                if (had) ctx[itemVar] = old; else ctx.erase(itemVar);
                break;
            }
            case Node::Kind::Include: {
                const auto& args = node.conditions;
                bool shouldRender = true;
                std::string viewName;
                std::string dataExpr;
                if (node.mode == 0) {                      // @include('view', data?)
                    if (!args.empty()) viewName = valueToString(evaluateExpression(args[0], ctx));
                    if (args.size() > 1) dataExpr = args[1];
                } else if (node.mode == 1) {               // @includeWhen(cond, 'view', data?)
                    shouldRender = args.size() > 1 && truthy(evaluateExpression(args[0], ctx));
                    if (args.size() > 1) viewName = valueToString(evaluateExpression(args[1], ctx));
                    if (args.size() > 2) dataExpr = args[2];
                } else if (node.mode == 2) {               // @includeUnless(cond, 'view', data?)
                    shouldRender = args.size() > 1 && !truthy(evaluateExpression(args[0], ctx));
                    if (args.size() > 1) viewName = valueToString(evaluateExpression(args[1], ctx));
                    if (args.size() > 2) dataExpr = args[2];
                } else if (node.mode == 3) {               // @includeIf('view', data?)
                    if (!args.empty()) viewName = valueToString(evaluateExpression(args[0], ctx));
                    if (args.size() > 1) dataExpr = args[1];
                    shouldRender = !viewName.empty() && tpl.exists(viewName);
                } else if (node.mode == 4) {               // @includeFirst(['a', 'b'], data?)
                    if (!args.empty()) {
                        const Json list = evaluateExpression(args[0], ctx);
                        if (list.isArray()) {
                            for (const Json& item : list.getArray()) {
                                const std::string candidate = valueToString(item);
                                if (tpl.exists(candidate)) {
                                    viewName = candidate;
                                    break;
                                }
                            }
                        }
                    }
                    if (args.size() > 1) dataExpr = args[1];
                    shouldRender = !viewName.empty();
                }
                if (!shouldRender || viewName.empty()) break;
                Json merged = ctx;
                if (!dataExpr.empty()) {
                    const Json extra = evaluateExpression(dataExpr, ctx);
                    if (extra.isObject()) {
                        for (const auto& item : extra.items()) merged[item.first] = item.second;
                    }
                }
                out += tpl.renderNamed(viewName, merged);
                break;
            }

            // ---------------- nova::Live directives ----------------

            case Node::Kind::LiveComponent: {
                // @live('name', ['prop' => value, ...]) — naam aur props dono
                // expression hain: '@live($name, ["a" => $x])' bhi chalta hai.
                const std::vector<std::string> parts = splitArgs(node.text);
                if (parts.empty() || trimCopy(parts[0]).empty()) {
                    throw TemplateError("nova::Live: @live me component ka naam chahiye: @live('name')");
                }
                if (parts.size() > 2) {
                    throw TemplateError("nova::Live: @live me sirf do argument: @live('name', ['prop' => value])");
                }
                const std::string name = valueToString(evaluateExpression(parts[0], ctx));
                Json props = Json::object();
                if (parts.size() > 1) props = evaluateExpression(parts[1], ctx);
                out += nova::Live::directives::renderComponent(name, props);
                break;
            }
            case Node::Kind::LiveThis:
                // inline handler me: onclick="@this.increment()" -> onclick="$wire.increment()"
                out += nova::Live::directives::jsThis();
                break;
            case Node::Kind::LiveEntangle: {
                if (trimCopy(node.text).empty()) {
                    throw TemplateError("nova::Live: @entangle me property ka naam chahiye: @entangle('prop')");
                }
                const std::string prop = valueToString(evaluateExpression(node.text, ctx));
                out += nova::Live::directives::jsEntangle(prop);
                break;
            }
            case Node::Kind::LiveScript:
            case Node::Kind::LiveAssets: {
                // block ka naam optional hai: @script('counter') ... @endscript
                std::string blockName;
                if (!trimCopy(node.text2).empty()) {
                    blockName = valueToString(evaluateExpression(node.text2, ctx));
                }
                if (node.kind == Node::Kind::LiveScript) {
                    nova::Live::directives::addScriptBlock(blockName, node.text);
                } else {
                    nova::Live::directives::addAssetBlock(blockName, node.text);
                }
                break;
            }
            case Node::Kind::LiveTeleport: {
                if (trimCopy(node.text).empty()) {
                    throw TemplateError("nova::Live: @teleport me selector chahiye: @teleport('#modal')");
                }
                const std::string selector = valueToString(evaluateExpression(node.text, ctx));
                out += "<div wire:teleport=\"";
                out += escapeHtml(selector);
                out += "\">";
                renderBody(node.bodies[0], ctx, out, tpl, depth);
                out += "</div>";
                break;
            }
            case Node::Kind::LivePersist: {
                if (trimCopy(node.text).empty()) {
                    throw TemplateError("nova::Live: @persist me naam chahiye: @persist('player')");
                }
                const std::string persistName = valueToString(evaluateExpression(node.text, ctx));
                out += "<div wire:persist=\"";
                out += escapeHtml(persistName);
                out += "\">";
                renderBody(node.bodies[0], ctx, out, tpl, depth);
                out += "</div>";
                break;
            }
            case Node::Kind::LiveIsland:
                out += "<div wire:island>";
                renderBody(node.bodies[0], ctx, out, tpl, depth);
                out += "</div>";
                break;
            case Node::Kind::LiveStyles:
                out += nova::Live::directives::liveStyles();
                break;
            case Node::Kind::LiveScripts:
                out += nova::Live::directives::liveScripts();
                break;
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
    // Template naam views directory se bahar nahi ja sakta:
    // "../x" ya "/abs/x" -> path traversal (LFI). Pehle hi reject karo.
    if (name.empty()) throw TemplateError("Template: khaali template naam");
    if (name[0] == '/' || name[0] == '\\' || FileSystem::isAbsolutePath(name)) {
        throw TemplateError("Template: absolute path allowed nahi: " + name);
    }
    {
        std::size_t start = 0;
        while (start <= name.size()) {
            const std::size_t slash = name.find_first_of("/\\", start);
            const std::string part = name.substr(
                start, slash == std::string::npos ? std::string::npos : slash - start);
            if (part == "..") {
                throw TemplateError("Template: path traversal allowed nahi: " + name);
            }
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
    }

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

    RenderState localState;
    RenderState* previous = gState;
    const bool topLevel = (gState == nullptr);
    if (topLevel) {
        // per-render csrf token: data ka "_token" > explicit setCsrfToken >
        // is render ke liye naya random token. Shared token nahi.
        std::string token;
        if (data.isObject() && data.contains("_token") && data["_token"].isString() &&
            !data["_token"].asString().empty()) {
            token = data["_token"].asString();
        } else {
            token = Template::csrfToken();
        }
        localState.csrfToken = token;
        gLastCsrfToken = token;
        gState = &localState;
        // nova::Live: @script / @assets blocks is page ke liye jama karo
        nova::Live::directives::beginPageRender();
    }

    try {
        renderNodes(nodes, ctx, out, *this, 0);

        if (topLevel) {
            // @extends('layout') -> child ke sections state me hain, ab layout render karo
            int guard = 0;
            while (!localState.extendsName.empty()) {
                const std::string layoutName = localState.extendsName;
                localState.extendsName.clear();
                if (++guard > 16) throw TemplateError("Template: @extends bahut gehra ho gaya (loop?)");
                out = renderNamed(layoutName, data);
            }
        }
    } catch (const BreakSignal&) {
        gState = previous;
        if (topLevel) nova::Live::directives::abortPageRender();
        throw TemplateError("Template: @break loop ke bahar hai");
    } catch (const ContinueSignal&) {
        gState = previous;
        if (topLevel) nova::Live::directives::abortPageRender();
        throw TemplateError("Template: @continue loop ke bahar hai");
    } catch (...) {
        gState = previous;
        if (topLevel) nova::Live::directives::abortPageRender();
        throw;
    }
    if (topLevel) {
        // page ke aakhir me jama hue @assets + @script blocks
        nova::Live::directives::endPageRender(out);
    }
    gState = previous;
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
//  CSRF token (@csrf directive)
// ============================================================

namespace {
// Pehle yahan ek process-wide static token tha — har request/session ko wahi
// token milta tha aur wo kabhi rotate nahi hota tha (CSRF protection hi khatam).
// Ab: explicit token sirf per-thread injection point hai (setCsrfToken), aur
// default har call par naya random token deta hai.
thread_local std::string gExplicitCsrfToken;
} // namespace

void Template::setCsrfToken(const std::string& token)
{
    gExplicitCsrfToken = token;
}

std::string Template::csrfToken()
{
    if (!gExplicitCsrfToken.empty()) return gExplicitCsrfToken;
    return Uuid::v4().toString();       // har call par naya — shared nahi
}

std::string Template::lastCsrfToken()
{
    return gLastCsrfToken;
}

// ============================================================
//  missing-key warning (dev mode)
// ============================================================

namespace {
struct MissingKeyState {
    bool enabled = false;
    std::function<void(const std::string&)> handler;
    std::vector<std::string> keys;
};

MissingKeyState& missingKeyState()
{
    static MissingKeyState state;
    return state;
}

std::mutex& missingKeyMutex()
{
    static std::mutex m;
    return m;
}
} // namespace

void Template::setMissingKeyWarning(bool on)
{
    std::lock_guard<std::mutex> lock(missingKeyMutex());
    missingKeyState().enabled = on;
}

bool Template::missingKeyWarning()
{
    std::lock_guard<std::mutex> lock(missingKeyMutex());
    return missingKeyState().enabled;
}

void Template::setMissingKeyHandler(std::function<void(const std::string&)> handler)
{
    std::lock_guard<std::mutex> lock(missingKeyMutex());
    missingKeyState().handler = std::move(handler);
}

std::vector<std::string> Template::missingKeys()
{
    std::lock_guard<std::mutex> lock(missingKeyMutex());
    return missingKeyState().keys;
}

std::size_t Template::missingKeyCount()
{
    std::lock_guard<std::mutex> lock(missingKeyMutex());
    return missingKeyState().keys.size();
}

void Template::clearMissingKeys()
{
    std::lock_guard<std::mutex> lock(missingKeyMutex());
    missingKeyState().keys.clear();
}

void Template::noteMissingKey(const std::string& key)
{
    std::function<void(const std::string&)> handler;
    {
        std::lock_guard<std::mutex> lock(missingKeyMutex());
        MissingKeyState& state = missingKeyState();
        if (!state.enabled) return;
        state.keys.push_back(key);
        handler = state.handler;
    }
    // handler lock ke bahar chalao (handler khud missingKeys() bula sakta hai)
    if (handler) handler(key);
    else Log::warn("template: missing key " + key);
}

// ============================================================
//  C++ helpers / expression API
// ============================================================

void Template::helper(const std::string& name, Helper fn)
{
    std::lock_guard<std::mutex> lock(helperMutex());
    helperRegistry()[name] = std::move(fn);
}

bool Template::hasHelper(const std::string& name)
{
    std::lock_guard<std::mutex> lock(helperMutex());
    return helperRegistry().find(name) != helperRegistry().end();
}

void Template::clearHelpers()
{
    std::lock_guard<std::mutex> lock(helperMutex());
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
