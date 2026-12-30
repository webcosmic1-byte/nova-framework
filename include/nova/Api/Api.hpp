#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Json/Json.hpp>
#include <nova/RateLimiter.hpp>

namespace nova {
namespace Api {

// ============================================================
//  nova::Api — Laravel-jaisa API layer (JSON responses, validation,
//  resource routes, middleware)
//
//  Usage:
//      router.get("/api/users/{id}", [](const Http::Request& req, Http::Response& res) {
//          res = nova::Api::ok({{"id", req.param("id")}});     // 200 {"success":true,"data":...}
//      });
//
//      // validation
//      nova::Api::Validator v = nova::Api::Validator::make(
//              req.json(), {{"name", "required|string|min:3|max:50"}, {"email", "required|email"}});
//      if (v.fails()) { res = nova::Api::validationError(v.errors()); return; }
//
//      // RESTful resource routes (index/store/show/update/destroy)
//      nova::Api::resource(router, "/api/users", {indexFn, showFn, storeFn, updateFn, destroyFn});
//
//      // middleware
//      router.use("cors", nova::Api::cors());          // Access-Control-Allow-*
//      router.use("json", nova::Api::requireJson());   // POST/PUT/PATCH JSON hi
// ============================================================

// ---- JSON response helpers (Laravel jaisa envelope) ----
Http::Response ok(const Json& data = Json::object(), const std::string& message = "OK");
Http::Response created(const Json& data = Json::object(), const std::string& message = "Created");
Http::Response accepted(const Json& data = Json::object(), const std::string& message = "Accepted");
Http::Response noContent();

// message = body text (2xx). error = { "success": false, "message": ..., "errors": {...} }
Http::Response message(const std::string& text, int status = 200);
Http::Response error(const std::string& text, int status = 400);
Http::Response error(const std::string& text, int status, const Json& errors);
Http::Response notFound(const std::string& text = "Not Found");
Http::Response unauthorized(const std::string& text = "Unauthorized");
Http::Response forbidden(const std::string& text = "Forbidden");
Http::Response validationError(const std::map<std::string, std::vector<std::string>>& errors);

// { "success": true, "data": [...], "meta": { total, page, perPage, lastPage } }
Http::Response paginated(const std::vector<Json>& items, std::size_t total,
                         std::size_t page, std::size_t perPage);

// ---- Validator (Laravel-jaisa rules) ----
// Rules (string, '|' se juda):
//   required | nullable | string | integer | numeric | boolean | array
//   min:N | max:N | size:N | between:A,B | in:a,b,c | email | regex:<pattern>
//   file | image | mimes:jpg,png | unique | exists
//
// Nested fields: "user.email" (dot notation).
// Wildcards:     "items.*.name" (array/object ke har item par rule).
// Custom messages: messages({{"email.required", "Email chahiye"}}).
// unique/exists DB-backed nahi hai — callback do: v.unique("email", [&](const Json& v){ ... });
class Validator {
public:
    // true = value available (unique) / mil gaya (exists)
    using Check = std::function<bool(const Json&)>;

    explicit Validator(const Json& data = Json::object());

    // data ke saath rules bana do: Validator::make(req.json(), {{"name", "required|string"}})
    static Validator make(const Json& data, const std::map<std::string, std::string>& rules);

    Validator& rule(const std::string& field, const std::string& ruleText);
    Validator& rules(const std::map<std::string, std::string>& rules);

    // ---- custom error messages ----
    // key: "field.rule" ("email.required") ya sirf "rule" ("required")
    // text me :attribute aur :value daal sakte ho
    Validator& messages(const std::map<std::string, std::string>& messages);
    Validator& message(const std::string& key, const std::string& text);

    // ---- callback wale rules ----
    // "unique" rule: callback true -> value unique hai (pass), false -> fail
    Validator& unique(const std::string& field, Check isAvailable);
    // "exists" rule: callback true -> value mil gaya (pass), false -> fail
    Validator& exists(const std::string& field, Check found);

    bool passes() const;
    bool fails() const;

    // field -> list of error messages (nested/wildcard ke liye "items.0.name")
    const std::map<std::string, std::vector<std::string>>& errors() const;
    std::string firstError() const;

    // sirf wo fields jinke liye rule lagaya tha (aur wo present hain)
    Json validated() const;

private:
    void check() const;
    void validateField(const std::string& ruleField, const std::string& path,
                       const std::vector<std::string>& parts, bool present,
                       const Json& value) const;

    Json data_;
    std::map<std::string, std::string> rules_;
    std::map<std::string, std::string> messages_;
    std::map<std::string, Check> uniqueChecks_;
    std::map<std::string, Check> existsChecks_;
    mutable bool checked_ = false;
    mutable std::map<std::string, std::vector<std::string>> errors_;
};

// ---- RESTful resource routes ----
struct ResourceHandlers {
    RouteHandler index;      // GET    base
    RouteHandler show;       // GET    base/{id}
    RouteHandler store;      // POST   base
    RouteHandler update;     // PUT/PATCH base/{id}
    RouteHandler destroy;    // DELETE base/{id}
};

// Routes register karta hai (name diya to route names base.index etc banti hain)
Router& resource(Router& router, const std::string& base, const ResourceHandlers& handlers,
                 const std::string& name = "");

// ---- Middleware ----
// CORS headers set karta hai; OPTIONS preflight ko 204 se khud handle karta hai
RouteMiddleware cors(const std::string& allowOrigin = "*",
                     const std::string& allowMethods = "GET, POST, PUT, PATCH, DELETE, OPTIONS",
                     const std::string& allowHeaders = "Content-Type, Authorization, Accept");

// POST/PUT/PATCH ke liye Content-Type application/json zaroori (nahi to 415)
RouteMiddleware requireJson();

// Authorization: Bearer <token> match hona chahiye (nahi to 401 JSON)
RouteMiddleware bearerAuth(const std::string& token);

// Ek custom header me API key (nahi to 401 JSON)
RouteMiddleware apiKey(const std::string& headerName, const std::string& key);

// Rate limit per client IP: maxAttempts per decaySeconds (nahi to 429 JSON + Retry-After).
// X-RateLimit-Limit / X-RateLimit-Remaining headers har response par lagte hain.
// limiter nullptr -> ek shared internal limiter (memory cache); apna cache dena ho to
// std::make_shared<nova::RateLimiter>(nova::Cache::file("cache")) pass karo.
RouteMiddleware rateLimit(int maxAttempts, int decaySeconds = 60,
                          std::shared_ptr<RateLimiter> limiter = nullptr);

} // namespace Api
} // namespace nova
