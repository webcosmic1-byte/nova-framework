// ============================================================
//  nova::Http::Response — implementation
// ============================================================

#include <nova/Http/Response.hpp>

#include <algorithm>
#include <cctype>
#include <ctime>

namespace nova {
namespace Http {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// Header name/value me CR/LF/control chars nahi hone chahiye (response splitting).
// User input se aaya data header me dala to wo sanitize ho jata hai.
// Comment ke mutabik: saare C0 (0x00-0x1F) + DEL (0x7F) hata do — pehle sirf
// \r, \n aur \0 hate the, baaki control bytes (jaise \x0b, \x1b) nikal jate the.
std::string cleanHeaderText(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (uc <= 0x1F || uc == 0x7F) continue;
        out += c;
    }
    return out;
}

// Header NAME me ':' aur ' ' bhi illegal hain (RFC 7230 token) — inhe bhi hata do
// (warna "X: Y" jaisa naam value ko split kar sakta hai).
std::string cleanHeaderName(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (uc <= 0x20 || uc == 0x7F || uc == ':') continue;
        out += c;
    }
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

std::string httpDateNow()
{
    static const char* days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s, %02d %s %04d %02d:%02d:%02d GMT",
                  days[tm.tm_wday % 7], tm.tm_mday, months[tm.tm_mon % 12],
                  tm.tm_year + 1900, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buf);
}

} // namespace

// ============================================================
//  construction
// ============================================================

Response::Response() = default;

Response::Response(int status) : status_(status)
{
    if (!isValidStatus(status)) {
        throw std::out_of_range("Http::Response: status " + std::to_string(status) + " out of range (100-599)");
    }
}

Response::Response(int status, const std::string& body) : status_(status), body_(body)
{
    if (!isValidStatus(status)) {
        throw std::out_of_range("Http::Response: status " + std::to_string(status) + " out of range (100-599)");
    }
}

// ============================================================
//  factories: 2xx
// ============================================================

Response Response::ok(const std::string& body)
{
    return Response(Status::OK, body);
}

Response Response::created(const std::string& body)
{
    return Response(Status::Created, body);
}

Response Response::accepted(const std::string& body)
{
    return Response(Status::Accepted, body);
}

Response Response::noContent()
{
    return Response(Status::NoContent);
}

Response Response::empty(int status)
{
    return Response(status);
}

// ============================================================
//  factories: 3xx
// ============================================================

Response Response::redirect(const std::string& url, int status)
{
    Response res(status);
    res.setHeader("Location", url);
    return res;
}

Response Response::movedPermanently(const std::string& url)
{
    return redirect(url, Status::MovedPermanently);
}

Response Response::found(const std::string& url)
{
    return redirect(url, Status::Found);
}

Response Response::seeOther(const std::string& url)
{
    return redirect(url, Status::SeeOther);
}

Response Response::temporaryRedirect(const std::string& url)
{
    return redirect(url, Status::TemporaryRedirect);
}

Response Response::permanentRedirect(const std::string& url)
{
    return redirect(url, Status::PermanentRedirect);
}

Response Response::notModified()
{
    return Response(Status::NotModified);
}

// ============================================================
//  factories: 4xx
// ============================================================

Response Response::badRequest(const std::string& message)
{
    return error(Status::BadRequest, message);
}

Response Response::unauthorized(const std::string& message)
{
    return error(Status::Unauthorized, message);
}

Response Response::forbidden(const std::string& message)
{
    return error(Status::Forbidden, message);
}

Response Response::notFound(const std::string& message)
{
    return error(Status::NotFound, message);
}

Response Response::methodNotAllowed(const std::string& message)
{
    return error(Status::MethodNotAllowed, message);
}

Response Response::conflict(const std::string& message)
{
    return error(Status::Conflict, message);
}

Response Response::unprocessable(const std::string& message)
{
    return error(Status::UnprocessableEntity, message);
}

Response Response::tooManyRequests(const std::string& message)
{
    return error(Status::TooManyRequests, message);
}

// ============================================================
//  factories: 5xx
// ============================================================

Response Response::serverError(const std::string& message)
{
    return error(Status::InternalServerError, message);
}

