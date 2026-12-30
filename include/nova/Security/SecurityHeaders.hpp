#pragma once

#include <string>
#include <utility>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>

namespace nova {

// ============================================================
//  nova::SecurityHeaders — browser security headers middleware
//
//  Defaults (sab configurable, kisi ko off bhi kar sakte ho):
//      Content-Security-Policy     default-src 'self'
//      Strict-Transport-Security   max-age=31536000; includeSubDomains   (sirf HTTPS par)
//      X-Frame-Options             DENY
//      X-Content-Type-Options      nosniff
//      Referrer-Policy             strict-origin-when-cross-origin
//      Permissions-Policy          geolocation=(), microphone=(), camera=()
//
//  Usage:
//      nova::SecurityHeaders headers;
//      headers.setCsp("default-src 'self'; img-src 'self' data:")
//          .setHsts(63072000, true, true)
//          .setXFrameOptions("SAMEORIGIN")
//          .setReferrerPolicy("no-referrer")
//          .setPermissionsPolicy("geolocation=(), camera=()");
//      router.use("security", headers.middleware());
//
//      headers.apply(res);            // seedha response par bhi laga sakte ho
// ============================================================

class SecurityHeaders {
public:
    SecurityHeaders();

    // ---- CSP ----
    SecurityHeaders& setCsp(const std::string& policy);
    SecurityHeaders& disableCsp();
    std::string csp() const;

    // ---- HSTS ----
    SecurityHeaders& setHsts(int maxAgeSeconds = 31536000, bool includeSubDomains = true,
                             bool preload = false);
    SecurityHeaders& disableHsts();
    std::string hsts() const;
    bool hstsEnabled() const;

    // ---- baaki headers ----
    SecurityHeaders& setXFrameOptions(const std::string& value);        // DENY / SAMEORIGIN
    SecurityHeaders& disableXFrameOptions();
    SecurityHeaders& setXContentTypeOptions(const std::string& value = "nosniff");
    SecurityHeaders& disableXContentTypeOptions();
    SecurityHeaders& setReferrerPolicy(const std::string& value);
    SecurityHeaders& disableReferrerPolicy();
    SecurityHeaders& setPermissionsPolicy(const std::string& value);
    SecurityHeaders& disablePermissionsPolicy();
    SecurityHeaders& setHeader(const std::string& name, const std::string& value);   // extra header
    SecurityHeaders& removeHeader(const std::string& name);

    // HSTS sirf HTTPS par bhejo (default true)
    SecurityHeaders& hstsOnlyOnHttps(bool on);
    // middleware me: request se https pata karo (X-Forwarded-Proto bhi dekhta hai)
    bool isHttpsRequest(const Http::Request& req) const;

    void apply(Http::Response& res) const;
    RouteMiddleware middleware() const;

private:
    std::string csp_;
    bool cspEnabled_ = true;
    std::string hsts_;
    bool hstsEnabled_ = true;
    std::string xFrame_ = "DENY";
    bool xFrameEnabled_ = true;
    std::string xContentType_ = "nosniff";
    bool xContentTypeEnabled_ = true;
    std::string referrer_ = "strict-origin-when-cross-origin";
    bool referrerEnabled_ = true;
    std::string permissions_ = "geolocation=(), microphone=(), camera=()";
    bool permissionsEnabled_ = true;
    bool hstsHttpsOnly_ = true;
    std::vector<std::pair<std::string, std::string>> extra_;
};

} // namespace nova
