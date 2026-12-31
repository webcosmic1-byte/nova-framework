// ============================================================
//  src/Ai/PromptTemplate.cpp — {{variable}} template engine
//
//  Ek chhota recursive-descent parser: pehle source ko node tree me
//  todta hai (text / variable / block), phir node tree ko render karta hai.
//  Loops/if ke liye scopes ka stack use hota hai.
// ============================================================

#include <nova/Ai/PromptTemplate.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace nova {
namespace Ai {

namespace {

// ------------------------------------------------------------
//  chhote string helpers
// ------------------------------------------------------------

std::string trimCopy(const std::string& text)
{
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && std::isspace(static_cast<unsigned char>(text[start]))) ++start;
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(start, end - start);
}

std::string firstWord(const std::string& text)
{
    std::size_t i = 0;
    while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    return text.substr(0, i);
}

std::string toUpperCopy(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    return text;
}

std::string toLowerCopy(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return text;
}

// "a | default:"x" | upper" -> ["a", "default:\"x\"", "upper"]
// quotes ke andar wale '|' par nahi todta
std::vector<std::string> splitPipes(const std::string& expression)
{
    std::vector<std::string> out;
    std::string current;
    char quote = 0;
    for (const char ch : expression) {
        if (quote != 0) {
            current += ch;
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            current += ch;
            continue;
        }
        if (ch == '|') {
            out.push_back(trimCopy(current));
            current.clear();
            continue;
        }
        current += ch;
    }
    out.push_back(trimCopy(current));
    return out;
}

// ------------------------------------------------------------
//  node tree
// ------------------------------------------------------------

struct Node {
    enum class Kind { Text, Var, Block };

