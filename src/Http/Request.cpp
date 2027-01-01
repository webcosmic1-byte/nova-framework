// ============================================================
//  nova::Http::Request — implementation
// ============================================================

#include <nova/Http/Request.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace nova {
namespace Http {

namespace {

std::string trimCopy(const std::string& text)
{
    std::size_t b = 0;
    std::size_t e = text.size();
    while (b < e && std::isspace(static_cast<unsigned char>(text[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(text[e - 1]))) --e;
    return text.substr(b, e - b);
}

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool equalsIgnoreCase(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

int hexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Path ke liye decode: %XX decode hota hai lekin '+' ko space nahi banate
// (query/form me '+' = space hota hai, path me literal '+' hota hai).
std::string decodePath(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '%' && i + 2 < text.size()) {
            const int hi = hexDigit(text[i + 1]);
            const int lo = hexDigit(text[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out += static_cast<char>((hi << 4) | lo);
                i += 2;
                continue;
            }
        }
        out += c;
    }
    return out;
}

std::string base64Decode(const std::string& text)
{
    static const std::string table =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    unsigned int value = 0;   // unsigned: shift never overflows (signed shift was UB)
    int bits = 0;
    for (char c : text) {
        if (c == '=' || std::isspace(static_cast<unsigned char>(c))) continue;
        const std::size_t index = table.find(c);
        if (index == std::string::npos) return "";
        value = (value << 6) | static_cast<unsigned int>(index);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((value >> bits) & 0xFFu);
        }
    }
    return out;
}

bool isUnreserved(unsigned char c)
{
    return std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~';
}

} // namespace

// ============================================================
//  url helpers
// ============================================================

std::string Request::urlEncode(const std::string& text)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) {
        if (isUnreserved(c)) {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }
    return out;
}

std::string Request::urlDecode(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '+') {
            out += ' ';
        } else if (c == '%' && i + 2 < text.size()) {
            const int hi = hexDigit(text[i + 1]);
            const int lo = hexDigit(text[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out += static_cast<char>((hi << 4) | lo);
                i += 2;
            } else {
                out += c;
            }
        } else {
            out += c;
        }
    }
    return out;
}

