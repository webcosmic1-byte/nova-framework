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

bool isLocalhostOrigin(const std::string& origin)
{
    const std::string low = lowerText(origin);
    return low.rfind("http://localhost", 0) == 0 || low.rfind("http://127.0.0.1", 0) == 0
            || low.rfind("https://localhost", 0) == 0;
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
    for (const std::string& pattern : origins_) {
        const std::string p = lowerText(pattern);
        if (p == low) {
            return true;
        }
        if (p.rfind("*.", 0) == 0) {
            // "*.example.com" -> "https://api.example.com"
            const std::string suffix = p.substr(1);            // ".example.com"
            const std::size_t schemeEnd = low.find("://");
            if (schemeEnd != std::string::npos) {
                const std::string host = low.substr(schemeEnd + 3);
                if (endsWith(host, suffix) && host.size() > suffix.size()) {
                    return true;
                }
            }
            continue;
        }
        if (p.rfind(".", 0) == 0) {
            // ".example.com" -> example.com aur *.example.com dono
            const std::size_t schemeEnd = low.find("://");
            if (schemeEnd != std::string::npos) {
                const std::string host = low.substr(schemeEnd + 3);
                const std::string bare = p.substr(1);
                if (host == bare || (endsWith(host, p) && host.size() > p.size())) {
                    return true;
                }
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
