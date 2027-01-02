#include <nova/String/Str.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <random>
#include <regex>
#include <sstream>

namespace nova {
namespace {

// Position of the extension dot; npos when there is none.
// A leading dot (".gitignore") and dots-only names ("..") are not extensions.
std::size_t extensionDot(const std::string& s)
{
    const std::size_t slash = s.rfind('/');
    const std::size_t dot = s.rfind('.');
    if (dot == std::string::npos) return std::string::npos;
    if (slash != std::string::npos && dot < slash) return std::string::npos;
    if (dot == 0) return std::string::npos;
    if (slash != std::string::npos && dot == slash + 1) return std::string::npos;

    bool onlyDots = true;
    for (std::size_t i = (slash == std::string::npos ? 0 : slash + 1); i < s.size(); ++i) {
        if (s[i] != '.') {
            onlyDots = false;
            break;
        }
    }
    return onlyDots ? std::string::npos : dot;
}

bool isSpaceChar(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
bool isAlphaChar(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }
bool isDigitChar(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }
bool isAlnumChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; }

char upperChar(char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); }
char lowerChar(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

std::string lowerCopy(const std::string& s)
{
    std::string out = s;
    for (char& c : out) c = lowerChar(c);
    return out;
}

// Replaces every occurrence of `from` in `s` with `to` (in place).
void replaceInPlace(std::string& s, const std::string& from, const std::string& to)
{
    if (from.empty()) return;
    std::size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

// Splits "helloWorld_foo bar" into {"hello", "World", "foo", "bar"}.
// Splits on non-alphanumeric characters, on lower->upper transitions, AND on
// acronym boundaries: "HTTPServer" -> {"HTTP", "Server"} (pichhla capital,
// ye bhi capital, par agla chhota — matlab yahan se naya word shuru hota hai).
std::vector<std::string> splitWordsRaw(const std::string& s)
{
    std::vector<std::string> out;
    std::string cur;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (isAlnumChar(c)) {
            if (!cur.empty()) {
                const unsigned char prev = static_cast<unsigned char>(cur.back());
                const unsigned char now = static_cast<unsigned char>(c);
                const bool lowerToUpper = std::islower(prev) && std::isupper(now);
                // "XMLHttp": X M L | H t t p -> 'H' par split (prev 'L' upper, 'H' upper, agla 't' lower)
                const bool acronymBoundary = std::isupper(prev) && std::isupper(now) &&
                                             i + 1 < s.size() &&
                                             std::islower(static_cast<unsigned char>(s[i + 1]));
                if (lowerToUpper || acronymBoundary) {
                    out.push_back(cur);
                    cur.clear();
                }
            }
            cur += c;
        } else if (!cur.empty()) {
            out.push_back(cur);
            cur.clear();
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

int hexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

const char* kBase64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::mt19937& stringRandomEngine()
{
    // thread_local: pehle ek hi shared engine par concurrent std::shuffle data race tha
    thread_local std::mt19937 engine([] {
        std::uint64_t seed = static_cast<std::uint64_t>(
            std::chrono::system_clock::now().time_since_epoch().count());
        std::random_device rd;
        seed ^= static_cast<std::uint64_t>(rd()) << 17;
        return static_cast<std::uint32_t>(seed ^ (seed >> 32));
    }());
    return engine;
}

} // namespace

// ============================================================
//  1. Append / Prepend
// ============================================================

Str& Str::append(const std::string& s)
{
    value += s;
    return *this;
}

Str& Str::prepend(const std::string& s)
{
    value.insert(0, s);
    return *this;
}

Str& Str::appendChar(char c)
{
    value.push_back(c);
    return *this;
}

Str& Str::prependChar(char c)
{
    value.insert(value.begin(), c);
    return *this;
}

Str& Str::appendLine(const std::string& s)
{
    value += s;
    value += '\n';
    return *this;
}

Str& Str::appendRepeated(const std::string& s, int times)
{
    for (int i = 0; i < times; ++i) value += s;
    return *this;
}

Str& Str::repeat(int times)
{
    if (times < 0) return *this;                  // negative -> unchanged
    std::string out;
    out.reserve(value.size() * static_cast<std::size_t>(times));
    for (int i = 0; i < times; ++i) out += value;
    value = out;
    return *this;
}

Str& Str::insertAt(std::size_t pos, const std::string& s)
{
    if (pos > value.size()) pos = value.size();
    value.insert(pos, s);
    return *this;
}

Str& Str::insertCharAt(std::size_t pos, char c)
{
    if (pos > value.size()) pos = value.size();
    value.insert(value.begin() + static_cast<std::ptrdiff_t>(pos), c);
    return *this;
}

// ============================================================
//  2. Erase / Remove
// ============================================================

Str& Str::eraseAt(std::size_t pos, std::size_t count)
{
    if (pos < value.size()) value.erase(pos, count);
    return *this;
}

Str& Str::eraseChar(char c)
{
    value.erase(std::remove(value.begin(), value.end(), c), value.end());
    return *this;
}

Str& Str::eraseChars(const std::string& chars)
{
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        if (chars.find(c) == std::string::npos) out += c;
    }
    value = out;
    return *this;
}

Str& Str::remove(const std::string& sub)
{
    replaceInPlace(value, sub, "");
    return *this;
}

Str& Str::clear()
{
    value.clear();
    return *this;
}

Str& Str::truncate(std::size_t n)
{
    if (value.size() > n) value.resize(n);
    return *this;
}

Str& Str::truncateWithEllipsis(std::size_t n)
{
    if (value.size() > n) {
        if (n <= 3) value.resize(n);
        else value = value.substr(0, n - 3) + "...";
    }
    return *this;
}

Str& Str::keepOnly(const std::string& chars)
{
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        if (chars.find(c) != std::string::npos) out += c;
    }
    value = out;
    return *this;
}

Str& Str::removeSpaces()
{
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        if (!isSpaceChar(c)) out += c;
    }
    value = out;
    return *this;
}

Str& Str::collapseSpaces()
{
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        if (isSpaceChar(c)) {
            if (out.empty() || out.back() != ' ') out += ' ';
        } else {
            out += c;
        }
    }
    value = out;
    return *this;
}

