#include <nova/Security/SecurityHeaders.hpp>

namespace nova {

SecurityHeaders::SecurityHeaders()
    : csp_("default-src 'self'"), hsts_("max-age=31536000; includeSubDomains")
{
}

SecurityHeaders& SecurityHeaders::setCsp(const std::string& policy)
{
    csp_ = policy;
    cspEnabled_ = !policy.empty();
    return *this;
}

SecurityHeaders& SecurityHeaders::disableCsp()
{
    cspEnabled_ = false;
    return *this;
}

std::string SecurityHeaders::csp() const { return csp_; }

SecurityHeaders& SecurityHeaders::setHsts(int maxAgeSeconds, bool includeSubDomains, bool preload)
{
    std::string value = "max-age=" + std::to_string(maxAgeSeconds > 0 ? maxAgeSeconds : 0);
    if (includeSubDomains) {
        value += "; includeSubDomains";
    }
    if (preload) {
        value += "; preload";
    }
    hsts_ = value;
    hstsEnabled_ = true;
    return *this;
}

SecurityHeaders& SecurityHeaders::disableHsts()
{
    hstsEnabled_ = false;
    return *this;
}

std::string SecurityHeaders::hsts() const { return hsts_; }
bool SecurityHeaders::hstsEnabled() const { return hstsEnabled_; }

SecurityHeaders& SecurityHeaders::setXFrameOptions(const std::string& value)
{
    xFrame_ = value;
    xFrameEnabled_ = !value.empty();
    return *this;
}

SecurityHeaders& SecurityHeaders::disableXFrameOptions()
{
    xFrameEnabled_ = false;
    return *this;
}

SecurityHeaders& SecurityHeaders::setXContentTypeOptions(const std::string& value)
{
    xContentType_ = value;
    xContentTypeEnabled_ = !value.empty();
    return *this;
}

SecurityHeaders& SecurityHeaders::disableXContentTypeOptions()
{
    xContentTypeEnabled_ = false;
    return *this;
}

SecurityHeaders& SecurityHeaders::setReferrerPolicy(const std::string& value)
{
    referrer_ = value;
    referrerEnabled_ = !value.empty();
    return *this;
}

SecurityHeaders& SecurityHeaders::disableReferrerPolicy()
{
    referrerEnabled_ = false;
    return *this;
}

SecurityHeaders& SecurityHeaders::setPermissionsPolicy(const std::string& value)
{
    permissions_ = value;
    permissionsEnabled_ = !value.empty();
    return *this;
}

SecurityHeaders& SecurityHeaders::disablePermissionsPolicy()
{
    permissionsEnabled_ = false;
    return *this;
}

SecurityHeaders& SecurityHeaders::setHeader(const std::string& name, const std::string& value)
{
    if (!name.empty()) {
        extra_.emplace_back(name, value);
    }
    return *this;
}

SecurityHeaders& SecurityHeaders::removeHeader(const std::string& name)
{
    std::vector<std::pair<std::string, std::string>> kept;
    for (const auto& item : extra_) {
        if (item.first != name) {
            kept.push_back(item);
        }
    }
    extra_.swap(kept);
    return *this;
}

SecurityHeaders& SecurityHeaders::hstsOnlyOnHttps(bool on)
{
    hstsHttpsOnly_ = on;
    return *this;
}

bool SecurityHeaders::isHttpsRequest(const Http::Request& req) const
{
    if (req.isSecure()) {
        return true;
    }
    const std::string proto = req.header("X-Forwarded-Proto");
    return proto == "https" || proto == "HTTPS";
}

void SecurityHeaders::apply(Http::Response& res) const
{
    if (cspEnabled_ && !csp_.empty()) {
        res.setHeader("Content-Security-Policy", csp_);
    }
    if (xFrameEnabled_ && !xFrame_.empty()) {
        res.setHeader("X-Frame-Options", xFrame_);
    }
    if (xContentTypeEnabled_ && !xContentType_.empty()) {
        res.setHeader("X-Content-Type-Options", xContentType_);
    }
    if (referrerEnabled_ && !referrer_.empty()) {
        res.setHeader("Referrer-Policy", referrer_);
    }
    if (permissionsEnabled_ && !permissions_.empty()) {
        res.setHeader("Permissions-Policy", permissions_);
    }
    for (const auto& item : extra_) {
        res.setHeader(item.first, item.second);
    }
}

RouteMiddleware SecurityHeaders::middleware() const
{
    SecurityHeaders self = *this;
    return [self](const Http::Request& req, Http::Response& res) {
        self.apply(res);
        if (self.hstsEnabled_ && !self.hsts_.empty()) {
            if (!self.hstsHttpsOnly_ || self.isHttpsRequest(req)) {
                res.setHeader("Strict-Transport-Security", self.hsts_);
            }
        }
        return true;
    };
}

} // namespace nova