    Kind kind = Kind::Text;
    std::string text;                    // Text: literal, Var: poori expression
    bool raw = false;                    // {{{ }}} -> escape nahi
    std::string block;                   // if / unless / each
    std::string argument;                // condition / collection
    std::vector<Node> children;
    std::vector<Node> elseChildren;
};

Node textNode(const std::string& text)
{
    Node node;
    node.kind = Node::Kind::Text;
    node.text = text;
    return node;
}

// nodes parse karo; terminator me "else" / "end" / "" milta hai
std::vector<Node> parseNodes(const std::string& source, std::size_t& pos, std::string& terminator)
{
    std::vector<Node> nodes;
    terminator.clear();

    while (pos < source.size()) {
        const std::size_t open = source.find("{{", pos);
        if (open == std::string::npos) {
            nodes.push_back(textNode(source.substr(pos)));
            pos = source.size();
            break;
        }
        if (open > pos) nodes.push_back(textNode(source.substr(pos, open - pos)));

        const bool triple = source.compare(open, 3, "{{{") == 0;
        const std::size_t innerStart = open + (triple ? 3 : 2);
        const std::size_t close = source.find(triple ? "}}}" : "}}", innerStart);

        if (close == std::string::npos) {
            // adhura tag -> literal text maan lo
            nodes.push_back(textNode(source.substr(open)));
            pos = source.size();
            break;
        }

        const std::string content = trimCopy(source.substr(innerStart, close - innerStart));
        pos = close + (triple ? 3 : 2);

        if (!triple && !content.empty() && content[0] == '#') {
            const std::string rest = trimCopy(content.substr(1));
            const std::string name = firstWord(rest);
            Node block;
            block.kind = Node::Kind::Block;
            block.block = name;
            block.argument = trimCopy(rest.substr(name.size()));

            std::string inner;
            block.children = parseNodes(source, pos, inner);
            if (inner == "else") {
                std::string inner2;
                block.elseChildren = parseNodes(source, pos, inner2);
            }
            nodes.push_back(block);
            continue;
        }

        if (!triple && !content.empty() && content[0] == '/') {
            terminator = "end";
            return nodes;
        }
        if (!triple && content == "else") {
            terminator = "else";
            return nodes;
        }
        if (!triple && !content.empty() && content[0] == '!') continue;    // comment

        Node var;
        var.kind = Node::Kind::Var;
        var.text = content;
        var.raw = triple;
        nodes.push_back(var);
    }
    return nodes;
}

// ------------------------------------------------------------
//  render context — scopes ka stack
// ------------------------------------------------------------

struct RenderContext {
    std::vector<Json> scopes;              // front() = root variables
    std::vector<std::size_t> indexes;      // @index stack
    std::vector<std::string> keys;         // @key stack
    PromptTemplate::EscapeMode escape = PromptTemplate::EscapeMode::Html;
    bool strict = false;
};

// "user.city" jaisa path dhoondo: andar ke scope se bahar tak
bool resolve(const RenderContext& context, const std::string& path, Json& out)
{
    if (path.empty() || context.scopes.empty()) return false;

    if (path == "this" || path == ".") {
        out = context.scopes.back();
        return true;
    }
    if (path == "@root") {
        out = context.scopes.front();
        return true;
    }
    if (path == "@index") {
        if (context.indexes.empty()) return false;
        out = Json(static_cast<long long>(context.indexes.back()));
        return true;
    }
    if (path == "@key") {
        if (context.keys.empty()) return false;
        out = Json(context.keys.back());
        return true;
    }

    std::vector<std::string> parts;
    {
        std::size_t start = 0;
        while (start <= path.size()) {
            const std::size_t dot = path.find('.', start);
            if (dot == std::string::npos) {
                parts.push_back(path.substr(start));
                break;
            }
            parts.push_back(path.substr(start, dot - start));
            start = dot + 1;
        }
    }
    if (parts.empty()) return false;

    for (std::size_t i = context.scopes.size(); i > 0; --i) {
        const Json& scope = context.scopes[i - 1];
        if (!scope.isObject() || !scope.contains(parts[0])) continue;

        Json current = scope[parts[0]];
        bool ok = true;
        for (std::size_t p = 1; p < parts.size(); ++p) {
            if (!current.isObject() || !current.contains(parts[p])) {
                ok = false;
                break;
            }
            current = current[parts[p]];
        }
        if (ok) {
            out = current;
            return true;
        }
    }
    return false;
}

std::string valueToString(const Json& value)
{
    if (value.isString()) return value.asString();
    if (value.isNull()) return "";
    if (value.isBoolean()) return value.toBool() ? "true" : "false";
    return value.dump();
}

// filter lagao: default:"x" / upper / lower / trim / json
void applyFilter(const std::string& filter, Json& value, bool& found)
{
    const std::size_t colon = filter.find(':');
    const std::string name = trimCopy(colon == std::string::npos ? filter : filter.substr(0, colon));
    std::string argument;
    if (colon != std::string::npos) {
        argument = trimCopy(filter.substr(colon + 1));
        if (argument.size() >= 2
            && ((argument.front() == '"' && argument.back() == '"')
                || (argument.front() == '\'' && argument.back() == '\''))) {
            argument = argument.substr(1, argument.size() - 2);
        }
    }

    if (name == "default") {
        if (!found || value.isNull() || (value.isString() && value.asString().empty())) {
            value = Json(argument);
            found = true;
        }
        return;
    }
    if (name == "upper") {
        value = Json(toUpperCopy(valueToString(value)));
        return;
    }
    if (name == "lower") {
        value = Json(toLowerCopy(valueToString(value)));
        return;
    }
    if (name == "trim") {
        value = Json(trimCopy(valueToString(value)));
        return;
    }
    if (name == "json") {
        value = Json(value.dump());
        return;
    }
    throw AiError("unknown template filter: " + name);
}

std::string renderNodes(const std::vector<Node>& nodes, RenderContext& context);

std::string renderEach(const Node& node, RenderContext& context)
{
    Json collection;
    if (!resolve(context, trimCopy(node.argument), collection) || collection.isNull()) {
        std::string out;
        for (const Node& child : node.elseChildren) out += renderNodes({child}, context);
        return out;
    }

    std::string out;
    if (collection.isArray()) {
        const std::vector<Json> items = collection.getArray();
        if (items.empty()) {
            // khali list -> else branch
            for (const Node& child : node.elseChildren) out += renderNodes({child}, context);
            return out;
        }
        for (std::size_t i = 0; i < items.size(); ++i) {
            context.scopes.push_back(items[i]);
            context.indexes.push_back(i);
            context.keys.push_back("");
            for (const Node& child : node.children) out += renderNodes({child}, context);
            context.scopes.pop_back();
            context.indexes.pop_back();
            context.keys.pop_back();
        }
        return out;
    }
    if (collection.isObject()) {
        const std::vector<std::pair<std::string, Json>> items = collection.items();
        if (items.empty()) {
            for (const Node& child : node.elseChildren) out += renderNodes({child}, context);
            return out;
        }
        std::size_t i = 0;
        for (const auto& item : items) {
            context.scopes.push_back(item.second);
            context.indexes.push_back(i++);
            context.keys.push_back(item.first);
            for (const Node& child : node.children) out += renderNodes({child}, context);
            context.scopes.pop_back();
            context.indexes.pop_back();
            context.keys.pop_back();
        }
        return out;
    }

    // scalar par each -> else branch
    for (const Node& child : node.elseChildren) out += renderNodes({child}, context);
    return out;
}

std::string renderNodes(const std::vector<Node>& nodes, RenderContext& context)
{
    std::string out;

    for (const Node& node : nodes) {
        if (node.kind == Node::Kind::Text) {
            out += node.text;
            continue;
        }

        if (node.kind == Node::Kind::Var) {
            const std::vector<std::string> parts = splitPipes(node.text);
            const std::string path = trimCopy(parts.empty() ? std::string() : parts[0]);

            Json value;
            bool found = resolve(context, path, value);
            for (std::size_t i = 1; i < parts.size(); ++i) {
                applyFilter(parts[i], value, found);
            }

            if (!found || value.isNull()) {
                if (context.strict) {
                    throw AiError("prompt template: variable '" + path + "' diya hi nahi gaya");
                }
                continue;      // missing variable -> khali
            }

            std::string text = valueToString(value);
            if (!node.raw && context.escape == PromptTemplate::EscapeMode::Html) {
                text = PromptTemplate::htmlEscape(text);
            }
            out += text;
            continue;
        }

        // ---- blocks ----
        if (node.block == "if" || node.block == "unless") {
            std::string argument = trimCopy(node.argument);
            bool negate = node.block == "unless";
            if (!argument.empty() && argument[0] == '!') {
                negate = !negate;
                argument = trimCopy(argument.substr(1));
            }

            Json value;
            bool truth = resolve(context, argument, value) && PromptTemplate::truthy(value);
            if (negate) truth = !truth;

            const std::vector<Node>& branch = truth ? node.children : node.elseChildren;
            for (const Node& child : branch) out += renderNodes({child}, context);
            continue;
        }
        if (node.block == "each") {
            out += renderEach(node, context);
            continue;
        }
        throw AiError("prompt template: unknown block '" + node.block + "'");
    }
    return out;
}

// source me {{...}} tags se variable ke naam nikalo
std::vector<std::string> scanVariables(const std::string& source)
{
    std::vector<std::string> out;
    std::size_t pos = 0;

    while (pos < source.size()) {
        const std::size_t open = source.find("{{", pos);
        if (open == std::string::npos) break;

        const bool triple = source.compare(open, 3, "{{{") == 0;
        const std::size_t innerStart = open + (triple ? 3 : 2);
        const std::size_t close = source.find(triple ? "}}}" : "}}", innerStart);
        if (close == std::string::npos) break;
        pos = close + (triple ? 3 : 2);

        const std::string content = trimCopy(source.substr(innerStart, close - innerStart));
        if (content.empty()) continue;
        if (!triple && (content[0] == '#' || content[0] == '/' || content[0] == '!')) continue;
        if (!triple && content == "else") continue;

        const std::vector<std::string> parts = splitPipes(content);
        const std::string path = trimCopy(parts.empty() ? std::string() : parts[0]);
        if (path.empty() || path == "this" || path == ".") continue;
        if (path[0] == '@') continue;

        // block ka argument bhi ek variable hi hai
        const std::string root = firstWord(path);
        if (std::find(out.begin(), out.end(), root) == out.end()) out.push_back(root);
    }
    return out;
}

Json mergedVariables(const Json& variables, const Json& extra, const Json& defaults)
{
    Json merged = variables.isObject() ? variables : Json::object();
    if (extra.isObject()) merged.update(extra);
    if (defaults.isObject()) {
        for (const auto& item : defaults.items()) {
            if (!merged.contains(item.first)) merged[item.first] = item.second;
        }
    }
    return merged;
}

} // namespace