Str& Str::normalizeSpaces()
{
    collapseSpaces();
    return trim();
}

// ============================================================
//  3. Trim
// ============================================================

Str& Str::trim()
{
    std::size_t b = 0;
    std::size_t e = value.size();
    while (b < e && isSpaceChar(value[b])) ++b;
    while (e > b && isSpaceChar(value[e - 1])) --e;
    value = value.substr(b, e - b);
    return *this;
}

Str& Str::trimLeft()
{
    std::size_t b = 0;
    while (b < value.size() && isSpaceChar(value[b])) ++b;
    value.erase(0, b);
    return *this;
}

Str& Str::trimRight()
{
    std::size_t e = value.size();
    while (e > 0 && isSpaceChar(value[e - 1])) --e;
    value.resize(e);
    return *this;
}

Str& Str::trimChars(const std::string& chars)
{
    return trimLeftChars(chars).trimRightChars(chars);
}

Str& Str::trimLeftChars(const std::string& chars)
{
    std::size_t b = 0;
    while (b < value.size() && chars.find(value[b]) != std::string::npos) ++b;
    value.erase(0, b);
    return *this;
}

Str& Str::trimRightChars(const std::string& chars)
{
    std::size_t e = value.size();
    while (e > 0 && chars.find(value[e - 1]) != std::string::npos) --e;
    value.resize(e);
    return *this;
}

// ============================================================
//  4. Case
// ============================================================

Str& Str::toUpper()
{
    for (char& c : value) c = upperChar(c);
    return *this;
}

Str& Str::toLower()
{
    for (char& c : value) c = lowerChar(c);
    return *this;
}

Str& Str::capitalize()
{
    if (!value.empty()) {
        value[0] = upperChar(value[0]);
        for (std::size_t i = 1; i < value.size(); ++i) value[i] = lowerChar(value[i]);
    }
    return *this;
}

