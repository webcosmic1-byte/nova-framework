#include <nova/Security/Cors.hpp>

#include <nova/Json/Json.hpp>

namespace nova {

namespace {

std::string lowerText(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c));
    }
    return out;
}

bool endsWith(const std::string& text, const std::string& suffix)
{
    return text.size() >= suffix.size()
            && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool allDigits(const std::string& text)
{
    if (text.empty()) return false;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

// Origin ko theek se todo: sirf "scheme://host[:port]" valid hai.
// Path / query / fragment / userinfo wala kuch bhi origin nahi hota (browser aisa
// bhejta hi nahi) — aise string par host match karna bypass ban jata tha:
// "https://evil.com/x.example.com" me host "evil.com" hai, par suffix match ho jata tha.
bool hostFromOrigin(const std::string& origin, std::string& host)
{
    host.clear();
    const std::string low = lowerText(origin);
    const std::size_t schemeEnd = low.find("://");
    if (schemeEnd == std::string::npos || schemeEnd == 0) return false;
    for (std::size_t i = 0; i < schemeEnd; ++i) {
        const char c = low[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '-'
                     || c == '.';
        if (!ok) return false;
    }
    const std::string rest = low.substr(schemeEnd + 3);
    if (rest.empty()) return false;
    if (rest.find_first_of("/?#@") != std::string::npos) return false;   // origin me path nahi hota
    std::string h = rest;
    if (h[0] == '[') {                       // IPv6 literal: [::1]:8443
        const std::size_t close = h.find(']');
        if (close == std::string::npos) return false;
        const std::string after = h.substr(close + 1);
        if (!after.empty()) {
            if (after[0] != ':' || !allDigits(after.substr(1))) return false;
        }
        h = h.substr(0, close + 1);
    } else {
        const std::size_t colon = h.find(':');
        if (colon != std::string::npos) {
            if (!allDigits(h.substr(colon + 1))) return false;
            h = h.substr(0, colon);          // port hatao — match sirf host par
        }
    }
    if (h.empty()) return false;
    host = h;
    return true;
}

// allowLocalhost: host ko poora-poora match karo, prefix nahi.
// Pehle "http://localhost" par prefix match hota tha -> "http://localhost.evil.com"
// bhi pass ho jata tha aur credentials ke saath echo ho jata tha.
bool isLocalhostOrigin(const std::string& origin)
{
    std::string host;
    if (!hostFromOrigin(origin, host)) return false;
    const std::string low = lowerText(origin);
    const std::size_t schemeEnd = low.find("://");
    if (schemeEnd == std::string::npos) return false;
    const std::string scheme = low.substr(0, schemeEnd);
    if (scheme != "http" && scheme != "https") return false;   // sirf http/https localhost
    return host == "localhost" || host == "127.0.0.1";
}

} // namespace

Cors::Cors()
    : methods_("GET, POST, PUT, PATCH, DELETE, OPTIONS"),
      headers_("Content-Type, Authorization, Accept, X-CSRF-Token, X-API-Key")
{
}

Cors& Cors::allowOrigin(const std::string& origin)
{
    if (origin.empty()) {
        return *this;
    }
    if (origin == "*") {
        allowAll_ = true;
        return *this;
    }
    for (const std::string& existing : origins_) {
        if (existing == origin) {
            return *this;
        }
    }
    origins_.push_back(origin);
    return *this;
}

Cors& Cors::allowOrigins(const std::vector<std::string>& origins)
{
    for (const std::string& origin : origins) {
        allowOrigin(origin);
    }
    return *this;
}

Cors& Cors::allowAllOrigins()
{
    allowAll_ = true;
    return *this;
}

Cors& Cors::allowOriginSuffix(const std::string& suffix)
{
    if (!suffix.empty()) {
        allowOrigin(suffix);
    }
    return *this;
}

Cors& Cors::clearOrigins()
{
    origins_.clear();
    allowAll_ = false;
    return *this;
}

Cors& Cors::allowMethods(const std::string& methods)
{
    if (!methods.empty()) {
        methods_ = methods;
    }
    return *this;
}

Cors& Cors::allowHeaders(const std::string& headers)
{
    headers_ = headers;
    return *this;
}

Cors& Cors::exposeHeaders(const std::string& headers)
{
    expose_ = headers;
    return *this;
}

Cors& Cors::allowCredentials(bool on)
{
    credentials_ = on;
    return *this;
}

Cors& Cors::maxAge(int seconds)
{
    maxAge_ = seconds > 0 ? seconds : 0;
    return *this;
}

Cors& Cors::setPreflightStatus(int status)
{
    preflightStatus_ = status;
    return *this;
}

Cors& Cors::allowLocalhost(bool on)
{
    localhost_ = on;
    return *this;
}

bool Cors::originAllowed(const std::string& origin) const
{
    if (origin.empty()) {
        return false;
    }
    if (allowAll_) {
        return true;
    }
    const std::string low = lowerText(origin);
    std::string host;
    const bool hostOk = hostFromOrigin(origin, host);   // scheme://host[:port] parse
    for (const std::string& pattern : origins_) {
        const std::string p = lowerText(pattern);
        if (p == low) {
            return true;
        }
        if (p.rfind("*.", 0) == 0) {
            // "*.example.com" -> sirf host par match (path/port ignore), ek label se aage
            const std::string suffix = p.substr(1);            // ".example.com"
            if (hostOk && endsWith(host, suffix) && host.size() > suffix.size()) {
                return true;
            }
            continue;
        }
        if (p.rfind(".", 0) == 0) {
            // ".example.com" -> example.com aur *.example.com dono
            const std::string bare = p.substr(1);
            if (hostOk && (host == bare || (endsWith(host, p) && host.size() > p.size()))) {
                return true;
            }
        }
    }
    if (localhost_ && isLocalhostOrigin(origin)) {
        return true;
    }
    return false;
}

std::string Cors::resolveOrigin(const std::string& origin) const
{
    if (origin.empty() || !originAllowed(origin)) {
        return std::string();
    }
    if (allowAll_ && !credentials_) {
        return "*";
    }
    // credentials ke saath "*" allowed nahi (browser reject karta hai)
    return origin;
}

std::string Cors::allowMethods() const { return methods_; }
std::string Cors::allowHeaders() const { return headers_; }
std::string Cors::exposeHeaders() const { return expose_; }
bool Cors::credentials() const { return credentials_; }
int Cors::maxAgeSeconds() const { return maxAge_; }

void Cors::applyHeaders(const Http::Request& req, Http::Response& res) const
{
    const std::string origin = req.header("Origin");
    const std::string allow = resolveOrigin(origin);
    if (allow.empty()) {
        return;
    }
    res.setHeader("Access-Control-Allow-Origin", allow);
    if (allow != "*") {
        res.setHeader("Vary", "Origin");
    }
    if (credentials_) {
        res.setHeader("Access-Control-Allow-Credentials", "true");
    }
    if (!expose_.empty()) {
        res.setHeader("Access-Control-Expose-Headers", expose_);
    }
}

RouteMiddleware Cors::middleware() const
{
    Cors self = *this;
    return [self](const Http::Request& req, Http::Response& res) {
        const bool preflight = req.isMethod("OPTIONS")
                && req.hasHeader("Access-Control-Request-Method");
        const std::string origin = req.header("Origin");

        if (preflight) {
            if (!origin.empty() && self.originAllowed(origin)) {
                self.applyHeaders(req, res);
                res.setHeader("Access-Control-Allow-Methods", self.methods_);
                res.setHeader("Access-Control-Allow-Headers", self.headers_);
                if (self.maxAge_ > 0) {
                    res.setHeader("Access-Control-Max-Age", std::to_string(self.maxAge_));
                }
                res.setStatus(self.preflightStatus_);
                res.setBody("");
                res.setHeader("Content-Length", "0");
                return false;
            }
            res.setStatus(403);
            Json body = Json::object();
            body["success"] = false;
            body["message"] = "CORS origin not allowed";
            res.setJson(body);
            return false;
        }

        self.applyHeaders(req, res);
        return true;
    };
}

} // namespace nova