// ============================================================
//  PromptTemplate
// ============================================================

PromptTemplate::PromptTemplate(const std::string& source) : source_(source) {}

PromptTemplate& PromptTemplate::setSource(const std::string& source)
{
    source_ = source;
    return *this;
}

PromptTemplate& PromptTemplate::set(const std::string& key, const Json& value)
{
    if (!variables_.isObject()) variables_ = Json::object();
    variables_[key] = value;
    return *this;
}

PromptTemplate& PromptTemplate::set(const std::string& key, const std::string& value)
{
    return set(key, Json(value));
}

PromptTemplate& PromptTemplate::set(const std::string& key, const char* value)
{
    return set(key, Json(value == nullptr ? std::string() : std::string(value)));
}

PromptTemplate& PromptTemplate::setDefault(const std::string& key, const Json& value)
{
    if (!defaults_.isObject()) defaults_ = Json::object();
    defaults_[key] = value;
    return *this;
}

PromptTemplate& PromptTemplate::clearVariables()
{
    variables_ = Json::object();
    defaults_ = Json::object();
    return *this;
}

PromptTemplate& PromptTemplate::setEscapeMode(EscapeMode mode)
{
    escape_ = mode;
    return *this;
}

PromptTemplate& PromptTemplate::strict(bool on)
{
    strict_ = on;
    return *this;
}

