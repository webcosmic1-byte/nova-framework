#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>

namespace nova {

// ============================================================
//  nova::ApiKeyAuth — API key middleware (kai keys, configurable header
//  ya query param, constant-time compare, 401 JSON on failure)
//
//  Usage:
//      nova::ApiKeyAuth keys;
//      keys.addKey("sk-live-abc123", "mobile-app")
//          .addKey("sk-live-xyz789", "partner")
//          .setHeader("X-API-Key")          // default
//          .setQueryParam("api_key");       // khaali = query off
//      router.use("api_key", keys.middleware());
//
//      keys.verify("sk-live-abc123");       // true
//      keys.extract(req);                   // header pehle, phir query
// ============================================================

struct ApiKeyEntry {
    std::string name;
    std::string key;
};

class ApiKeyAuth {
public:
    ApiKeyAuth() = default;

    // ---- keys ----
    ApiKeyAuth& addKey(const std::string& key, const std::string& name = "");
    ApiKeyAuth& addKeys(const std::vector<std::string>& keys);
    std::size_t keyCount() const;

    // ---- kahan se padho ----
    ApiKeyAuth& setHeader(const std::string& headerName);        // default X-API-Key
    ApiKeyAuth& setQueryParam(const std::string& paramName);     // default "api_key"
    ApiKeyAuth& allowQuery(bool on);
    const std::string& headerName() const;
    const std::string& queryParamName() const;

    // ---- checking ----
    // dono taraf ki length bhi chhup jati hai (constant time)
    static bool secureEquals(const std::string& a, const std::string& b);
    // koi bhi key match karti hai? (har key ke saath constant-time compare)
    bool verify(const std::string& provided) const;
    // jo key match hui uska naam (khaali = koi nahi)
    std::string matchName(const std::string& provided) const;

    // header pehle, uske baad query param
    std::string extract(const Http::Request& req) const;
    bool authenticate(const Http::Request& req) const;

    // 401 JSON {"success":false,"message":"Unauthorized"}
    RouteMiddleware middleware() const;

private:
    std::vector<ApiKeyEntry> keys_;
    std::string header_ = "X-API-Key";
    std::string queryParam_ = "api_key";
    bool queryEnabled_ = true;
};

} // namespace nova