Str& Str::toTitleCase()
{
    bool startOfWord = true;
    for (char& c : value) {
        if (isAlnumChar(c)) {
            c = startOfWord ? upperChar(c) : lowerChar(c);
            startOfWord = false;
        } else {
            startOfWord = true;
        }
    }
    return *this;
}

Str& Str::swapCase()
{
    for (char& c : value) {
        if (std::islower(static_cast<unsigned char>(c))) c = upperChar(c);
        else if (std::isupper(static_cast<unsigned char>(c))) c = lowerChar(c);
    }
    return *this;
}

Str& Str::toCamelCase()
{
    const std::vector<std::string> w = splitWordsRaw(value);
    std::string out;
    for (std::size_t i = 0; i < w.size(); ++i) {
        std::string part = lowerCopy(w[i]);
        if (i > 0 && !part.empty()) part[0] = upperChar(part[0]);
        out += part;
    }
    value = out;
    return *this;
}

Str& Str::toSnakeCase()
{
    const std::vector<std::string> w = splitWordsRaw(value);
    std::string out;
    for (std::size_t i = 0; i < w.size(); ++i) {
        if (i > 0) out += '_';
        out += lowerCopy(w[i]);
    }
    value = out;
    return *this;
}

Str& Str::toKebabCase()
{
    const std::vector<std::string> w = splitWordsRaw(value);
    std::string out;
    for (std::size_t i = 0; i < w.size(); ++i) {
        if (i > 0) out += '-';
        out += lowerCopy(w[i]);
    }
    value = out;
    return *this;
}

Str& Str::toPascalCase()
{
    const std::vector<std::string> w = splitWordsRaw(value);
    std::string out;
    for (const std::string& word : w) {
        std::string part = lowerCopy(word);
        if (!part.empty()) part[0] = upperChar(part[0]);
        out += part;
    }
    value = out;
    return *this;
}

// ============================================================
//  5. Replace
// ============================================================

Str& Str::replaceAll(const std::string& from, const std::string& to)
{
    replaceInPlace(value, from, to);
    return *this;
}

Str& Str::replaceFirst(const std::string& from, const std::string& to)
{
    if (!from.empty()) {
        const std::size_t pos = value.find(from);
        if (pos != std::string::npos) value.replace(pos, from.size(), to);
    }
    return *this;
}

Str& Str::replaceLast(const std::string& from, const std::string& to)
{
    if (!from.empty()) {
        const std::size_t pos = value.rfind(from);
        if (pos != std::string::npos) value.replace(pos, from.size(), to);
    }
    return *this;
}

Str& Str::replaceChar(char from, char to)
{
    for (char& c : value) {
        if (c == from) c = to;
    }
    return *this;
}

Str& Str::replaceAt(std::size_t pos, std::size_t len, const std::string& s)
{
    if (pos > value.size()) pos = value.size();
    value.replace(pos, len, s);
    return *this;
}

Str& Str::regexReplace(const std::string& pattern, const std::string& repl)
{
    try {
        value = std::regex_replace(value, std::regex(pattern), repl);
    } catch (const std::regex_error&) {
        // galat pattern -> value waisi hi (pehle exception bahar nikal jati thi)
    }
    return *this;
}

Str& Str::removeRegex(const std::string& pattern)
{
    try {
        value = std::regex_replace(value, std::regex(pattern), "");
    } catch (const std::regex_error&) {
    }
    return *this;
}

// ============================================================
//  6. Pad / Wrap
// ============================================================

Str& Str::padLeft(std::size_t width, char pad)
{
    if (value.size() < width) value.insert(0, width - value.size(), pad);
    return *this;
}

Str& Str::padRight(std::size_t width, char pad)
{
    if (value.size() < width) value.append(width - value.size(), pad);
    return *this;
}

Str& Str::padCenter(std::size_t width, char pad)
{
    if (value.size() < width) {
        const std::size_t total = width - value.size();
        const std::size_t left = total / 2;
        const std::size_t right = total - left;
        value.insert(0, left, pad);
        value.append(right, pad);
    }
    return *this;
}