Response Response::notImplemented(const std::string& message)
{
    return error(Status::NotImplemented, message);
}

Response Response::badGateway(const std::string& message)
{
    return error(Status::BadGateway, message);
}

Response Response::serviceUnavailable(const std::string& message)
{
    return error(Status::ServiceUnavailable, message);
}

Response Response::gatewayTimeout(const std::string& message)
{
    return error(Status::GatewayTimeout, message);
}

// ============================================================
//  factories: any status / content type
// ============================================================

Response Response::error(int status, const std::string& message)
{
    Response res(status);
    res.setContentType("text/plain; charset=utf-8");
    res.setBody(message.empty() ? statusTextFor(status) : message);
    return res;
}

Response Response::html(const std::string& body, int status)
{
    Response res(status, body);
    res.setContentType("text/html; charset=utf-8");
    return res;
}

Response Response::text(const std::string& body, int status)
{
    Response res(status, body);
    res.setContentType("text/plain; charset=utf-8");
    return res;
}

Response Response::json(const Json& data, int status)
{
    Response res(status);
    res.setContentType("application/json; charset=utf-8");
    res.setBody(data.dump());
    return res;
}

Response Response::jsonError(int status, const std::string& message)
{
    Json body = Json::object();
    body["error"] = message;
    body["status"] = status;
    return json(body, status);
}

// ============================================================
//  status
// ============================================================

int Response::status() const
{
    return status_;
}

Response& Response::setStatus(int status)
{
    if (!isValidStatus(status)) {
        throw std::out_of_range("Http::Response: status " + std::to_string(status) + " out of range (100-599)");
    }
    status_ = status;
    return *this;
}

std::string Response::statusText() const
{
    return statusTextFor(status_);
}

std::string Response::statusLine() const
{
    return protocol_ + " " + std::to_string(status_) + " " + statusText();
}

bool Response::isValidStatus(int status)
{
    return status >= 100 && status <= 599;
}

std::string Response::statusTextFor(int status)
{
    switch (status) {
        case 100: return "Continue";
        case 101: return "Switching Protocols";
        case 102: return "Processing";
        case 103: return "Early Hints";
        case 200: return "OK";
        case 201: return "Created";
        case 202: return "Accepted";
        case 203: return "Non-Authoritative Information";
        case 204: return "No Content";
        case 205: return "Reset Content";
        case 206: return "Partial Content";
        case 207: return "Multi-Status";
        case 208: return "Already Reported";
        case 226: return "IM Used";
        case 300: return "Multiple Choices";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 303: return "See Other";
        case 304: return "Not Modified";
        case 305: return "Use Proxy";
        case 306: return "Switch Proxy";
        case 307: return "Temporary Redirect";
        case 308: return "Permanent Redirect";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 402: return "Payment Required";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 406: return "Not Acceptable";
        case 407: return "Proxy Authentication Required";
        case 408: return "Request Timeout";
        case 409: return "Conflict";
        case 410: return "Gone";
        case 411: return "Length Required";
        case 412: return "Precondition Failed";
        case 413: return "Payload Too Large";
        case 414: return "URI Too Long";
        case 415: return "Unsupported Media Type";
        case 416: return "Range Not Satisfiable";
        case 417: return "Expectation Failed";
        case 418: return "I'm a teapot";
        case 421: return "Misdirected Request";
        case 422: return "Unprocessable Entity";
        case 423: return "Locked";
        case 424: return "Failed Dependency";
        case 425: return "Too Early";
        case 426: return "Upgrade Required";
        case 428: return "Precondition Required";
        case 429: return "Too Many Requests";
        case 431: return "Request Header Fields Too Large";
        case 451: return "Unavailable For Legal Reasons";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 502: return "Bad Gateway";
        case 503: return "Service Unavailable";
        case 504: return "Gateway Timeout";
        case 505: return "HTTP Version Not Supported";
        case 506: return "Variant Also Negotiates";
        case 507: return "Insufficient Storage";
        case 508: return "Loop Detected";
        case 510: return "Not Extended";
        case 511: return "Network Authentication Required";
        default: return "";
    }
}

bool Response::isOk() const
{
    return status_ == 200;
}