std::string PromptTemplate::render() const
{
    return render(Json::object());
}

std::string PromptTemplate::render(const Json& vars) const
{
    std::size_t pos = 0;
    std::string terminator;
    const std::vector<Node> nodes = parseNodes(source_, pos, terminator);

    RenderContext context;
    context.scopes.push_back(mergedVariables(variables_, vars, defaults_));
    context.escape = escape_;
    context.strict = strict_;

    return renderNodes(nodes, context);
}

std::vector<std::string> PromptTemplate::variables() const
{
    return scanVariables(source_);
}

std::vector<std::string> PromptTemplate::missingVariables() const
{
    const Json merged = mergedVariables(variables_, Json::object(), defaults_);

    std::vector<std::string> out;
    for (const std::string& name : variables()) {
        RenderContext context;
        context.scopes.push_back(merged);
        Json value;
        if (!resolve(context, name, value)) out.push_back(name);
    }
    return out;
}

std::string PromptTemplate::renderString(const std::string& source, const Json& vars,
                                         EscapeMode mode, bool strict)
{
    PromptTemplate tpl(source);
    tpl.setEscapeMode(mode);
    tpl.strict(strict);
    return tpl.render(vars);
}

std::string PromptTemplate::htmlEscape(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (const char ch : text) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += ch; break;
        }
    }
    return out;
}

bool PromptTemplate::truthy(const Json& value)
{
    if (value.isNull()) return false;
    if (value.isBoolean()) return value.toBool();
    if (value.isNumber()) return value.toDouble() != 0.0;
    if (value.isString()) return !value.asString().empty();
    if (value.isArray() || value.isObject()) return !value.empty();
    return true;
}

// ============================================================
//  ChatPromptBuilder
// ============================================================

ChatPromptBuilder& ChatPromptBuilder::system(const std::string& source)
{
    return message(Role::System, source);
}

ChatPromptBuilder& ChatPromptBuilder::user(const std::string& source)
{
    return message(Role::User, source);
}

ChatPromptBuilder& ChatPromptBuilder::assistant(const std::string& source)
{
    return message(Role::Assistant, source);
}

ChatPromptBuilder& ChatPromptBuilder::message(Role role, const std::string& source)
{
    turns_.push_back(Turn{role, source});
    return *this;
}

ChatPromptBuilder& ChatPromptBuilder::example(const std::string& userSource,
                                              const std::string& assistantSource)
{
    message(Role::User, userSource);
    message(Role::Assistant, assistantSource);
    return *this;
}

ChatPromptBuilder& ChatPromptBuilder::examples(
    const std::vector<std::pair<std::string, std::string>>& pairs)
{
    for (const auto& item : pairs) example(item.first, item.second);
    return *this;
}

ChatPromptBuilder& ChatPromptBuilder::set(const std::string& key, const Json& value)
{
    if (!variables_.isObject()) variables_ = Json::object();
    variables_[key] = value;
    return *this;
}

ChatPromptBuilder& ChatPromptBuilder::set(const std::string& key, const std::string& value)
{
    return set(key, Json(value));
}

ChatPromptBuilder& ChatPromptBuilder::set(const std::string& key, const char* value)
{
    return set(key, Json(value == nullptr ? std::string() : std::string(value)));
}

ChatPromptBuilder& ChatPromptBuilder::setEscapeMode(PromptTemplate::EscapeMode mode)
{
    escape_ = mode;
    return *this;
}

ChatPromptBuilder& ChatPromptBuilder::strict(bool on)
{
    strict_ = on;
    return *this;
}

std::vector<Message> ChatPromptBuilder::build() const
{
    std::vector<Message> out;
    out.reserve(turns_.size());

    for (const Turn& turn : turns_) {
        PromptTemplate tpl(turn.source);
        tpl.setEscapeMode(escape_);
        tpl.strict(strict_);

        Message message;
        message.role = turn.role;
        message.content = tpl.render(variables_);
        out.push_back(message);
    }
    return out;
}

ChatRequest ChatPromptBuilder::toRequest(const std::string& model) const
{
    ChatRequest request;
    request.model = model;
    request.withMessages(build());
    return request;
}

} // namespace Ai
} // namespace nova