Str& Str::zeroPad(std::size_t width)
{
    return padLeft(width, '0');
}

Str& Str::wrap(const std::string& left, const std::string& right)
{
    value = left + value + right;
    return *this;
}

Str& Str::quote()
{
    value = "\"" + value + "\"";
    return *this;
}

Str& Str::unquote()
{
    if (value.size() >= 2) {
        const char a = value.front();
        const char b = value.back();
        if ((a == '"' && b == '"') || (a == '\'' && b == '\'')) {
            value = value.substr(1, value.size() - 2);
        }
    }
    return *this;
}

// ============================================================
//  7. Reverse / Reorder
// ============================================================

Str& Str::reverse()
{
    std::reverse(value.begin(), value.end());
    return *this;
}

Str& Str::reverseWords()
{
    const std::vector<std::string> w = splitWhitespace();
    std::string out;
    for (std::size_t i = w.size(); i > 0; --i) {
        out += w[i - 1];
        if (i > 1) out += ' ';
    }
    value = out;
    return *this;
}

Str& Str::sortChars()
{
    std::sort(value.begin(), value.end(), [](char a, char b) {
        return static_cast<unsigned char>(a) < static_cast<unsigned char>(b);
    });
    return *this;
}

Str& Str::shuffleChars()
{
    std::shuffle(value.begin(), value.end(), stringRandomEngine());
    return *this;
}

Str& Str::rotateLeft(int n)
{
    if (value.empty()) return *this;
    const int len = static_cast<int>(value.size());
    int m = n % len;
    if (m < 0) m += len;
    if (m != 0) value = value.substr(static_cast<std::size_t>(m)) + value.substr(0, static_cast<std::size_t>(m));
    return *this;
}

Str& Str::rotateRight(int n)
{
    if (value.empty()) return *this;
    const int len = static_cast<int>(value.size());
    int m = n % len;
    if (m < 0) m += len;
    if (m != 0) {
        const std::size_t cut = static_cast<std::size_t>(len - m);
        value = value.substr(cut) + value.substr(0, cut);
    }
    return *this;
}

Str& Str::dedupe()
{
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        if (out.empty() || out.back() != c) out += c;
    }
    value = out;
    return *this;
}

Str& Str::dedupeWords()
{
    const std::vector<std::string> w = splitWhitespace();
    std::string out;
    std::string last;
    for (const std::string& word : w) {
        if (out.empty()) out = word;
        else if (word != last) out += " " + word;
        last = word;
    }
    value = out;
    return *this;
}

// ============================================================
//  8. Slice / Take
// ============================================================

Str& Str::substring(std::size_t pos, std::size_t len)
{
    if (pos >= value.size()) value.clear();
    else value = value.substr(pos, len);
    return *this;
}

Str& Str::takeFirst(std::size_t n)
{
    if (n < value.size()) value.resize(n);
    return *this;
}

Str& Str::takeLast(std::size_t n)
{
    if (n < value.size()) value = value.substr(value.size() - n);
    return *this;
}

Str& Str::dropFirst(std::size_t n)
{
    if (n >= value.size()) value.clear();
    else value.erase(0, n);
    return *this;
}

Str& Str::dropLast(std::size_t n)
{
    if (n >= value.size()) value.clear();
    else value.resize(value.size() - n);
    return *this;
}

Str& Str::between(const std::string& open, const std::string& close)
{
    const std::size_t a = value.find(open);
    if (a == std::string::npos) {
        value.clear();
        return *this;
    }
    const std::size_t start = a + open.size();
    const std::size_t b = value.find(close, start);
    if (b == std::string::npos) value.clear();
    else value = value.substr(start, b - start);
    return *this;
}

Str& Str::substringBefore(const std::string& delim)
{
    const std::size_t p = value.find(delim);
    if (p != std::string::npos) value.resize(p);
    return *this;
}

Str& Str::substringAfter(const std::string& delim)
{
    const std::size_t p = value.find(delim);
    if (p == std::string::npos) value.clear();
    else value = value.substr(p + delim.size());
    return *this;
}

