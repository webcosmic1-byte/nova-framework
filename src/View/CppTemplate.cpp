// ============================================================
//  nova::CppTemplate — HTML ke andar @cpp{ ... } blocks -> C++ source
// ============================================================

#include <nova/View/CppTemplate.hpp>

#include <cctype>
#include <cstdio>
#include <set>

#include <nova/File/FileSystem.hpp>
#include <nova/View/Template.hpp>

namespace nova {

namespace {

// C++ identifier: [A-Za-z_][A-Za-z0-9_]*
bool isValidIdentifier(const std::string& text)
{
    if (text.empty()) return false;
    if (!(std::isalpha(static_cast<unsigned char>(text[0])) || text[0] == '_')) return false;
    for (char c : text) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_')) return false;
    }
    return true;
}

// "a" ya "a::b::c" (har hissa identifier)
bool isValidQualifiedName(const std::string& text)
{
    if (text.empty()) return true;      // khali = koi namespace nahi
    std::size_t start = 0;
    for (;;) {
        const std::size_t sep = text.find("::", start);
        const std::string part = text.substr(start, sep == std::string::npos ? std::string::npos : sep - start);
        if (!isValidIdentifier(part)) return false;
        if (sep == std::string::npos) return true;
        start = sep + 2;
    }
}


std::string trimCopy(const std::string& text)
{
    std::size_t b = 0;
    std::size_t e = text.size();
    while (b < e && std::isspace(static_cast<unsigned char>(text[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(text[e - 1]))) --e;
    return text.substr(b, e - b);
}

bool isWordChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

const std::set<std::string>& templateDirectives()
{
    static const std::set<std::string> names = {
        "if", "elseif", "else", "endif", "unless", "endunless",
        "foreach", "endforeach", "forelse", "empty", "endforelse",
        "for", "endfor", "while", "endwhile",
        "set", "include", "json",
        "extends", "section", "endsection", "show", "stop", "append", "overwrite",
        "yield", "parent", "push", "endpush", "prepend", "endprepend", "stack",
        "isset", "endisset", "endempty", "switch", "case", "default", "endswitch",
        "break", "continue", "php", "endphp", "verbatim", "endverbatim", "once", "endonce",
        "hasSection", "sectionMissing", "class", "style", "checked", "selected",
        "disabled", "readonly", "required", "dump", "method", "csrf", "error", "enderror",
        "each", "includeWhen", "includeUnless", "includeIf", "includeFirst",
        // nova::Live template directives — ye bhi sirf interpreter me chalte hain
        "live", "livewire", "this", "entangle", "script", "endscript",
        "assets", "endassets", "teleport", "endteleport", "persist", "endpersist",
        "island", "endisland", "liveStyles", "liveScripts"
    };
    return names;
}

// @cpp{ ... } ke andar: strings, chars aur comments ko chhod kar brace depth ginte hain.
// `open` '{' ki position hai; return '}' ke baad ki position.
std::size_t findBlockEnd(const std::string& source, std::size_t open, std::string* error)
{
    int depth = 0;
    std::size_t i = open;
    while (i < source.size()) {
        const char c = source[i];
        if (c == '"' || c == '\'') {
            // string / char literal
            const char quote = c;
            ++i;
            while (i < source.size() && source[i] != quote) {
                if (source[i] == '\\') ++i;
                ++i;
            }
            if (i >= source.size()) {
                if (error != nullptr) *error = "CppTemplate: @cpp block me string band nahi hui";
                return std::string::npos;
            }
            ++i;
            continue;
        }
        if (c == '/' && i + 1 < source.size() && source[i + 1] == '/') {
            const std::size_t eol = source.find('\n', i);
            i = (eol == std::string::npos) ? source.size() : eol + 1;
            continue;
        }
        if (c == '/' && i + 1 < source.size() && source[i + 1] == '*') {
            const std::size_t end = source.find("*/", i + 2);
            if (end == std::string::npos) {
                if (error != nullptr) *error = "CppTemplate: @cpp block me /* comment band nahi hua";
                return std::string::npos;
            }
            i = end + 2;
            continue;
        }
        if (c == '{') {
            ++depth;
            ++i;
            continue;
        }
        if (c == '}') {
            --depth;
            ++i;
            if (depth == 0) return i;
            continue;
        }
        ++i;
    }
    if (error != nullptr) *error = "CppTemplate: @cpp block band nahi hua ('}' missing)";
    return std::string::npos;
}

// ek chhota scanner: har piece ko classify karta hai
struct Part {
    enum class Kind { Text, Echo, RawEcho, CppBlock };
    Kind kind = Kind::Text;
    std::string text;
    // template ki 1-based line jahan se ye part shuru hota hai (#line ke liye).
    // CppBlock me: part.text ki pehli line ki template line.
    std::size_t line = 1;
};

// source[0..pos) me kitne newline — 1-based line number
std::size_t lineOf(const std::string& source, std::size_t pos)
{
    std::size_t line = 1;
    const std::size_t end = (pos < source.size()) ? pos : source.size();
    for (std::size_t k = 0; k < end; ++k) {
        if (source[k] == '\n') ++line;
    }
    return line;
}

std::size_t countNewlines(const std::string& text)
{
    std::size_t count = 0;
    for (char c : text) {
        if (c == '\n') ++count;
    }
    return count;
}

bool scanParts(const std::string& source, std::vector<Part>& parts, std::string* error)
{
    parts.clear();
    std::string text;
    std::size_t textLine = 1;

    auto flush = [&]() {
        if (!text.empty()) {
            Part p;
            p.kind = Part::Kind::Text;
            p.text = text;
            p.line = textLine;
            parts.push_back(p);
            text.clear();
        }
    };

    std::size_t i = 0;
    while (i < source.size()) {
        if (source.compare(i, 4, "{{--") == 0) {
            const std::size_t end = source.find("--}}", i + 4);
            if (end == std::string::npos) {
                if (error != nullptr) *error = "CppTemplate: {{-- comment band nahi hua";
                return false;
            }
            i = end + 4;
            continue;
        }
        if (source.compare(i, 3, "{!!") == 0) {
            const std::size_t end = source.find("!!}", i + 3);
            if (end == std::string::npos) {
                if (error != nullptr) *error = "CppTemplate: {!! band nahi hua";
                return false;
            }
            flush();
            Part p;
            p.kind = Part::Kind::RawEcho;
            p.line = lineOf(source, i);
            p.text = trimCopy(source.substr(i + 3, end - i - 3));
            parts.push_back(p);
            i = end + 3;
            continue;
        }
        if (source.compare(i, 2, "{{") == 0) {
            const std::size_t end = source.find("}}", i + 2);
            if (end == std::string::npos) {
                if (error != nullptr) *error = "CppTemplate: {{ band nahi hua";
                return false;
            }
            flush();
            Part p;
            p.kind = Part::Kind::Echo;
            p.line = lineOf(source, i);
            p.text = trimCopy(source.substr(i + 2, end - i - 2));
            parts.push_back(p);
            i = end + 2;
            continue;
        }
        // '@@' -> literal '@' (Template.cpp jaisa hi) — warna a@@b.com ya
        // literal "@if" CppTemplate me compile hi nahi hota tha
        if (source[i] == '@' && i + 1 < source.size() && source[i + 1] == '@') {
            if (text.empty()) textLine = lineOf(source, i);
            text += '@';
            i += 2;
            continue;
        }
        if (source[i] == '@' && i + 1 < source.size() &&
            std::isalpha(static_cast<unsigned char>(source[i + 1]))) {
            std::size_t j = i + 1;
            std::string word;
            while (j < source.size() && isWordChar(source[j])) {
                word += source[j];
                ++j;
            }
            if (word == "cpp") {
                std::size_t k = j;
                while (k < source.size() && (source[k] == ' ' || source[k] == '\t' || source[k] == '\r' || source[k] == '\n')) ++k;
                if (k >= source.size() || source[k] != '{') {
                    if (error != nullptr) *error = "CppTemplate: @cpp ke baad '{' chahiye: @cpp{ ... }";
                    return false;
                }
                const std::size_t blockEnd = findBlockEnd(source, k, error);
                if (blockEnd == std::string::npos) return false;
                flush();
                Part p;
                p.kind = Part::Kind::CppBlock;
                p.line = lineOf(source, k + 1);
                p.text = source.substr(k + 1, blockEnd - k - 2);
                parts.push_back(p);
                i = blockEnd;
                continue;
            }
            if (templateDirectives().count(word) > 0) {
                if (error != nullptr) {
                    *error = "CppTemplate: @" + word + " CppTemplate me nahi chalta — @cpp{ ... } block me C++ likho";
                }
                return false;
            }
            // koi aur @word: literal text
            if (text.empty()) textLine = lineOf(source, i);
            text += source.substr(i, j - i);
            i = j;
            continue;
        }
        if (text.empty()) textLine = lineOf(source, i);
        text += source[i];
        ++i;
    }
    flush();
    return true;
}

} // namespace

// ============================================================
//  helpers
// ============================================================

std::string CppTemplate::cppStringLiteral(const std::string& text)
{
    std::string out = "\"";
    for (unsigned char c : text) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20 || c == 0x7F) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\%03o", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
                break;
        }
    }
    out += "\"";
    return out;
}