std::map<std::string, std::string> Request::parseQueryString(const std::string& text)
{
    std::map<std::string, std::string> out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t amp = text.find('&', start);
        const std::string part = (amp == std::string::npos)
                                     ? text.substr(start)
                                     : text.substr(start, amp - start);
        if (!part.empty()) {
            const std::size_t eq = part.find('=');
            const std::string key = urlDecode(eq == std::string::npos ? part : part.substr(0, eq));
            const std::string value = (eq == std::string::npos) ? "" : urlDecode(part.substr(eq + 1));
            if (!key.empty()) out[key] = value;
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    return out;
}

std::string Request::buildQueryString(const std::map<std::string, std::string>& values)
{
    std::string out;
    for (const auto& item : values) {
        if (!out.empty()) out += '&';
        out += urlEncode(item.first) + "=" + urlEncode(item.second);
    }
    return out;
}

// ============================================================
//  construction / parsing
// ============================================================

Request::Request() = default;

Request Request::create(const std::string& method, const std::string& path)
{
    Request r;
    r.method_ = method;
    const std::size_t q = path.find('?');
    if (q == std::string::npos) {
        r.rawPath_ = path;
        r.path_ = decodePath(path);
        r.queryString_.clear();
    } else {
        r.rawPath_ = path.substr(0, q);
        r.path_ = decodePath(r.rawPath_);
        r.queryString_ = path.substr(q + 1);
    }
    if (r.path_.empty()) r.path_ = "/";
    r.parseQueryIntoMap();
    return r;
}

Request Request::parse(const std::string& raw)
{
    Request r;
    if (raw.empty()) throw HttpError("Http::Request: empty text");

    // ---- request line ----
    // pehla newline dhoondo, phir uske pehle ka '\r' (agar hai) hatao.
    // Pehle CRLF dhoondhne se mixed endings (\n + CRLF) me pehli header
    // request line me hi ghus jati thi.
    std::size_t lineEnd = raw.size();
    std::size_t nextStart = raw.size();
    const std::size_t nl = raw.find('\n');
    if (nl != std::string::npos) {
        lineEnd = (nl > 0 && raw[nl - 1] == '\r') ? nl - 1 : nl;
        nextStart = nl + 1;
    }
    const std::string rawLine = raw.substr(0, lineEnd == std::string::npos ? raw.size() : lineEnd);
    // RFC 7230 §3.5: leading whitespace wali request line reject (front-end /
    // back-end parsing discrepancy -> request smuggling). Pehle trimCopy leading
    // SP/TAB hata deta tha aur " GET / HTTP/1.1" accept ho jata tha.
    if (!rawLine.empty() && (rawLine[0] == ' ' || rawLine[0] == '\t')) {
        throw HttpError("Http::Request: request line leading whitespace");
    }
    for (char ch : rawLine) {
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (uc < 0x20 || uc == 0x7f) {
            throw HttpError("Http::Request: control character in request line");
        }
    }
    // sirf trailing whitespace hatao (leading nahi)
    std::string requestLine = rawLine;
    while (!requestLine.empty() &&
           (requestLine.back() == ' ' || requestLine.back() == '\t' || requestLine.back() == '\r')) {
        requestLine.pop_back();
    }

    // strict 3-field request line: method SP target SP HTTP-version
    // (pehle istringstream >> extra tokens ignore karta tha: "GET / HTTP/1.1 junk")
    std::string method;
    std::string target;
    std::string protocol;
    {
        const std::size_t sp1 = requestLine.find(' ');
        const std::size_t sp2 = (sp1 == std::string::npos) ? std::string::npos
                                                           : requestLine.find(' ', sp1 + 1);
        if (sp1 == std::string::npos || sp2 == std::string::npos) {
            throw HttpError("Http::Request: bad request line \"" + requestLine + "\"");
        }
        method = requestLine.substr(0, sp1);
        target = requestLine.substr(sp1 + 1, sp2 - sp1 - 1);
        protocol = requestLine.substr(sp2 + 1);
        if (method.empty() || target.empty() || protocol.empty()) {
            throw HttpError("Http::Request: bad request line \"" + requestLine + "\"");
        }
        if (protocol.find(' ') != std::string::npos || protocol.find('\t') != std::string::npos) {
            throw HttpError("Http::Request: extra fields in request line \"" + requestLine + "\"");
        }
    }
    // HTTP-version = "HTTP/" DIGIT "." DIGIT (RFC 7230 §2.6). Pehle sirf prefix
    // check hota tha -> HTTP/abc, HTTP/, HTTP/9.9 sab accept the.
    {
        bool okVersion = (protocol.size() == 8) && protocol.compare(0, 5, "HTTP/") == 0
                      && protocol[5] >= '0' && protocol[5] <= '9' && protocol[6] == '.'
                      && protocol[7] >= '0' && protocol[7] <= '9';
        // sirf 1.0 / 1.1 support karte hain (RFC 7230 §2.6 -> 505/400);
        // pehle "HTTP/9.9" bhi chup-chaap accept ho jata tha
        if (okVersion) {
            const std::string ver = protocol.substr(5);
            if (ver != "1.0" && ver != "1.1") okVersion = false;
        }
        if (!okVersion) {
            throw HttpError("Http::Request: bad protocol \"" + protocol + "\"");
        }
    }
    r.method_ = method;
    r.protocol_ = protocol;

    // target: /path?query  (absolute form http://host/path bhi chalega)
    std::string pathPart = target;
    {
        // absolute-form sirf tab jab target scheme se shuru ho ("http://..."),
        // pehle "://" kisi query value ke andar bhi mil jata tha -> path galat ho jata tha
        const std::size_t schemePos = pathPart.find("://");
        bool hasScheme = false;
        if (schemePos != std::string::npos && schemePos > 0) {
            hasScheme = true;
            for (std::size_t i = 0; i < schemePos; ++i) {
                const char ch = pathPart[i];
                const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
                             || (ch >= '0' && ch <= '9') || ch == '+' || ch == '-' || ch == '.';
                if (!ok) { hasScheme = false; break; }
            }
        }
        if (hasScheme) {
            // authority ke baad path ka '/' aur query ka '?' — jo pehle aaye wahi jeeta.
            // Pehle sirf '/' dhoondha jata tha, isliye "http://host?next=/home" me
            // query ke andar wala '/' path ban jata tha aur query gayab ho jati thi.
            const std::size_t slash = pathPart.find('/', schemePos + 3);
            const std::size_t qpos = pathPart.find('?', schemePos + 3);
            if (qpos != std::string::npos && (slash == std::string::npos || qpos < slash)) {
                // "http://host?x=1" — slash nahi hai to path "/" aur query bachi rahe
                pathPart = "/" + pathPart.substr(qpos);
            } else if (slash != std::string::npos) {
                pathPart = pathPart.substr(slash);
            } else {
                pathPart = "/";             // "http://host" — path "/"
            }
        }
    }
    const std::size_t q = pathPart.find('?');
    if (q == std::string::npos) {
        r.rawPath_ = pathPart;
        r.path_ = decodePath(pathPart);
        r.queryString_.clear();
    } else {
        r.rawPath_ = pathPart.substr(0, q);
        r.path_ = decodePath(r.rawPath_);
        r.queryString_ = pathPart.substr(q + 1);
    }
    if (r.path_.empty()) r.path_ = "/";

    // ---- headers ----
    std::size_t pos = nextStart;
    bool bodyStartsNow = false;
    while (pos < raw.size()) {
        std::size_t eol = raw.find('\n', pos);
        std::string lineText;
        if (eol == std::string::npos) {
            lineText = raw.substr(pos);
            pos = raw.size();
        } else {
            lineText = raw.substr(pos, eol - pos);
            pos = eol + 1;
        }
        if (!lineText.empty() && lineText.back() == '\r') lineText.pop_back();
        if (lineText.empty()) {
            bodyStartsNow = true;
            break;
        }
        const std::size_t colon = lineText.find(':');
        if (colon == std::string::npos) {
            throw HttpError("Http::Request: bad header line \"" + lineText + "\"");
        }
        // RFC 7230: header name ke baad colon se pehle whitespace allowed nahi (smuggling)
        if (colon == 0 || lineText[colon - 1] == ' ' || lineText[colon - 1] == '\t') {
            throw HttpError("Http::Request: bad header name \"" + lineText.substr(0, colon) + "\"");
        }
        const std::string name = lineText.substr(0, colon);
        // header name me control chars / spaces nahi
        for (char ch : name) {
            const unsigned char uc = static_cast<unsigned char>(ch);
            if (uc <= 0x20 || uc == 0x7f) throw HttpError("Http::Request: bad header name");
        }
        const std::string value = trimCopy(lineText.substr(colon + 1));
        if (name.empty()) throw HttpError("Http::Request: empty header name");
        // header value me NUL / CR / LF nahi (RFC 7230 §3.2.4)
        if (value.find('\0') != std::string::npos || value.find('\r') != std::string::npos ||
            value.find('\n') != std::string::npos) {
            throw HttpError("Http::Request: bad header value");
        }
        r.headers_.emplace_back(name, value);
    }
    // smuggling guard: alag-alag duplicate Content-Length, ya Transfer-Encoding
    bool hasCl = false;
    std::size_t declaredLength = 0;
    {
        std::string firstCl;
        bool sawCl = false;
        for (const auto& h : r.headers_) {
            if (equalsIgnoreCase(h.first, "Transfer-Encoding")) {
                throw HttpError("Http::Request: Transfer-Encoding support nahi hai");
            }
            if (equalsIgnoreCase(h.first, "Content-Length")) {
                if (sawCl && h.second != firstCl) {
                    throw HttpError("Http::Request: conflict duplicate Content-Length");
                }
                sawCl = true;
                firstCl = h.second;
            }
        }
        // body clamp ke liye valid Content-Length nikalo (digits only, overflow-safe).
        // Galat value (jaise "abc" ya "5, 5") par chup-chaap ignore nahi karte —
        // warna hasCl false reh jata tha aur poora baaki buffer body ban jata tha.
        // Server ka parseHeadInfo() bhi aise par 400 deta hai, to yahan bhi throw.
        if (sawCl) {
            bool okDigits = !firstCl.empty();
            std::size_t parsed = 0;
            for (char c : firstCl) {
                if (c < '0' || c > '9') { okDigits = false; break; }
                if (parsed > (static_cast<std::size_t>(-1) - 9) / 10) { okDigits = false; break; }
                parsed = parsed * 10 + static_cast<std::size_t>(c - '0');
            }
            if (!okDigits) {
                throw HttpError("Http::Request: bad Content-Length \"" + firstCl + "\"");
            }
            hasCl = true;
            declaredLength = parsed;
        }
    }

    if (bodyStartsNow && pos < raw.size()) {
        // Content-Length ho to utne hi bytes body me lo — warna pipelined agla
        // request bhi body me ghus jata tha
        std::size_t take = raw.size() - pos;
        if (hasCl && declaredLength < take) take = declaredLength;
        r.body_ = raw.substr(pos, take);
    }

    r.parseQueryIntoMap();
    r.parseCookies();
    return r;
}

bool Request::tryParse(const std::string& raw, Request& out)
{
    try {
        out = parse(raw);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool Request::isValid(const std::string& raw)
{
    Request tmp;
    return tryParse(raw, tmp);
}

void Request::parseQueryIntoMap()
{
    query_ = parseQueryString(queryString_);
}

void Request::parseCookies()
{
    cookies_.clear();
    // RFC 6265 §5.4: ek se zyada Cookie header lines ko ";" se juda ek header
    // maano (pehle header() sirf pehli line deta tha -> baaki cookies gayab)
    std::string text;
    for (const auto& h : headers_) {
        if (equalsIgnoreCase(h.first, "Cookie")) {
            if (!text.empty()) text += "; ";
            text += h.second;
        }
    }
    if (text.empty()) return;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t semi = text.find(';', start);
        const std::string part = trimCopy((semi == std::string::npos)
                                              ? text.substr(start)
                                              : text.substr(start, semi - start));
        if (!part.empty()) {
            const std::size_t eq = part.find('=');
            if (eq != std::string::npos) {
                const std::string name = trimCopy(part.substr(0, eq));
                std::string value = trimCopy(part.substr(eq + 1));
                if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
                    value = value.substr(1, value.size() - 2);
                }
                if (!name.empty()) cookies_[name] = value;
            }
        }
        if (semi == std::string::npos) break;
        start = semi + 1;
    }
}

// ============================================================
//  method
// ============================================================

const std::string& Request::method() const
{
    return method_;
}

Request& Request::setMethod(const std::string& method)
{
    method_ = method;
    return *this;
}

bool Request::isMethod(const std::string& method) const
{
    return equalsIgnoreCase(method_, method);
}

bool Request::isGet() const { return isMethod("GET"); }
bool Request::isPost() const { return isMethod("POST"); }
bool Request::isPut() const { return isMethod("PUT"); }
bool Request::isPatch() const { return isMethod("PATCH"); }
bool Request::isDelete() const { return isMethod("DELETE"); }
bool Request::isHead() const { return isMethod("HEAD"); }
bool Request::isOptions() const { return isMethod("OPTIONS"); }

// ============================================================
//  path / query string
// ============================================================

const std::string& Request::path() const
{
    return path_;
}

Request& Request::setPath(const std::string& path)
{
    rawPath_ = path;
    path_ = decodePath(path);
    if (path_.empty()) path_ = "/";
    return *this;
}

const std::string& Request::rawPath() const
{
    return rawPath_;
}

const std::string& Request::queryString() const
{
    return queryString_;
}

Request& Request::setQueryString(const std::string& text)
{
    queryString_ = text;
    parseQueryIntoMap();
    return *this;
}

std::string Request::uri() const
{
    // Pehle thread_local reference return hota tha — doosri request usi thread par
    // aane se purana reference badal jata tha. Ab value return hoti hai.
    std::string out = path_;
    if (!queryString_.empty()) out += "?" + queryString_;
    return out;
}

std::string Request::scheme() const
{
    return secure_ ? "https" : "http";
}

std::string Request::host() const
{
    return header("Host");
}

std::string Request::hostName() const
{
    const std::string h = host();
    if (h.empty()) return "";
    if (h.front() == '[') {                      // [::1]:8080
        const std::size_t close = h.find(']');
        return close == std::string::npos ? h : h.substr(0, close + 1);
    }
    const std::size_t colon = h.find(':');
    return colon == std::string::npos ? h : h.substr(0, colon);
}

int Request::port() const
{
    const std::string h = host();
    if (h.empty()) return secure_ ? 443 : 80;
    if (h.front() == '[') {
        const std::size_t close = h.find("]:");
        if (close == std::string::npos) return secure_ ? 443 : 80;
        try {
            return std::stoi(h.substr(close + 2));
        } catch (...) {
            return secure_ ? 443 : 80;
        }
    }
    const std::size_t colon = h.rfind(':');
    if (colon == std::string::npos) return secure_ ? 443 : 80;
    try {
        return std::stoi(h.substr(colon + 1));
    } catch (...) {
        return secure_ ? 443 : 80;
    }
}

const std::string& Request::protocol() const
{
    return protocol_;
}

Request& Request::setProtocol(const std::string& protocol)
{
    protocol_ = protocol;
    return *this;
}

bool Request::isSecure() const
{
    return secure_;
}

Request& Request::setSecure(bool on)
{
    secure_ = on;
    return *this;
}

std::string Request::baseUrl() const
{
    return scheme() + "://" + host();
}

std::string Request::url() const
{
    return baseUrl() + uri();
}

// ============================================================
//  query parameters
// ============================================================

const std::map<std::string, std::string>& Request::query() const
{
    return query_;
}

bool Request::hasQuery(const std::string& name) const
{
    return query_.find(name) != query_.end();
}

std::string Request::queryParam(const std::string& name, const std::string& defaultValue) const
{
    const auto it = query_.find(name);
    return it == query_.end() ? defaultValue : it->second;
}

int Request::queryInt(const std::string& name, int defaultValue) const
{
    const auto it = query_.find(name);
    if (it == query_.end() || it->second.empty()) return defaultValue;
    try {
        std::size_t used = 0;
        const int value = std::stoi(it->second, &used);
        if (used != it->second.size()) return defaultValue;
        return value;
    } catch (...) {
        return defaultValue;
    }
}

double Request::queryDouble(const std::string& name, double defaultValue) const
{
    const auto it = query_.find(name);
    if (it == query_.end() || it->second.empty()) return defaultValue;
    try {
        std::size_t used = 0;
        const double value = std::stod(it->second, &used);
        if (used != it->second.size()) return defaultValue;
        return value;
    } catch (...) {
        return defaultValue;
    }
}

bool Request::queryBool(const std::string& name, bool defaultValue) const
{
    const auto it = query_.find(name);
    if (it == query_.end()) return defaultValue;
    const std::string value = lowerCopy(it->second);
    if (value == "1" || value == "true" || value == "yes" || value == "on") return true;
    if (value == "0" || value == "false" || value == "no" || value == "off" || value.empty()) return false;
    return defaultValue;
}

Request& Request::setQueryParam(const std::string& name, const std::string& value)
{
    query_[name] = value;

    // queryString_ ko in-place update karo: baaki params ka original order,
    // duplicate keys aur percent-encoding bache rahe. Pehle poora string map se
    // dobara banta tha (buildQueryString) -> order/encoding kho jate the.
    const std::string encodedName = urlEncode(name);
    const std::string encodedValue = urlEncode(value);
    std::string out;
    bool replaced = false;
    std::size_t start = 0;
    while (start <= queryString_.size()) {
        const std::size_t amp = queryString_.find('&', start);
        const std::string part = (amp == std::string::npos)
                                     ? queryString_.substr(start)
                                     : queryString_.substr(start, amp - start);
        if (!part.empty()) {
            if (!out.empty()) out += '&';
            const std::size_t eq = part.find('=');
            const std::string rawKey = (eq == std::string::npos) ? part : part.substr(0, eq);
            if (!replaced && urlDecode(rawKey) == name) {
                out += encodedName + "=" + encodedValue;
                replaced = true;
            } else {
                out += part;
            }
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    if (!replaced) {
        if (!out.empty()) out += '&';
        out += encodedName + "=" + encodedValue;
    }
    queryString_ = out;
    return *this;
}

Request& Request::removeQueryParam(const std::string& name)
{
    query_.erase(name);

    // Sirf matching param hatao, baaki original order/encoding waise hi rahe.
    std::string out;
    std::size_t start = 0;
    while (start <= queryString_.size()) {
        const std::size_t amp = queryString_.find('&', start);
        const std::string part = (amp == std::string::npos)
                                     ? queryString_.substr(start)
                                     : queryString_.substr(start, amp - start);
        if (!part.empty()) {
            const std::size_t eq = part.find('=');
            const std::string rawKey = (eq == std::string::npos) ? part : part.substr(0, eq);
            if (urlDecode(rawKey) != name) {
                if (!out.empty()) out += '&';
                out += part;
            }
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    queryString_ = out;
    return *this;
}

std::size_t Request::queryCount() const
{
    return query_.size();
}

// ============================================================
//  headers
// ============================================================

bool Request::hasHeader(const std::string& name) const
{
    for (const auto& h : headers_) {
        if (equalsIgnoreCase(h.first, name)) return true;
    }
    return false;
}

std::string Request::header(const std::string& name, const std::string& defaultValue) const
{
    for (const auto& h : headers_) {
        if (equalsIgnoreCase(h.first, name)) return h.second;
    }
    return defaultValue;
}

int Request::headerInt(const std::string& name, int defaultValue) const
{
    const std::string text = trimCopy(header(name));
    if (text.empty()) return defaultValue;
    try {
        std::size_t used = 0;
        const int value = std::stoi(text, &used);
        if (used != text.size()) return defaultValue;
        return value;
    } catch (...) {
        return defaultValue;
    }
}

namespace {
// CR / LF / NUL wale header name/value se header injection hota hai
bool badHeaderText(const std::string& text)
{
    return text.find('\r') != std::string::npos || text.find('\n') != std::string::npos ||
           text.find('\0') != std::string::npos;
}
} // namespace

Request& Request::setHeader(const std::string& name, const std::string& value)
{
    if (name.empty() || badHeaderText(name) || badHeaderText(value)) {
        throw HttpError("Http::Request::setHeader: bad header name/value");
    }
    for (auto& h : headers_) {
        if (equalsIgnoreCase(h.first, name)) {
            h.first = name;
            h.second = value;
            return *this;
        }
    }
    headers_.emplace_back(name, value);
    return *this;
}

Request& Request::addHeader(const std::string& name, const std::string& value)
{
    if (name.empty() || badHeaderText(name) || badHeaderText(value)) {
        throw HttpError("Http::Request::addHeader: bad header name/value");
    }
    for (auto& h : headers_) {
        if (equalsIgnoreCase(h.first, name)) {
            // Cookie ';' se separate hota hai, baaki ', '
            h.second += (equalsIgnoreCase(name, "Cookie") ? "; " : ", ") + value;
            return *this;
        }
    }
    headers_.emplace_back(name, value);
    return *this;
}

Request& Request::removeHeader(const std::string& name)
{
    headers_.erase(std::remove_if(headers_.begin(), headers_.end(),
                                  [&](const std::pair<std::string, std::string>& h) {
                                      return equalsIgnoreCase(h.first, name);
                                  }),
                   headers_.end());
    return *this;
}

std::map<std::string, std::string> Request::headers() const
{
    std::map<std::string, std::string> out;
    for (const auto& h : headers_) out.emplace(h.first, h.second);   // header() jaisa first-wins
    return out;
}

std::vector<std::string> Request::headerNames() const
{
    std::vector<std::string> out;
    out.reserve(headers_.size());
    for (const auto& h : headers_) out.push_back(h.first);
    return out;
}

std::size_t Request::headerCount() const
{
    return headers_.size();
}

std::string Request::contentType() const
{
    const std::string type = header("Content-Type");
    const std::size_t semi = type.find(';');
    return trimCopy(semi == std::string::npos ? type : type.substr(0, semi));
}

std::size_t Request::contentLength() const
{
    const std::string text = trimCopy(header("Content-Length"));
    if (text.empty()) return 0;
    try {
        // sirf digits (std::stoll "+5" / " 5" / "5 " bhi leta hai)
        for (char ch : text) {
            if (ch < '0' || ch > '9') return 0;
        }
        std::size_t used = 0;
        const long long value = std::stoll(text, &used);
        if (used != text.size() || value < 0) return 0;
        return static_cast<std::size_t>(value);
    } catch (...) {
        return 0;
    }
}

std::string Request::userAgent() const
{
    return header("User-Agent");
}

std::string Request::referer() const
{
    return header("Referer");
}

std::string Request::accept() const
{
    return header("Accept");
}

std::string Request::authorization() const
{
    return header("Authorization");
}

bool Request::hasAuthorization() const
{
    return hasHeader("Authorization") && !authorization().empty();
}

std::string Request::bearerToken() const
{
    const std::string text = trimCopy(authorization());
    if (text.size() > 7 && equalsIgnoreCase(text.substr(0, 7), "Bearer ")) {
        return trimCopy(text.substr(7));
    }
    return "";
}

bool Request::basicAuth(std::string& user, std::string& password) const
{
    const std::string text = trimCopy(authorization());
    if (text.size() <= 6 || !equalsIgnoreCase(text.substr(0, 6), "Basic ")) return false;
    const std::string decoded = base64Decode(trimCopy(text.substr(6)));
    const std::size_t colon = decoded.find(':');
    if (colon == std::string::npos) return false;
    user = decoded.substr(0, colon);
    password = decoded.substr(colon + 1);
    return true;
}

// ============================================================
//  body
// ============================================================

const std::string& Request::body() const
{
    return body_;
}

Request& Request::setBody(const std::string& body)
{
    body_ = body;
    return *this;
}

std::size_t Request::bodySize() const
{
    return body_.size();
}

bool Request::hasBody() const
{
    return !body_.empty();
}

bool Request::isJson() const
{
    const std::string type = lowerCopy(contentType());
    return type == "application/json" || (type.size() > 5 && type.substr(type.size() - 5) == "+json");
}

bool Request::isForm() const
{
    return lowerCopy(contentType()) == "application/x-www-form-urlencoded";
}

bool Request::isMultipart() const
{
    return lowerCopy(contentType()).rfind("multipart/", 0) == 0;
}

Json Request::json() const
{
    return Json::parse(body_);
}

bool Request::tryJson(Json& out) const
{
    return Json::tryParse(body_, out);
}

std::map<std::string, std::string> Request::form() const
{
    return parseQueryString(body_);
}

std::string Request::formParam(const std::string& name, const std::string& defaultValue) const
{
    const auto form = this->form();
    const auto it = form.find(name);
    return it == form.end() ? defaultValue : it->second;
}

// ============================================================
//  cookies
// ============================================================

bool Request::hasCookie(const std::string& name) const
{
    return cookies_.find(name) != cookies_.end();
}

std::string Request::cookie(const std::string& name, const std::string& defaultValue) const
{
    const auto it = cookies_.find(name);
    return it == cookies_.end() ? defaultValue : it->second;
}

const std::map<std::string, std::string>& Request::cookies() const
{
    return cookies_;
}

Request& Request::setCookie(const std::string& name, const std::string& value)
{
    cookies_[name] = value;
    return *this;
}

Request& Request::removeCookie(const std::string& name)
{
    cookies_.erase(name);
    return *this;
}

// ============================================================
//  route parameters
// ============================================================

bool Request::hasParam(const std::string& name) const
{
    return params_.find(name) != params_.end();
}

std::string Request::param(const std::string& name, const std::string& defaultValue) const
{
    const auto it = params_.find(name);
    return it == params_.end() ? defaultValue : it->second;
}

int Request::paramInt(const std::string& name, int defaultValue) const
{
    const auto it = params_.find(name);
    if (it == params_.end() || it->second.empty()) return defaultValue;
    try {
        std::size_t used = 0;
        const int value = std::stoi(it->second, &used);
        if (used != it->second.size()) return defaultValue;
        return value;
    } catch (...) {
        return defaultValue;
    }
}

Request& Request::setParam(const std::string& name, const std::string& value)
{
    params_[name] = value;
    return *this;
}

Request& Request::setParams(const std::map<std::string, std::string>& params)
{
    params_ = params;
    return *this;
}

const std::map<std::string, std::string>& Request::params() const
{
    return params_;
}

// ============================================================
//  attributes
// ============================================================

bool Request::hasAttribute(const std::string& name) const
{
    return attributes_.find(name) != attributes_.end();
}

std::string Request::attribute(const std::string& name, const std::string& defaultValue) const
{
    const auto it = attributes_.find(name);
    return it == attributes_.end() ? defaultValue : it->second;
}

Request& Request::setAttribute(const std::string& name, const std::string& value)
{
    attributes_[name] = value;
    return *this;
}

Request& Request::removeAttribute(const std::string& name)
{
    attributes_.erase(name);
    return *this;
}

const std::map<std::string, std::string>& Request::attributes() const
{
    return attributes_;
}

// ============================================================
//  client info
// ============================================================

const std::string& Request::remoteAddress() const
{
    return remoteAddress_;
}

Request& Request::setRemoteAddress(const std::string& address)
{
    remoteAddress_ = address;
    return *this;
}

int Request::remotePort() const
{
    return remotePort_;
}

Request& Request::setRemotePort(int port)
{
    remotePort_ = port;
    return *this;
}

// ============================================================
//  misc
// ============================================================

bool Request::isAjax() const
{
    return equalsIgnoreCase(header("X-Requested-With"), "XMLHttpRequest");
}

bool Request::wantsJson() const
{
    const std::string text = lowerCopy(accept());
    if (text.find("application/json") != std::string::npos) return true;
    if (text.find("+json") != std::string::npos) return true;
    return false;
}

bool Request::accepts(const std::string& type) const
{
    const std::string text = lowerCopy(accept());
    if (text.empty()) return false;
    if (text.find("*/*") != std::string::npos) return true;
    return text.find(lowerCopy(type)) != std::string::npos;
}

std::vector<std::string> Request::segments() const
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start < path_.size()) {
        if (path_[start] == '/') {
            ++start;
            continue;
        }
        std::size_t end = path_.find('/', start);
        if (end == std::string::npos) end = path_.size();
        out.push_back(path_.substr(start, end - start));
        start = end;
    }
    return out;
}

std::string Request::segment(std::size_t index, const std::string& defaultValue) const
{
    const auto parts = segments();
    return index < parts.size() ? parts[index] : defaultValue;
}

std::size_t Request::segmentCount() const
{
    return segments().size();
}

std::string Request::toRaw() const
{
    std::string out;
    // path() percent-decoded hai -> wire par rawPath() hi jana chahiye
    const std::string target = rawPath_ + (queryString_.empty() ? std::string() : "?" + queryString_);
    out += method_ + " " + target + " " + protocol_ + "\r\n";
    for (const auto& h : headers_) {
        out += h.first + ": " + h.second + "\r\n";
    }
    out += "\r\n";
    out += body_;
    return out;
}

std::string Request::toString() const
{
    return method_ + " " + uri() + " " + protocol_;
}

Request& Request::clear()
{
    *this = Request();
    return *this;
}

bool Request::operator==(const Request& other) const
{
    return method_ == other.method_ && path_ == other.path_
        && queryString_ == other.queryString_ && protocol_ == other.protocol_
        && headers_ == other.headers_ && body_ == other.body_;
}

bool Request::operator!=(const Request& other) const
{
    return !(*this == other);
}

} // namespace Http
} // namespace nova
