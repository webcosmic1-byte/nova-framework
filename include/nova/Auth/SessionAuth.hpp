#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>

#include <nova/Http/Cookie.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Session.hpp>

namespace nova {

// ============================================================
//  nova::SessionAuth — login / logout / check / user id + "remember me"
//
//  nova::Session (data) aur nova::Cookie (browser) par bana hai.
//
//  Usage:
//      nova::SessionStore store;
//      nova::SessionAuth auth(store);          // session cookie: "session"
//      router.use("auth", auth.requireLogin());
//
//      // login route
//      auth.login(req, res, "user-42");            // session me user_id + Set-Cookie
//      auth.remember(req, res, "user-42", 30);     // 30 din wala remember cookie
//      auth.check(req);                            // true/false
//      auth.userId(req);                           // "user-42"
//      auth.logout(req, res);                      // session + cookies saaf
//
//  Remember cookie ka value "token|expiry" hota hai (expiry = unix seconds).
//  Token server-side store me hai, isliye cookie me user id nahi dikhta.
// ============================================================

class SessionAuth {
public:
    explicit SessionAuth(SessionStore& store, const std::string& cookieName = "session");

    // ---- config ----
    const std::string& cookieName() const;
    SessionAuth& setCookieName(const std::string& name);
    SessionAuth& setRememberCookieName(const std::string& name);   // default "remember_token"
    const std::string& rememberCookieName() const;
    SessionAuth& setRememberDays(int days);                        // default 30
    int rememberDays() const;
    SessionAuth& setSessionKey(const std::string& key);            // default "user_id"
    const std::string& sessionKey() const;
    SessionAuth& setSecure(bool on);
    SessionAuth& setSameSite(SameSite sameSite);
    SessionAuth& setPath(const std::string& path);

    // ---- session lookup ----
    Session* sessionFor(const Http::Request& req);            // cookie -> store
    const Session* sessionFor(const Http::Request& req) const;

    // ---- login / logout ----
    // maujooda session mila to wahi, warna naya; user_id set + Set-Cookie
    Session& login(const Http::Request& req, Http::Response& res, const std::string& userId);
    // session destroy + dono cookies expire
    bool logout(const Http::Request& req, Http::Response& res);

    // ---- check / user ----
    bool check(const Http::Request& req) const;              // session me user_id hai?
    std::string userId(const Http::Request& req) const;      // khaali = guest
    bool guest(const Http::Request& req) const;
    Session& session(Http::Request& req);                    // naya bana ke de deta hai

    // ---- remember me ----
    // token banao + cookie set karo; value = "token|expiry"
    std::string remember(const Http::Request& req, Http::Response& res, const std::string& userId,
                         int days = 0);
    // cookie se user id (expired / unknown -> khaali). Session bhi bana deta hai.
    std::string attemptRemember(const Http::Request& req);
    std::string attemptRemember(const Http::Request& req, Http::Response& res);
    bool forgetRemember(const Http::Request& req, Http::Response& res);
    bool rememberTokenValid(const std::string& token, std::int64_t now = 0) const;
    std::string userIdForToken(const std::string& token, std::int64_t now = 0) const;

    // ---- middleware ----
    // guest -> 401 JSON {"success":false,"message":"Unauthenticated"}
    RouteMiddleware requireLogin(const std::string& message = "Unauthenticated") const;

private:
    struct RememberEntry {
        std::string userId;
        std::int64_t expiresAt = 0;
    };

    // shared state: SessionAuth copyable rahe (middleware lambda ke liye)
    struct RememberState {
        std::mutex mutex;
        std::map<std::string, RememberEntry> entries;
    };

    std::string newToken();
    std::string cookieId(const Http::Request& req) const;
    static std::int64_t nowSeconds();

    SessionStore& store_;
    std::string cookieName_ = "session";
    std::string rememberCookie_ = "remember_token";
    std::string sessionKey_ = "user_id";
    std::string path_ = "/";
    int rememberDays_ = 30;
    bool secure_ = false;
    SameSite sameSite_ = SameSite::Lax;

    std::shared_ptr<RememberState> remember_;
};

} // namespace nova