std::string CppTemplate::namespaceFromPath(const std::string& path)
{
    std::string out;
    bool lastUnderscore = true;
    for (char c : path) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            lastUnderscore = false;
        } else if (!lastUnderscore) {
            out += '_';
            lastUnderscore = true;
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.empty()) return "nova_tpl";
    if (std::isdigit(static_cast<unsigned char>(out[0]))) out = "tpl_" + out;
    return out;
}

// ============================================================
//  checks
// ============================================================

bool CppTemplate::validate(const std::string& source, std::string* error)
{
    std::vector<Part> parts;
    std::string message;
    if (!scanParts(source, parts, &message)) {
        if (error != nullptr) *error = message;
        return false;
    }
    // echoes ke expression valid hain?
    for (const auto& part : parts) {
        if (part.kind == Part::Kind::Echo || part.kind == Part::Kind::RawEcho) {
            try {
                (void)Template::evaluate(part.text, Json::object());
            } catch (const std::exception& e) {
                if (error != nullptr) *error = std::string("CppTemplate: bad expression: ") + e.what();
                return false;
            }
        }
    }
    return true;
}

bool CppTemplate::hasCppBlocks(const std::string& source)
{
    return cppBlockCount(source) > 0;
}

std::size_t CppTemplate::cppBlockCount(const std::string& source)
{
    std::vector<Part> parts;
    std::string error;
    if (!scanParts(source, parts, &error)) return 0;
    std::size_t count = 0;
    for (const auto& part : parts) {
        if (part.kind == Part::Kind::CppBlock) ++count;
    }
    return count;
}