Str& Str::substringBeforeLast(const std::string& delim)
{
    const std::size_t p = value.rfind(delim);
    if (p != std::string::npos) value.resize(p);
    return *this;
}

Str& Str::substringAfterLast(const std::string& delim)
{
    const std::size_t p = value.rfind(delim);
    if (p == std::string::npos) value.clear();
    else value = value.substr(p + delim.size());
    return *this;
}

// ============================================================
//  9. Encode / Decode
// ============================================================

Str& Str::toHex()
{
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(value.size() * 2);
    for (unsigned char c : value) {
        out += digits[c >> 4];
        out += digits[c & 0x0F];
    }
    value = out;
    return *this;
}

Str& Str::fromHex()
{
    std::string out;
    for (std::size_t i = 0; i + 1 < value.size(); i += 2) {
        const int hi = hexVal(value[i]);
        const int lo = hexVal(value[i + 1]);
        if (hi < 0 || lo < 0) break;
        out += static_cast<char>((hi << 4) | lo);
    }
    value = out;
    return *this;
}

Str& Str::rot13()
{
    return caesar(13);
}

Str& Str::caesar(int shift)
{
    int s = shift % 26;
    if (s < 0) s += 26;
    for (char& c : value) {
        if (std::isupper(static_cast<unsigned char>(c))) {
            c = static_cast<char>('A' + (c - 'A' + s) % 26);
        } else if (std::islower(static_cast<unsigned char>(c))) {
            c = static_cast<char>('a' + (c - 'a' + s) % 26);
        }
    }
    return *this;
}

Str& Str::urlEncode()
{
    static const char* digits = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += digits[c >> 4];
            out += digits[c & 0x0F];
        }
    }
    value = out;
    return *this;
}

Str& Str::urlDecode()
{
    std::string out;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            const int hi = hexVal(value[i + 1]);
            const int lo = hexVal(value[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out += static_cast<char>((hi << 4) | lo);
                i += 2;
                continue;
            }
        }
        if (value[i] == '+') out += ' ';
        else out += value[i];
    }
    value = out;
    return *this;
}

Str& Str::htmlEscape()
{
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        switch (c) {
            case '&':  out += "&amp;";  break;
            case '<':  out += "&lt;";   break;
            case '>':  out += "&gt;";   break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&#39;";  break;
            default:   out += c;        break;
        }
    }
    value = out;
    return *this;
}

Str& Str::htmlUnescape()
{
    replaceInPlace(value, "&lt;", "<");
    replaceInPlace(value, "&gt;", ">");
    replaceInPlace(value, "&quot;", "\"");
    replaceInPlace(value, "&#39;", "'");
    replaceInPlace(value, "&amp;", "&");
    return *this;
}

