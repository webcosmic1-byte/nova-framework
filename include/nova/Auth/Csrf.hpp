#pragma once

#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Session.hpp>

namespace nova {

// ============================================================
//  nova::Csrf — per-session CSRF token + middleware
//
//  Usage:
//      nova::SessionStore store;
//      nova::Csrf csrf(store);
//      router.use("csrf", csrf.middleware());
//
//      // template me (form ke andar)
//      res.setBody("<form method='post'>" + csrf.csrfField(session) + "...</form>");
//      // -> <input type="hidden" name="_token" value="....">
//
//      // AJAX ke liye header bhi chalta hai: X-CSRF-Token
//
//  GET/HEAD/OPTIONS safe hain (check nahi hota). POST/PUT/PATCH/DELETE par
//  `_token` form field ya `X-CSRF-Token` header chahiye, warna 419 JSON.
// ============================================================

class Csrf {
public:
    explicit Csrf(SessionStore& store, const std::string& fieldName = "_token",
                  const std::string& headerName = "X-CSRF-Token");

    // ---- config ----
    Csrf& setFieldName(const std::string& name);
    Csrf& setHeaderName(const std::string& name);
    Csrf& setSessionKey(const std::string& key);      // default "_csrf_token"
    Csrf& setCookieName(const std::string& name);     // default store ka cookie
    Csrf& setStatus(int status);                      // default 419
    Csrf& setExceptPaths(const std::vector<std::string>& paths);   // "/api/webhook"
    const std::string& fieldName() const;
    const std::string& headerName() const;

    // ---- token ----
    static std::string generateToken();                        // 64 hex chars
    std::string token(Session& session);                       // banao ya lo (memo)
    std::string peek(const Session& session) const;            // sirf padho (khaali ho sakta)
    std::string tokenFor(const Http::Request& req);            // cookie -> session -> token
    std::string tokenFor(Http::Request& req, Http::Response& res);   // naya session bhi

    bool verify(Session& session, const std::string& provided) const;
    bool verifyRequest(const Http::Request& req) const;

    // ---- template helper ----
    std::string csrfField(Session& session);                   // <input type="hidden" ...>
    std::string csrfFieldFor(const Http::Request& req);

    // ---- middleware ----
    RouteMiddleware middleware() const;

    static bool isSafeMethod(const std::string& method);

private:
    Session* sessionFromRequest(const Http::Request& req) const;

    SessionStore& store_;
    std::string field_ = "_token";
    std::string header_ = "X-CSRF-Token";
    std::string sessionKey_ = "_csrf_token";
    std::string cookieName_;
    std::vector<std::string> except_;
    int status_ = 419;
};

} // namespace nova