// ============================================================
//  compile
// ============================================================

std::string CppTemplate::compileToCpp(const std::string& source, const CppTemplateOptions& options)
{
    std::vector<Part> parts;
    std::string error;
    if (!scanParts(source, parts, &error)) {
        throw TemplateError(error);
    }

    const std::string functionName = options.functionName.empty() ? "render" : options.functionName;
    // ye naam generated C++ me seedha jate hain -> identifier hona zaroori hai
    // (warna caller ';' ya '}' bhej kar code inject kar sakta hai)
    if (!isValidIdentifier(functionName)) {
        throw TemplateError("CppTemplate: functionName valid C++ identifier nahi hai: \"" + functionName + "\"");
    }
    if (!isValidQualifiedName(options.namespaceName)) {
        throw TemplateError("CppTemplate: namespaceName valid C++ namespace nahi hai: \"" +
                            options.namespaceName + "\"");
    }

    // #line ke liye naam: template file (error us line par dikhe) aur generated file
    // (tail wapas generated file ke naam par).
    const std::string sourceFile = options.sourceName.empty() ? std::string("<template>") : options.sourceName;
    const std::string generatedFile =
        options.generatedName.empty() ? std::string("nova_generated.cpp") : options.generatedName;

    std::string out;
    // ek #line directive — uske baad wali line ko `line` number milega
    const auto emitLineDirective = [&out](std::size_t line, const std::string& file) {
        out += "#line " + std::to_string(line) + " " + CppTemplate::cppStringLiteral(file) + "\n";
    };
    if (options.includePrologue) {
        out += "// ------------------------------------------------------------\n";
        out += "//  Generated by nova-tpl — is file ko haath se edit mat karo.\n";
        if (!options.sourceName.empty()) {
            // sourceName caller/file path se aata hai — newline ya CR hone par wo
            // generated file me koi bhi C++ line inject kar sakta tha. Isliye CR/LF
            // ko space bana do (prologue comment ek hi line ka rehta hai).
            std::string safeSource = options.sourceName;
            for (char& ch : safeSource) {
                if (ch == '\n' || ch == '\r') ch = ' ';
            }
            out += "//  Source template: " + safeSource + "\n";
        }
        out += "// ------------------------------------------------------------\n";
        out += "#include <nova/View/CppTemplate.hpp>\n";
        out += "#include <nova/View/Template.hpp>\n";
        out += "#include <nova/Json/Json.hpp>\n";
        out += "#include <string>\n";
        out += "\n";
    }
    if (!options.namespaceName.empty()) {
        out += "namespace " + options.namespaceName + " {\n\n";
    }
    out += "std::string " + functionName + "(const nova::Json& data)\n";
    out += "{\n";
    out += "    std::string out;\n";
    if (options.includePrologue) {
        out += "    auto esc = [](const std::string& text) { return nova::Template::escape(text); };\n";
        out += "    auto str = [](const nova::Json& value) { return nova::Template::text(value); };\n";
        out += "    (void)esc; (void)str;\n";
    }

    for (const auto& part : parts) {
        // template ki line par point karo (compiler error template dikhaye)
        if (options.lineDirectives) emitLineDirective(part.line, sourceFile);
        switch (part.kind) {
            case Part::Kind::Text:
                out += "    out += " + cppStringLiteral(part.text) + ";\n";
                break;
            case Part::Kind::Echo:
                out += "    out += nova::Template::evaluateText(" + cppStringLiteral(part.text) + ", data, true);\n";
                break;
            case Part::Kind::RawEcho:
                out += "    out += nova::Template::evaluateText(" + cppStringLiteral(part.text) + ", data, false);\n";
                break;
            case Part::Kind::CppBlock: {
                out += "    {\n";
                out += "        // ---- @cpp block ----\n";
                // user ka code jaisa hai waisa hi (line by line, halka indent)
                std::string code = part.text;
                std::size_t start = 0;
                std::size_t index = 0;
                while (start <= code.size()) {
                    const std::size_t eol = code.find('\n', start);
                    const std::string line = (eol == std::string::npos)
                                                 ? code.substr(start)
                                                 : code.substr(start, eol - start);
                    // har source line ka apna #line — block ke andar ki error bhi
                    // exact template line par dikhe
                    if (options.lineDirectives) emitLineDirective(part.line + index, sourceFile);
                    out += "        " + line + "\n";
                    ++index;
                    if (eol == std::string::npos) break;
                    start = eol + 1;
                }
                out += "    }\n";
                break;
            }
        }
    }

    // mapping wapas generated file par (function ka tail template ko blame na ho)
    if (options.lineDirectives) {
        const std::size_t nextLine = countNewlines(out) + 1;   // is directive wali line
        emitLineDirective(nextLine + 1, generatedFile);
    }

    out += "    return out;\n";
    out += "}\n";
    if (!options.namespaceName.empty()) {
        out += "\n} // namespace " + options.namespaceName + "\n";
    }
    return out;
}

std::string CppTemplate::compileFileToCpp(const std::string& file, const CppTemplateOptions& options)
{
    if (!FileSystem::exists(file)) {
        throw TemplateError("CppTemplate: file nahi mili \"" + file + "\"");
    }
    CppTemplateOptions opts = options;
    if (opts.sourceName.empty()) opts.sourceName = file;
    if (opts.namespaceName.empty() && !opts.sourceName.empty()) {
        // sourceName (caller ka ya file se bhara) -> namespace (pehle options.sourceName dekhta tha,
        // isliye sirf file dene par namespace banta hi nahi tha)
        opts.namespaceName = namespaceFromPath(opts.sourceName);
    }
    return compileToCpp(FileSystem::readAll(file), opts);
}

} // namespace nova