Str& Str::base64Encode()
{
    std::string out;
    unsigned int val = 0;
    int valb = -6;
    for (unsigned char c : value) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(kBase64[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(kBase64[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4 != 0) out.push_back('=');
    value = out;
    return *this;
}

Str& Str::base64Decode()
{
    int table[256];
    for (int& t : table) t = -1;
    for (int i = 0; i < 64; ++i) table[static_cast<unsigned char>(kBase64[i])] = i;

    std::string out;
    unsigned int val = 0;
    int valb = -8;
    for (unsigned char c : value) {
        const int d = table[c];
        // whitespace/newline ko skip karo (wrapped base64 kaat jati thi),
        // '=' padding par decode band
        if (d < 0) {
            if (c == '=') break;
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
            break;
        }
        val = (val << 6) + static_cast<unsigned int>(d);
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<char>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    value = out;
    return *this;
}

// ============================================================
//  10. Path helpers
// ============================================================

Str& Str::appendPath(const std::string& part)
{
    if (part.empty()) return *this;
    if (value.empty()) {
        value = part;
        return *this;
    }
    if (value.back() != '/') value += '/';
    value += (part.front() == '/') ? part.substr(1) : part;
    return *this;
}

Str& Str::normalizeSlashes()
{
    for (char& c : value) {
        if (c == '\\') c = '/';
    }
    return *this;
}

Str& Str::fileName()
{
    const std::size_t p = value.rfind('/');
    if (p != std::string::npos) value = value.substr(p + 1);
    return *this;
}

Str& Str::fileExtension()
{
    const std::size_t dot = extensionDot(value);
    if (dot == std::string::npos) value.clear();
    else value = value.substr(dot + 1);
    return *this;
}

Str& Str::stripExtension()
{
    const std::size_t dot = extensionDot(value);
    if (dot != std::string::npos) value.resize(dot);
    return *this;
}

// ============================================================
//  READ-ONLY QUERIES
// ============================================================

std::size_t Str::length() const { return value.size(); }
std::size_t Str::size() const { return value.size(); }
bool Str::empty() const { return value.empty(); }

char Str::at(std::size_t i) const { return value.at(i); }

char Str::front() const { return value.empty() ? '\0' : value.front(); }
char Str::back() const { return value.empty() ? '\0' : value.back(); }

bool Str::contains(const std::string& s) const { return value.find(s) != std::string::npos; }
bool Str::containsChar(char c) const { return value.find(c) != std::string::npos; }

bool Str::startsWith(const std::string& s) const
{
    return value.size() >= s.size() && value.compare(0, s.size(), s) == 0;
}

bool Str::endsWith(const std::string& s) const
{
    return value.size() >= s.size() && value.compare(value.size() - s.size(), s.size(), s) == 0;
}

int Str::indexOf(const std::string& s, std::size_t from) const
{
    const std::size_t p = value.find(s, from);
    return p == std::string::npos ? -1 : static_cast<int>(p);
}

int Str::lastIndexOf(const std::string& s) const
{
    const std::size_t p = value.rfind(s);
    return p == std::string::npos ? -1 : static_cast<int>(p);
}

int Str::count(const std::string& s) const
{
    if (s.empty()) return 0;
    int n = 0;
    std::size_t pos = 0;
    while ((pos = value.find(s, pos)) != std::string::npos) {
        ++n;
        pos += s.size();
    }
    return n;
}

int Str::countChar(char c) const
{
    return static_cast<int>(std::count(value.begin(), value.end(), c));
}

int Str::compare(const std::string& s) const { return value.compare(s); }

bool Str::equals(const std::string& s) const { return value == s; }

bool Str::equalsIgnoreCase(const std::string& s) const
{
    if (value.size() != s.size()) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (lowerChar(value[i]) != lowerChar(s[i])) return false;
    }
    return true;
}

bool Str::isAlpha() const
{
    if (value.empty()) return false;
    for (char c : value) {
        if (!isAlphaChar(c)) return false;
    }
    return true;
}

bool Str::isDigit() const
{
    if (value.empty()) return false;
    for (char c : value) {
        if (!isDigitChar(c)) return false;
    }
    return true;
}

bool Str::isAlnum() const
{
    if (value.empty()) return false;
    for (char c : value) {
        if (!isAlnumChar(c)) return false;
    }
    return true;
}

bool Str::isInteger() const
{
    if (value.empty()) return false;
    std::size_t i = 0;
    if (value[0] == '+' || value[0] == '-') i = 1;
    if (i >= value.size()) return false;
    for (; i < value.size(); ++i) {
        if (!isDigitChar(value[i])) return false;
    }
    return true;
}

bool Str::isFloat() const
{
    if (value.empty()) return false;
    std::size_t i = 0;
    if (value[i] == '+' || value[i] == '-') ++i;

    bool digits = false;
    while (i < value.size() && isDigitChar(value[i])) {
        ++i;
        digits = true;
    }
    if (i < value.size() && value[i] == '.') {
        ++i;
        while (i < value.size() && isDigitChar(value[i])) {
            ++i;
            digits = true;
        }
    }
    if (!digits) return false;

    if (i < value.size() && (value[i] == 'e' || value[i] == 'E')) {
        ++i;
        if (i < value.size() && (value[i] == '+' || value[i] == '-')) ++i;
        bool expDigits = false;
        while (i < value.size() && isDigitChar(value[i])) {
            ++i;
            expDigits = true;
        }
        if (!expDigits) return false;
    }
    return i == value.size();
}

bool Str::isNumeric() const { return isInteger() || isFloat(); }

bool Str::isBlank() const
{
    for (char c : value) {
        if (!isSpaceChar(c)) return false;
    }
    return true;
}

bool Str::isLower() const
{
    bool hasAlpha = false;
    for (char c : value) {
        if (std::isupper(static_cast<unsigned char>(c))) return false;
        if (isAlphaChar(c)) hasAlpha = true;
    }
    return hasAlpha;
}

bool Str::isUpper() const
{
    bool hasAlpha = false;
    for (char c : value) {
        if (std::islower(static_cast<unsigned char>(c))) return false;
        if (isAlphaChar(c)) hasAlpha = true;
    }
    return hasAlpha;
}

bool Str::isPalindrome() const
{
    std::size_t a = 0;
    std::size_t b = value.size();
    while (a < b) {
        --b;
        if (value[a] != value[b]) return false;
        ++a;
    }
    return true;
}

bool Str::isHexString() const
{
    if (value.empty()) return false;
    for (char c : value) {
        if (hexVal(c) < 0) return false;
    }
    return true;
}

bool Str::isBinaryString() const
{
    if (value.empty()) return false;
    for (char c : value) {
        if (c != '0' && c != '1') return false;
    }
    return true;
}

bool Str::matchesRegex(const std::string& pattern) const
{
    try {
        return std::regex_match(value, std::regex(pattern));
    } catch (const std::regex_error&) {
        return false;
    }
}

std::vector<std::string> Str::split(const std::string& delim) const
{
    std::vector<std::string> out;
    if (value.empty()) return out;                 // "" -> no pieces
    if (delim.empty()) {
        if (!value.empty()) out.push_back(value);
        return out;
    }
    std::size_t start = 0;
    while (true) {
        const std::size_t p = value.find(delim, start);
        if (p == std::string::npos) {
            out.push_back(value.substr(start));
            break;
        }
        out.push_back(value.substr(start, p - start));
        start = p + delim.size();
    }
    return out;
}

std::vector<std::string> Str::splitWhitespace() const
{
    std::vector<std::string> out;
    std::istringstream ss(value);
    std::string token;
    while (ss >> token) out.push_back(token);
    return out;
}

std::vector<std::string> Str::splitLines() const
{
    std::vector<std::string> out;
    if (value.empty()) return out;                 // "" -> no lines
    std::size_t start = 0;
    while (true) {
        std::size_t p = value.find('\n', start);
        std::string line = (p == std::string::npos) ? value.substr(start) : value.substr(start, p - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
        if (p == std::string::npos) break;
        start = p + 1;
        // aakhri '\n' ke baad kuch nahi -> extra khali line nahi
        if (start >= value.size()) break;
    }
    return out;
}

std::vector<std::string> Str::words() const { return splitWhitespace(); }

std::vector<char> Str::chars() const { return std::vector<char>(value.begin(), value.end()); }

int Str::toInt() const
{
    try {
        std::size_t used = 0;
        const int v = std::stoi(value, &used);
        return used == value.size() ? v : 0;       // "12abc" -> 0, "42" -> 42
    } catch (...) {
        return 0;
    }
}

long long Str::toLong() const
{
    try {
        std::size_t used = 0;
        const long long v = std::stoll(value, &used);
        return used == value.size() ? v : 0;
    } catch (...) {
        return 0;
    }
}

double Str::toDouble() const
{
    try {
        std::size_t used = 0;
        const double v = std::stod(value, &used);
        return used == value.size() ? v : 0.0;
    } catch (...) {
        return 0.0;
    }
}

bool Str::toBool() const
{
    const std::string s = lowerCopy(value);
    return s == "true" || s == "1" || s == "yes" || s == "on" || s == "y";
}

Str Str::clone() const { return Str(value); }

Str& Str::swap(Str& other)
{
    value.swap(other.value);
    return *this;
}

} // namespace nova
