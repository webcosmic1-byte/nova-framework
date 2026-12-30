#pragma once

#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>

namespace nova {

// ============================================================
//  nova::Cors — poora CORS config (nova::Api::cors() ka bada bhai)
//
//  Origin matching:
//      "*"              sab allowed
//      "https://a.com"  exact match
//      "*.a.com"        subdomain suffix (https://api.a.com allowed)
//      ".a.com"         suffix (a.com + *.a.com dono)
//
//  Usage:
//      nova::Cors cors;
//      cors.allowOrigin("https://app.example.com")
//          .allowOriginSuffix(".example.com")
//          .allowMethods("GET, POST, PUT, PATCH, DELETE, OPTIONS")
//          .allowHeaders("Content-Type, Authorization, X-CSRF-Token")
//          .exposeHeaders("X-RateLimit-Limit, X-RateLimit-Remaining")
//          .allowCredentials(true)
//          .maxAge(600);
//      router.use("cors", cors.middleware());
//
//  OPTIONS preflight middleware hi handle karta hai (204) — route na ho to bhi.
// ============================================================

class Cors {
public:
    Cors();

    // ---- origins ----
    Cors& allowOrigin(const std::string& origin);              // exact / "*" / "*.x.com" / ".x.com"
    Cors& allowOrigins(const std::vector<std::string>& origins);
    Cors& allowAllOrigins();                                   // "*"
    Cors& allowOriginSuffix(const std::string& suffix);        // ".example.com"
    Cors& clearOrigins();

    // ---- methods / headers ----
    Cors& allowMethods(const std::string& methods);
    Cors& allowHeaders(const std::string& headers);
    Cors& exposeHeaders(const std::string& headers);
    Cors& allowCredentials(bool on = true);
    Cors& maxAge(int seconds);
    Cors& setPreflightStatus(int status);                      // default 204
    Cors& allowLocalhost(bool on = true);                      // http://localhost:<port>

    // ---- checking ----
    bool originAllowed(const std::string& origin) const;
    // response me jo Access-Control-Allow-Origin value jaayegi (khaali = header nahi)
    std::string resolveOrigin(const std::string& origin) const;

    std::string allowMethods() const;
    std::string allowHeaders() const;
    std::string exposeHeaders() const;
    bool credentials() const;
    int maxAgeSeconds() const;

    // headers set karo (preflight ke liye bhi yahi)
    void applyHeaders(const Http::Request& req, Http::Response& res) const;

    RouteMiddleware middleware() const;

private:
    std::vector<std::string> origins_;
    std::string methods_;
    std::string headers_;
    std::string expose_;
    bool credentials_ = false;
    bool allowAll_ = false;
    bool localhost_ = false;
    int maxAge_ = 0;
    int preflightStatus_ = 204;
};

} // namespace nova