bool Response::isInformational() const
{
    return status_ >= 100 && status_ < 200;
}

bool Response::isSuccessful() const
{
    return status_ >= 200 && status_ < 300;
}

bool Response::isRedirection() const
{
    return status_ >= 300 && status_ < 400;
}

bool Response::isClientError() const
{
    return status_ >= 400 && status_ < 500;
}

bool Response::isServerError() const
{
    return status_ >= 500 && status_ < 600;
}

bool Response::isError() const
{
    return status_ >= 400;
}

int Response::statusClass() const
{
    return status_ / 100;
}

// ============================================================
//  protocol
// ============================================================

const std::string& Response::protocol() const
{
    return protocol_;
}

Response& Response::setProtocol(const std::string& protocol)
{
    // status line me CR/LF/NUL se response splitting ho sakta tha (headers already clean hote hain)
    std::string clean;
    clean.reserve(protocol.size());
    for (char ch : protocol) {
        if (ch == '\r' || ch == '\n' || ch == '\0') continue;
        clean += ch;
    }
    protocol_ = clean;
    return *this;
}

// ============================================================
//  headers
// ============================================================

Response& Response::setHeader(const std::string& name, const std::string& value)
{
    const std::string cleanName = cleanHeaderName(name);
    const std::string cleanValue = cleanHeaderText(value);
    if (cleanName.empty()) return *this;
    for (auto& h : headers_) {
        if (equalsIgnoreCase(h.first, cleanName)) {
            h.first = cleanName;
            h.second = cleanValue;
            return *this;
        }
    }
    headers_.emplace_back(cleanName, cleanValue);
    return *this;
}

Response& Response::addHeader(const std::string& name, const std::string& value)
{
    const std::string cleanName = cleanHeaderName(name);
    const std::string cleanValue = cleanHeaderText(value);
    if (cleanName.empty()) return *this;
    for (auto& h : headers_) {
        if (equalsIgnoreCase(h.first, cleanName)) {
            h.second += ", " + cleanValue;
            return *this;
        }
    }
    headers_.emplace_back(cleanName, cleanValue);
    return *this;
}

Response& Response::removeHeader(const std::string& name)
{
    headers_.erase(std::remove_if(headers_.begin(), headers_.end(),
                                  [&](const std::pair<std::string, std::string>& h) {
                                      return equalsIgnoreCase(h.first, name);
                                  }),
                   headers_.end());
    return *this;
}

bool Response::hasHeader(const std::string& name) const
{
    for (const auto& h : headers_) {
        if (equalsIgnoreCase(h.first, name)) return true;
    }
    return false;
}

std::string Response::header(const std::string& name, const std::string& defaultValue) const
{
    for (const auto& h : headers_) {
        if (equalsIgnoreCase(h.first, name)) return h.second;
    }
    return defaultValue;
}

std::map<std::string, std::string> Response::headers() const
{
    std::map<std::string, std::string> out;
    for (const auto& h : headers_) out[h.first] = h.second;
    return out;
}

std::vector<std::string> Response::headerNames() const
{
    std::vector<std::string> out;
    out.reserve(headers_.size());
    for (const auto& h : headers_) out.push_back(h.first);
    return out;
}

std::size_t Response::headerCount() const
{
    return headers_.size();
}

Response& Response::setContentType(const std::string& type)
{
    return setHeader("Content-Type", type);
}

std::string Response::contentType() const
{
    return header("Content-Type");
}

Response& Response::setContentLength(std::size_t length)
{
    return setHeader("Content-Length", std::to_string(length));
}

Response& Response::setLocation(const std::string& url)
{
    return setHeader("Location", url);
}

std::string Response::location() const
{
    return header("Location");
}

Response& Response::setAllow(const std::vector<std::string>& methods)
{
    std::string value;
    for (const auto& m : methods) {
        if (!value.empty()) value += ", ";
        value += m;
    }
    return setHeader("Allow", value);
}

Response& Response::setCacheControl(const std::string& value)
{
    return setHeader("Cache-Control", value);
}

std::string Response::cacheControl() const
{
    return header("Cache-Control");
}

Response& Response::setEtag(const std::string& etag)
{
    return setHeader("ETag", etag);
}

std::string Response::etag() const
{
    return header("ETag");
}

Response& Response::setServer(const std::string& name)
{
    return setHeader("Server", name);
}

Response& Response::setConnection(const std::string& value)
{
    return setHeader("Connection", value);
}

Response& Response::setDateNow()
{
    return setHeader("Date", httpDateNow());
}

// ============================================================
//  body
// ============================================================

const std::string& Response::body() const
{
    return body_;
}

Response& Response::setBody(const std::string& body)
{
    body_ = body;
    return *this;
}

Response& Response::appendBody(const std::string& text)
{
    body_ += text;
    return *this;
}

Response& Response::clearBody()
{
    body_.clear();
    return *this;
}

std::size_t Response::bodySize() const
{
    return body_.size();
}

bool Response::hasBody() const
{
    return !body_.empty();
}

Response& Response::setHtml(const std::string& html)
{
    setContentType("text/html; charset=utf-8");
    return setBody(html);
}

Response& Response::setText(const std::string& text)
{
    setContentType("text/plain; charset=utf-8");
    return setBody(text);
}

Response& Response::setJson(const Json& data)
{
    setContentType("application/json; charset=utf-8");
    return setBody(data.dump());
}

Json Response::json() const
{
    return Json::parse(body_);
}

bool Response::isJson() const
{
    return lowerCopy(contentType()).rfind("application/json", 0) == 0;
}

// ============================================================
//  cookies
// ============================================================

Response& Response::setCookie(const Cookie& cookie)
{
    // RFC 6265 identity = (name, domain, path). Sirf name se match karne par
    // same naam ka doosra cookie (alag Path/Domain) chup-chaap ud jata tha.
    for (auto& c : cookies_) {
        if (c.name() == cookie.name() && c.path() == cookie.path()
            && c.domain() == cookie.domain()) {
            c = cookie;
            return *this;
        }
    }
    cookies_.push_back(cookie);
    return *this;
}

Response& Response::setCookie(const std::string& name, const std::string& value)
{
    return setCookie(Cookie(name, value));
}

Response& Response::removeCookie(const std::string& name)
{
    return removeCookie(name, "/", "");
}

Response& Response::removeCookie(const std::string& name, const std::string& path,
                                 const std::string& domain)
{
    Cookie c = Cookie::expired(name);
    c.setPath(path);
    if (!domain.empty()) c.setDomain(domain);
    return setCookie(c);
}

bool Response::hasCookie(const std::string& name) const
{
    for (const auto& c : cookies_) {
        if (c.name() == name) return true;
    }
    return false;
}

bool Response::hasCookie(const std::string& name, const std::string& path,
                         const std::string& domain) const
{
    for (const auto& c : cookies_) {
        if (c.name() == name && c.path() == path && c.domain() == domain) return true;
    }
    return false;
}

const std::vector<Cookie>& Response::cookies() const
{
    return cookies_;
}

Response& Response::clearCookies()
{
    cookies_.clear();
    return *this;
}

std::vector<std::string> Response::cookieHeaders() const
{
    std::vector<std::string> out;
    out.reserve(cookies_.size());
    for (const auto& c : cookies_) out.push_back(c.toString());
    return out;
}

// ============================================================
//  serialisation
// ============================================================

std::string Response::toRaw() const
{
    std::string out = statusLine() + "\r\n";
    for (const auto& h : headers_) {
        out += h.first + ": " + h.second + "\r\n";
    }
    for (const auto& c : cookies_) {
        out += "Set-Cookie: " + c.toString() + "\r\n";
    }
    out += "\r\n";
    out += body_;
    return out;
}

std::string Response::toString() const
{
    return toRaw();
}

Response& Response::clear()
{
    *this = Response();
    return *this;
}

bool Response::operator==(const Response& other) const
{
    return status_ == other.status_ && protocol_ == other.protocol_
        && headers_ == other.headers_ && body_ == other.body_ && cookies_ == other.cookies_;
}

bool Response::operator!=(const Response& other) const
{
    return !(*this == other);
}

} // namespace Http
} // namespace nova
