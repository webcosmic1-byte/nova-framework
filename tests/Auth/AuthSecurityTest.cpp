// ============================================================
//  nova::Auth / nova::Security self-check
//  API key, session auth + remember me, RBAC, CSRF, CORS,
//  security headers, HTML sanitizer.
// ============================================================

#include <nova/Auth.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

using nova::ApiKeyAuth;
using nova::Cors;
using nova::Csrf;
using nova::HtmlSanitizer;
using nova::Http::Request;
using nova::Http::Response;
using nova::Rbac;
using nova::RbacUser;
using nova::Router;
using nova::RouteMiddleware;
using nova::SecurityHeaders;
using nova::Session;
using nova::SessionAuth;
using nova::SessionStore;

namespace {

// response ki cookie ka value (naam se), khaali = nahi mili
std::string cookieValue(const Response& res, const std::string& name)
{
    for (const nova::Cookie& cookie : res.cookies()) {
        if (cookie.name() == name) {
            return cookie.value();
        }
    }
    return std::string();
}

Request withSession(const std::string& method, const std::string& path, const std::string& sessionId)
{
    Request req = Request::create(method, path);
    req.setCookie("session", sessionId);
    return req;
}

} // namespace

NOVA_TEST_MAIN("nova::Auth + nova::Security")
{
    // ------------------------------------------------------------
    //  1. API key middleware
    // ------------------------------------------------------------
    ApiKeyAuth keys;
    keys.addKey("sk-live-abc123", "mobile").addKey("sk-live-xyz789", "partner");
    NOVA_CHECK_EQ(keys.keyCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(keys.headerName(), "X-API-Key");
    NOVA_CHECK_STR_EQ(keys.queryParamName(), "api_key");

    NOVA_CHECK_TRUE(keys.verify("sk-live-abc123"));
    NOVA_CHECK_TRUE(keys.verify("sk-live-xyz789"));
    NOVA_CHECK_FALSE(keys.verify("sk-live-nope"));
    NOVA_CHECK_FALSE(keys.verify(""));
    NOVA_CHECK_STR_EQ(keys.matchName("sk-live-xyz789"), "partner");
    NOVA_CHECK_STR_EQ(keys.matchName("nope"), "");
    NOVA_CHECK_TRUE(ApiKeyAuth::secureEquals("abc", "abc"));
    NOVA_CHECK_FALSE(ApiKeyAuth::secureEquals("abc", "abd"));
    NOVA_CHECK_FALSE(ApiKeyAuth::secureEquals("abc", "abcd"));

    {
        Request req = Request::create("GET", "/api/x");
        req.setHeader("X-API-Key", "sk-live-abc123");
        NOVA_CHECK_STR_EQ(keys.extract(req), "sk-live-abc123");
        NOVA_CHECK_TRUE(keys.authenticate(req));

        Request bad = Request::create("GET", "/api/x");
        bad.setHeader("X-API-Key", "wrong");
        NOVA_CHECK_FALSE(keys.authenticate(bad));

        Request viaQuery = Request::create("GET", "/api/x?api_key=sk-live-xyz789");
        NOVA_CHECK_STR_EQ(keys.extract(viaQuery), "sk-live-xyz789");
        NOVA_CHECK_TRUE(keys.authenticate(viaQuery));

        // header pehle, query baad me
        Request both = Request::create("GET", "/api/x?api_key=sk-live-xyz789");
        both.setHeader("X-API-Key", "sk-live-abc123");
        NOVA_CHECK_STR_EQ(keys.extract(both), "sk-live-abc123");
    }

    {
        // custom header + query off
        ApiKeyAuth custom;
        custom.addKey("k1").setHeader("X-Partner-Key").allowQuery(false);
        Request req = Request::create("GET", "/x?api_key=k1");
        NOVA_CHECK_FALSE(custom.authenticate(req));
        req.setHeader("X-Partner-Key", "k1");
        NOVA_CHECK_TRUE(custom.authenticate(req));
        NOVA_CHECK_STR_EQ(custom.matchName("k1"), "key");
    }

    {
        Router router;
        router.use("api_key", keys.middleware());
        router.get("/secure", [](const Request&, Response& res) { res.setBody("ok"); })
                .middleware("api_key");

        Request req = Request::create("GET", "/secure");
        Response res;
        router.handle(req, res);
        NOVA_CHECK_EQ(res.status(), 401);
        NOVA_CHECK_TRUE(res.body().find("Unauthorized") != std::string::npos);
        NOVA_CHECK_TRUE(res.header("Content-Type").find("application/json") != std::string::npos);

        Request ok = Request::create("GET", "/secure");
        ok.setHeader("X-API-Key", "sk-live-abc123");
        Response res2;
        router.handle(ok, res2);
        NOVA_CHECK_EQ(res2.status(), 200);
        NOVA_CHECK_STR_EQ(res2.body(), "ok");
    }

    // ------------------------------------------------------------
    //  2. Session auth (login / logout / check / user id)
    // ------------------------------------------------------------
    SessionStore store;
    SessionAuth auth(store);
    NOVA_CHECK_STR_EQ(auth.cookieName(), "session");
    NOVA_CHECK_EQ(auth.rememberDays(), 30);

    {
        Request req = Request::create("POST", "/login");
        Response res;
        NOVA_CHECK_TRUE(auth.guest(req));
        NOVA_CHECK_FALSE(auth.check(req));

        Session& session = auth.login(req, res, "user-42");
        const std::string sid = cookieValue(res, "session");
        NOVA_CHECK_FALSE(sid.empty());
        NOVA_CHECK_STR_EQ(sid, session.id());
        NOVA_CHECK_STR_EQ(session.get("user_id"), "user-42");

        Request next = withSession("GET", "/dashboard", sid);
        NOVA_CHECK_TRUE(auth.check(next));
        NOVA_CHECK_FALSE(auth.guest(next));
        NOVA_CHECK_STR_EQ(auth.userId(next), "user-42");
        NOVA_CHECK_TRUE(auth.sessionFor(next) != nullptr);

        // logout -> session gaya, cookie expire
        Response out;
        Request outReq = withSession("POST", "/logout", sid);
        NOVA_CHECK_TRUE(auth.logout(outReq, out));
        NOVA_CHECK_FALSE(auth.check(next));
        NOVA_CHECK_TRUE(cookieValue(out, "session").empty());
        NOVA_CHECK_TRUE(out.hasCookie("session"));
    }

    {
        // login dobara session id badal deta hai (session fixation)
        Request req = Request::create("POST", "/login");
        Response res;
        Session& first = auth.login(req, res, "u1");
        const std::string firstId = first.id();
        Response res2;
        Request again = withSession("POST", "/login", firstId);
        Session& second = auth.login(again, res2, "u2");
        NOVA_CHECK_TRUE(second.id() != firstId);
        NOVA_CHECK_STR_EQ(auth.userId(withSession("GET", "/", second.id())), "u2");
    }

    {
        // requireLogin middleware
        Router router;
        router.use("auth", auth.requireLogin());
        router.get("/me", [](const Request& req, Response& res) {
            res.setBody(req.attribute("user"));
        }).middleware("auth");

        Request guestReq = Request::create("GET", "/me");
        Response guestRes;
        router.handle(guestReq, guestRes);
        NOVA_CHECK_EQ(guestRes.status(), 401);
        NOVA_CHECK_TRUE(guestRes.body().find("Unauthenticated") != std::string::npos);

        Response res;
        Request login = Request::create("POST", "/login");
        Session& s = auth.login(login, res, "user-7");
        Request okReq = withSession("GET", "/me", s.id());
        Response okRes;
        router.handle(okReq, okRes);
        NOVA_CHECK_EQ(okRes.status(), 200);
    }

    // ------------------------------------------------------------
    //  3. Remember me cookie (token + expiry)
    // ------------------------------------------------------------
    {
        Request req = Request::create("POST", "/login");
        Response res;
        const std::string token = auth.remember(req, res, "user-99", 7);
        NOVA_CHECK_EQ(token.size(), static_cast<std::size_t>(64));

        const std::string cookieText = cookieValue(res, "remember_token");
        NOVA_CHECK_TRUE(cookieText.find('|') != std::string::npos);
        NOVA_CHECK_TRUE(cookieText.rfind(token + "|", 0) == 0);
        NOVA_CHECK_TRUE(res.hasCookie("remember_token"));
        NOVA_CHECK_TRUE(auth.rememberTokenValid(token));
        NOVA_CHECK_STR_EQ(auth.userIdForToken(token), "user-99");
        NOVA_CHECK_FALSE(auth.rememberTokenValid("bogus"));

        Request withRemember = Request::create("GET", "/dashboard");
        withRemember.setCookie("remember_token", cookieText);
        NOVA_CHECK_STR_EQ(auth.attemptRemember(withRemember), "user-99");
        NOVA_CHECK_FALSE(auth.check(withRemember));        // session abhi nahi bani

        // attemptRemember + response -> naya session bhi milta hai
        Response restored;
        Request withRemember2 = Request::create("GET", "/dashboard");
        withRemember2.setCookie("remember_token", cookieText);
        NOVA_CHECK_STR_EQ(auth.attemptRemember(withRemember2, restored), "user-99");
        const std::string newSid = cookieValue(restored, "session");
        NOVA_CHECK_FALSE(newSid.empty());
        NOVA_CHECK_STR_EQ(auth.userId(withSession("GET", "/", newSid)), "user-99");

        // expire ho chuka cookie
        Request expired = Request::create("GET", "/dashboard");
        expired.setCookie("remember_token", token + "|1");
        NOVA_CHECK_STR_EQ(auth.attemptRemember(expired), "");

        // forget
        Response forgotten;
        Request forgetReq = Request::create("POST", "/logout");
        forgetReq.setCookie("remember_token", cookieText);
        NOVA_CHECK_TRUE(auth.forgetRemember(forgetReq, forgotten));
        NOVA_CHECK_STR_EQ(auth.attemptRemember(withRemember), "");
    }

    // ------------------------------------------------------------
    //  4. RBAC — roles, permissions, inheritance, gates, deny by default
    // ------------------------------------------------------------
    {
        Rbac rbac;
        rbac.addRole("admin").addRole("editor").addRole("user").addRole("guest")
                .addPermission("post.view").addPermission("post.edit").addPermission("post.delete")
                .grant("user", "post.view")
                .grant("editor", "post.edit")
                .grant("admin", "post.delete")
                .inherit("editor", "user")            // editor -> user
                .inherit("admin", "editor")           // admin -> editor -> user
                .assignRole("u-1", "editor");

        NOVA_CHECK_TRUE(rbac.hasRole("admin"));
        NOVA_CHECK_FALSE(rbac.hasRole("nobody"));
        NOVA_CHECK_TRUE(rbac.hasPermission("post.edit"));
        NOVA_CHECK_FALSE(rbac.hasPermission("post.nope"));
        NOVA_CHECK_EQ(rbac.roles().size(), static_cast<std::size_t>(4));
        NOVA_CHECK_EQ(rbac.permissions().size(), static_cast<std::size_t>(3));

        RbacUser admin("u-9", {"admin"});
        RbacUser editor("u-2", {"editor"});
        RbacUser user("u-3", {"user"});
        RbacUser nobody("u-4");

        NOVA_CHECK_TRUE(rbac.can(admin, "post.delete"));
        NOVA_CHECK_TRUE(rbac.can(admin, "post.edit"));       // inheritance
        NOVA_CHECK_TRUE(rbac.can(admin, "post.view"));       // do level
        NOVA_CHECK_TRUE(rbac.can(editor, "post.edit"));
        NOVA_CHECK_TRUE(rbac.can(editor, "post.view"));
        NOVA_CHECK_FALSE(rbac.can(editor, "post.delete"));
        NOVA_CHECK_TRUE(rbac.can(user, "post.view"));
        NOVA_CHECK_FALSE(rbac.can(user, "post.edit"));
        NOVA_CHECK_FALSE(rbac.can(nobody, "post.view"));     // deny by default
        NOVA_CHECK_FALSE(rbac.can(admin, ""));
        NOVA_CHECK_FALSE(rbac.can(nobody, "kuch.bhi"));

        NOVA_CHECK_TRUE(rbac.cannot(user, "post.delete"));
        NOVA_CHECK_TRUE(rbac.hasRole(admin, "user"));        // inheritance se
        NOVA_CHECK_TRUE(rbac.hasPermission(admin, "post.edit"));
        NOVA_CHECK_EQ(rbac.rolesOf(admin).size(), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(rbac.permissionsOf(admin).size(), static_cast<std::size_t>(3));
        NOVA_CHECK_TRUE(rbac.canAny(user, {"post.delete", "post.view"}));
        NOVA_CHECK_FALSE(rbac.canAny(user, {"post.delete", "user.ban"}));
        NOVA_CHECK_TRUE(rbac.canAll(user, {"post.view"}));
        NOVA_CHECK_FALSE(rbac.canAll(user, {"post.view", "post.edit"}));
        NOVA_CHECK_EQ(rbac.userRoles("u-1").size(), static_cast<std::size_t>(1));

        // userRoles se bhi role milta hai
        RbacUser assigned("u-1");
        NOVA_CHECK_TRUE(rbac.can(assigned, "post.edit"));
        NOVA_CHECK_FALSE(rbac.can(assigned, "post.delete"));

        // revoke
        rbac.revoke("editor", "post.edit");
        NOVA_CHECK_FALSE(rbac.can(editor, "post.edit"));
        rbac.grant("editor", "post.edit");
    }

    {
        // gates: allow / deny callbacks
        Rbac rbac;
        rbac.addRole("member").addPermission("post.edit").grant("member", "post.edit")
                .gate("post.edit", [](const RbacUser& u, const std::string&,
                                      const std::map<std::string, std::string>& args) {
                    auto it = args.find("owner_id");
                    return it != args.end() && it->second == u.id;
                })
                .denyGate("post.edit", [](const RbacUser& u, const std::string&,
                                          const std::map<std::string, std::string>&) {
                    return u.id == "banned";
                })
                .gate("comment.create", [](const RbacUser& u, const std::string&,
                                           const std::map<std::string, std::string>&) {
                    return !u.roles.empty();
                });

        RbacUser owner("owner-1");
        RbacUser other("other-1");
        RbacUser banned("banned", {"member"});
        RbacUser guest("g-1");

        NOVA_CHECK_FALSE(rbac.can(owner, "post.edit"));                    // owner_id nahi diya
        NOVA_CHECK_TRUE(rbac.can(owner, "post.edit", {{"owner_id", "owner-1"}}));
        NOVA_CHECK_FALSE(rbac.can(other, "post.edit", {{"owner_id", "owner-1"}}));
        NOVA_CHECK_FALSE(rbac.can(banned, "post.edit", {{"owner_id", "banned"}}));   // deny gate jeeta
        NOVA_CHECK_FALSE(rbac.can(owner, "comment.create"));       // role nahi hai
        NOVA_CHECK_FALSE(rbac.can(guest, "comment.create"));
        NOVA_CHECK_TRUE(rbac.can(RbacUser("withrole", {"member"}), "comment.create"));
        NOVA_CHECK_FALSE(rbac.can(owner, "post.delete"));

        // before = superadmin
        rbac.before([](const RbacUser& u, const std::string&,
                       const std::map<std::string, std::string>&) {
            return u.id == "root";
        });
        NOVA_CHECK_TRUE(rbac.can(RbacUser("root"), "post.delete"));
        NOVA_CHECK_FALSE(rbac.can(RbacUser("banned", {"member"}), "post.edit",
                                  {{"owner_id", "banned"}}));   // deny pehle aata hai
    }

    {
        // authorize middleware
        Rbac rbac;
        rbac.addRole("editor").grant("editor", "post.edit");
        Router router;
        router.use("can:post.edit", rbac.authorize("post.edit"));
        router.get("/posts/edit", [](const Request&, Response& res) { res.setBody("editor"); })
                .middleware("can:post.edit");

        Request req = Request::create("GET", "/posts/edit");
        Response res;
        router.handle(req, res);
        NOVA_CHECK_EQ(res.status(), 403);
        NOVA_CHECK_TRUE(res.body().find("Forbidden") != std::string::npos);

        Request allowed = Request::create("GET", "/posts/edit");
        allowed.setAttribute("auth.user_id", "u-1").setAttribute("auth.roles", "editor");
        Response okRes;
        router.handle(allowed, okRes);
        NOVA_CHECK_EQ(okRes.status(), 200);
        NOVA_CHECK_STR_EQ(okRes.body(), "editor");
    }

    // ------------------------------------------------------------
    //  5. CSRF
    // ------------------------------------------------------------
    {
        SessionStore csrfStore;
        Csrf csrf(csrfStore);
        NOVA_CHECK_STR_EQ(csrf.fieldName(), "_token");
        NOVA_CHECK_STR_EQ(csrf.headerName(), "X-CSRF-Token");

        Session& session = csrfStore.create();
        const std::string token = csrf.token(session);
        NOVA_CHECK_EQ(token.size(), static_cast<std::size_t>(64));
        NOVA_CHECK_STR_EQ(csrf.token(session), token);        // wahi token dobara
        NOVA_CHECK_STR_EQ(csrf.peek(session), token);
        NOVA_CHECK_TRUE(csrf.verify(session, token));
        NOVA_CHECK_FALSE(csrf.verify(session, "wrong"));
        NOVA_CHECK_FALSE(csrf.verify(session, ""));

        // naye session ka token alag
        Session& other = csrfStore.create();
        NOVA_CHECK_TRUE(csrf.token(other) != token);
        NOVA_CHECK_EQ(Csrf::generateToken().size(), static_cast<std::size_t>(64));

        // csrfField helper
        const std::string field = csrf.csrfField(session);
        NOVA_CHECK_TRUE(field.find("name=\"_token\"") != std::string::npos);
        NOVA_CHECK_TRUE(field.find(token) != std::string::npos);
        NOVA_CHECK_TRUE(field.find("type=\"hidden\"") != std::string::npos);

        // header se verify
        Request headerReq = withSession("POST", "/posts", session.id());
        headerReq.setHeader("X-CSRF-Token", token);
        NOVA_CHECK_TRUE(csrf.verifyRequest(headerReq));

        // form field se verify
        Request formReq = withSession("POST", "/posts", session.id());
        formReq.setHeader("Content-Type", "application/x-www-form-urlencoded");
        formReq.setBody("title=hi&_token=" + token);
        NOVA_CHECK_TRUE(csrf.verifyRequest(formReq));

        // galat token
        Request badReq = withSession("POST", "/posts", session.id());
        badReq.setHeader("X-CSRF-Token", "nope");
        NOVA_CHECK_FALSE(csrf.verifyRequest(badReq));

        // session hi nahi
        Request noSession = Request::create("POST", "/posts");
        noSession.setHeader("X-CSRF-Token", token);
        NOVA_CHECK_FALSE(csrf.verifyRequest(noSession));

        NOVA_CHECK_TRUE(Csrf::isSafeMethod("GET"));
        NOVA_CHECK_TRUE(Csrf::isSafeMethod("get"));
        NOVA_CHECK_TRUE(Csrf::isSafeMethod("HEAD"));
        NOVA_CHECK_TRUE(Csrf::isSafeMethod("OPTIONS"));
        NOVA_CHECK_FALSE(Csrf::isSafeMethod("POST"));
        NOVA_CHECK_FALSE(Csrf::isSafeMethod("DELETE"));
        NOVA_CHECK_FALSE(Csrf::isSafeMethod("PATCH"));

        // middleware
        Router router;
        router.use("csrf", csrf.middleware());
        router.post("/posts", [](const Request&, Response& res) { res.setBody("saved"); })
                .middleware("csrf");
        router.get("/posts", [](const Request&, Response& res) { res.setBody("list"); })
                .middleware("csrf");
        router.del("/posts", [](const Request&, Response& res) { res.setBody("deleted"); })
                .middleware("csrf");

        Request okPost = withSession("POST", "/posts", session.id());
        okPost.setHeader("X-CSRF-Token", token);
        Response okRes;
        router.handle(okPost, okRes);
        NOVA_CHECK_EQ(okRes.status(), 200);
        NOVA_CHECK_STR_EQ(okRes.body(), "saved");

        Request badPost = withSession("POST", "/posts", session.id());
        badPost.setHeader("X-CSRF-Token", "nope");
        Response badRes;
        router.handle(badPost, badRes);
        NOVA_CHECK_EQ(badRes.status(), 419);
        NOVA_CHECK_TRUE(badRes.body().find("CSRF") != std::string::npos);

        Request noTok = withSession("DELETE", "/posts", session.id());
        Response noTokRes;
        router.handle(noTok, noTokRes);
        NOVA_CHECK_EQ(noTokRes.status(), 419);

        // GET safe hai
        Request getReq = withSession("GET", "/posts", session.id());
        Response getRes;
        router.handle(getReq, getRes);
        NOVA_CHECK_EQ(getRes.status(), 200);

        // except paths
        Csrf relaxed(csrfStore);
        relaxed.setExceptPaths({"/api/webhook"}).setStatus(403);
        RouteMiddleware mw = relaxed.middleware();
        Request hook = Request::create("POST", "/api/webhook");
        Response hookRes;
        NOVA_CHECK_TRUE(mw(hook, hookRes));
    }

    // ------------------------------------------------------------
    //  6. CORS
    // ------------------------------------------------------------
    {
        Cors cors;
        cors.allowOrigin("https://app.example.com")
                .allowOriginSuffix("*.cdn.example.com")
                .allowOrigin("https://bare.org")
                .allowOriginSuffix(".suffix.org")
                .allowCredentials(true)
                .exposeHeaders("X-RateLimit-Limit, X-Total-Count")
                .maxAge(600)
                .allowMethods("GET, POST, PUT, PATCH, DELETE, OPTIONS")
                .allowHeaders("Content-Type, Authorization, X-CSRF-Token");

        NOVA_CHECK_TRUE(cors.originAllowed("https://app.example.com"));
        NOVA_CHECK_FALSE(cors.originAllowed("https://evil.com"));
        NOVA_CHECK_FALSE(cors.originAllowed(""));
        NOVA_CHECK_TRUE(cors.originAllowed("https://img.cdn.example.com"));
        NOVA_CHECK_FALSE(cors.originAllowed("https://cdn.example.com"));
        NOVA_CHECK_TRUE(cors.originAllowed("https://bare.org"));
        NOVA_CHECK_TRUE(cors.originAllowed("https://a.suffix.org"));
        NOVA_CHECK_TRUE(cors.originAllowed("https://suffix.org"));
        NOVA_CHECK_FALSE(cors.originAllowed("https://notsuffix.org"));
        NOVA_CHECK_TRUE(cors.credentials());
        NOVA_CHECK_EQ(cors.maxAgeSeconds(), 600);
        NOVA_CHECK_STR_EQ(cors.resolveOrigin("https://app.example.com"), "https://app.example.com");
        NOVA_CHECK_STR_EQ(cors.resolveOrigin("https://evil.com"), "");

        // simple request: headers lagte hain, aage jaata hai
        Request req = Request::create("GET", "/api/items");
        req.setHeader("Origin", "https://app.example.com");
        Response res;
        RouteMiddleware mw = cors.middleware();
        NOVA_CHECK_TRUE(mw(req, res));
        NOVA_CHECK_STR_EQ(res.header("Access-Control-Allow-Origin"), "https://app.example.com");
        NOVA_CHECK_STR_EQ(res.header("Access-Control-Allow-Credentials"), "true");
        NOVA_CHECK_STR_EQ(res.header("Access-Control-Expose-Headers"), "X-RateLimit-Limit, X-Total-Count");
        NOVA_CHECK_STR_EQ(res.header("Vary"), "Origin");

        // origin header nahi -> koi CORS header nahi, par aage jaata hai
        Request plain = Request::create("GET", "/api/items");
        Response plainRes;
        NOVA_CHECK_TRUE(mw(plain, plainRes));
        NOVA_CHECK_STR_EQ(plainRes.header("Access-Control-Allow-Origin"), "");

        // preflight
        Request pre = Request::create("OPTIONS", "/api/items");
        pre.setHeader("Origin", "https://app.example.com");
        pre.setHeader("Access-Control-Request-Method", "POST");
        Response preRes;
        NOVA_CHECK_FALSE(mw(pre, preRes));
        NOVA_CHECK_EQ(preRes.status(), 204);
        NOVA_CHECK_STR_EQ(preRes.header("Access-Control-Allow-Origin"), "https://app.example.com");
        NOVA_CHECK_STR_EQ(preRes.header("Access-Control-Allow-Methods"),
                          "GET, POST, PUT, PATCH, DELETE, OPTIONS");
        NOVA_CHECK_STR_EQ(preRes.header("Access-Control-Max-Age"), "600");
        NOVA_CHECK_TRUE(preRes.header("Access-Control-Allow-Headers").find("X-CSRF-Token")
                        != std::string::npos);

        // preflight from disallowed origin -> 403
        Request preBad = Request::create("OPTIONS", "/api/items");
        preBad.setHeader("Origin", "https://evil.com");
        preBad.setHeader("Access-Control-Request-Method", "POST");
        Response preBadRes;
        NOVA_CHECK_FALSE(mw(preBad, preBadRes));
        NOVA_CHECK_EQ(preBadRes.status(), 403);

        // wildcard
        Cors all;
        all.allowAllOrigins().allowCredentials(false);
        NOVA_CHECK_TRUE(all.originAllowed("https://anything.example"));
        NOVA_CHECK_STR_EQ(all.resolveOrigin("https://anything.example"), "*");
        all.allowCredentials(true);
        NOVA_CHECK_STR_EQ(all.resolveOrigin("https://anything.example"), "https://anything.example");

        Cors local;
        local.allowLocalhost(true);
        NOVA_CHECK_TRUE(local.originAllowed("http://localhost:5173"));
        NOVA_CHECK_FALSE(local.originAllowed("https://evil.com"));

        Cors empty;
        NOVA_CHECK_FALSE(empty.originAllowed("https://app.example.com"));
        NOVA_CHECK_TRUE(empty.resolveOrigin("https://app.example.com").empty());
    }

    // ------------------------------------------------------------
    //  7. Security headers
    // ------------------------------------------------------------
    {
        SecurityHeaders headers;
        NOVA_CHECK_STR_EQ(headers.csp(), "default-src 'self'");
        NOVA_CHECK_TRUE(headers.hstsEnabled());

        Response res;
        headers.apply(res);
        NOVA_CHECK_STR_EQ(res.header("Content-Security-Policy"), "default-src 'self'");
        NOVA_CHECK_STR_EQ(res.header("X-Frame-Options"), "DENY");
        NOVA_CHECK_STR_EQ(res.header("X-Content-Type-Options"), "nosniff");
        NOVA_CHECK_STR_EQ(res.header("Referrer-Policy"), "strict-origin-when-cross-origin");
        NOVA_CHECK_TRUE(res.header("Permissions-Policy").find("geolocation=()") != std::string::npos);
        NOVA_CHECK_STR_EQ(res.header("Strict-Transport-Security"), "");   // http par HSTS nahi

        // middleware: http request -> HSTS nahi, https -> HSTS
        RouteMiddleware mw = headers.middleware();
        Request httpReq = Request::create("GET", "/");
        Response httpRes;
        NOVA_CHECK_TRUE(mw(httpReq, httpRes));
        NOVA_CHECK_STR_EQ(httpRes.header("Strict-Transport-Security"), "");

        Request httpsReq = Request::create("GET", "/");
        httpsReq.setHeader("X-Forwarded-Proto", "https");
        Response httpsRes;
        NOVA_CHECK_TRUE(mw(httpsReq, httpsRes));
        NOVA_CHECK_STR_EQ(httpsRes.header("Strict-Transport-Security"),
                          "max-age=31536000; includeSubDomains");
        NOVA_CHECK_STR_EQ(httpsRes.header("X-Frame-Options"), "DENY");

        // sab configurable
        SecurityHeaders custom;
        custom.setCsp("default-src 'self'; img-src 'self' data:")
                .setHsts(63072000, true, true)
                .setXFrameOptions("SAMEORIGIN")
                .setReferrerPolicy("no-referrer")
                .setPermissionsPolicy("geolocation=(), camera=()")
                .setHeader("Cross-Origin-Opener-Policy", "same-origin")
                .hstsOnlyOnHttps(false);
        Response cres;
        custom.middleware()(Request::create("GET", "/"), cres);
        NOVA_CHECK_STR_EQ(cres.header("Content-Security-Policy"),
                          "default-src 'self'; img-src 'self' data:");
        NOVA_CHECK_STR_EQ(cres.header("Strict-Transport-Security"),
                          "max-age=63072000; includeSubDomains; preload");
        NOVA_CHECK_STR_EQ(cres.header("X-Frame-Options"), "SAMEORIGIN");
        NOVA_CHECK_STR_EQ(cres.header("Referrer-Policy"), "no-referrer");
        NOVA_CHECK_STR_EQ(cres.header("Permissions-Policy"), "geolocation=(), camera=()");
        NOVA_CHECK_STR_EQ(cres.header("Cross-Origin-Opener-Policy"), "same-origin");

        // off karna
        SecurityHeaders none;
        none.disableCsp().disableHsts().disableXFrameOptions().disableReferrerPolicy()
                .disablePermissionsPolicy().disableXContentTypeOptions();
        Response nres;
        none.middleware()(Request::create("GET", "/"), nres);
        NOVA_CHECK_STR_EQ(nres.header("Content-Security-Policy"), "");
        NOVA_CHECK_STR_EQ(nres.header("X-Frame-Options"), "");
        NOVA_CHECK_STR_EQ(nres.header("X-Content-Type-Options"), "");
        NOVA_CHECK_STR_EQ(nres.header("Referrer-Policy"), "");
        NOVA_CHECK_STR_EQ(nres.header("Permissions-Policy"), "");
    }

    // ------------------------------------------------------------
    //  8. HTML sanitizer / purifier
    // ------------------------------------------------------------
    {
        HtmlSanitizer s;
        NOVA_CHECK_TRUE(s.isAllowedTag("p"));
        NOVA_CHECK_TRUE(s.isAllowedTag("strong"));
        NOVA_CHECK_FALSE(s.isAllowedTag("script"));
        NOVA_CHECK_TRUE(s.isAllowedAttribute("a", "href"));
        NOVA_CHECK_FALSE(s.isAllowedAttribute("a", "onclick"));
        NOVA_CHECK_FALSE(s.isAllowedAttribute("p", "onmouseover"));
        NOVA_CHECK_TRUE(s.isAllowedAttribute("p", "class"));
        NOVA_CHECK_TRUE(HtmlSanitizer::isVoidTag("br"));
        NOVA_CHECK_FALSE(HtmlSanitizer::isVoidTag("div"));

        NOVA_CHECK_STR_EQ(s.sanitize("<p>hello</p>"), "<p>hello</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("<p class=\"x\" id=\"y\">hi</p>"),
                          "<p class=\"x\" id=\"y\">hi</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("<p><strong>bold</strong></p>"),
                          "<p><strong>bold</strong></p>");

        // <script> aur andar ka code dono gayab
        NOVA_CHECK_STR_EQ(s.sanitize("<p>hi</p><script>alert('xss')</script>"), "<p>hi</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("<SCRIPT>evil()</SCRIPT>ok"), "ok");
        NOVA_CHECK_STR_EQ(s.sanitize("<p>a</p><style>body{}</style><p>b</p>"), "<p>a</p><p>b</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("<iframe src=\"x\"></iframe>safe"), "safe");

        // event handlers hat jaate hain
        NOVA_CHECK_STR_EQ(s.sanitize("<img src=\"a.png\" onerror=\"alert(1)\">"),
                          "<img src=\"a.png\">");
        NOVA_CHECK_STR_EQ(s.sanitize("<p onclick=\"x()\">t</p>"), "<p>t</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("<div onmouseover='x'>t</div>"), "<div>t</div>");

        // javascript: URLs
        NOVA_CHECK_STR_EQ(s.sanitize("<a href=\"javascript:alert(1)\">click</a>"),
                          "<a>click</a>");
        NOVA_CHECK_STR_EQ(s.sanitize("<a href=\"JaVaScRiPt:alert(1)\">c</a>"), "<a>c</a>");
        NOVA_CHECK_STR_EQ(s.sanitize("<a href=\"  javascript:alert(1)\">c</a>"), "<a>c</a>");
        NOVA_CHECK_STR_EQ(s.sanitize("<a href=\"https://nova.dev\">ok</a>"),
                          "<a href=\"https://nova.dev\">ok</a>");
        NOVA_CHECK_STR_EQ(s.sanitize("<a href=\"mailto:a@b.com\">mail</a>"),
                          "<a href=\"mailto:a@b.com\">mail</a>");
        NOVA_CHECK_STR_EQ(s.sanitize("<a href=\"data:text/html;base64,PHN2Zz4=\">x</a>"), "<a>x</a>");
        NOVA_CHECK_STR_EQ(s.sanitize("<img src=\"javascript:alert(1)\">"), "<img>");

        // comments, doctype, unknown tags
        NOVA_CHECK_STR_EQ(s.sanitize("<!-- secret --><p>t</p>"), "<p>t</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("<!DOCTYPE html><p>t</p>"), "<p>t</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("<blink>hi</blink>"), "hi");

        // text escape
        NOVA_CHECK_STR_EQ(s.sanitize("a < b & c > d"), "a &lt; b &amp; c &gt; d");
        NOVA_CHECK_STR_EQ(s.sanitize("<p>5 &lt; 6</p>"), "<p>5 &lt; 6</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("<p>1 &amp; 2</p>"), "<p>1 &amp; 2</p>");
        NOVA_CHECK_STR_EQ(HtmlSanitizer::escape("<b>\"x\"</b>"),
                          "&lt;b&gt;&quot;x&quot;&lt;/b&gt;");
        NOVA_CHECK_STR_EQ(HtmlSanitizer::stripTags("<b>hi</b> there"), "hi there");

        // attribute value ke andar injection
        NOVA_CHECK_STR_EQ(s.sanitize("<a href=\"x\" onclick=\"y\">t</a>"), "<a href=\"x\">t</a>");
        NOVA_CHECK_STR_EQ(s.sanitize("<a href=x onmouseover=alert(1)>t</a>"), "<a href=\"x\">t</a>");

        // style attribute default me nahi
        NOVA_CHECK_STR_EQ(s.sanitize("<p style=\"color:red\">t</p>"), "<p>t</p>");

        // adhura tag
        NOVA_CHECK_STR_EQ(s.sanitize("<p>ok</p><div"), "<p>ok</p>");
        NOVA_CHECK_STR_EQ(s.sanitize("3 < 5"), "3 &lt; 5");

        // apni marzi se allowlist badlo
        HtmlSanitizer custom;
        custom.allowTag("iframe")
                .allowAttribute("data-id", "div")
                .allowAttribute("src", "iframe")
                .allowUrlScheme("ftp");
        NOVA_CHECK_TRUE(custom.isAllowedTag("iframe"));
        NOVA_CHECK_STR_EQ(custom.sanitize("<iframe src=\"https://x\"></iframe>"),
                          "<iframe src=\"https://x\"></iframe>");
        NOVA_CHECK_STR_EQ(custom.sanitize("<div data-id=\"7\">t</div>"),
                          "<div data-id=\"7\">t</div>");
        custom.disallowTag("b");
        NOVA_CHECK_STR_EQ(custom.sanitize("<b>t</b>"), "t");
        NOVA_CHECK_STR_EQ(custom.sanitize("<a href=\"ftp://files\">f</a>"),
                          "<a href=\"ftp://files\">f</a>");

        // stripDisallowedContent off -> andar ka text bachta hai
        HtmlSanitizer keep;
        keep.setStripDisallowedContent(false);
        NOVA_CHECK_STR_EQ(keep.sanitize("<script>alert(1)</script>"), "alert(1)");
        NOVA_CHECK_STR_EQ(keep.sanitize("<script>x</script>"), "x");

        // allowedTags list
        NOVA_CHECK_TRUE(!s.allowedTags().empty());
        NOVA_CHECK_TRUE(HtmlSanitizer::isSafeUrl("https://x.dev/a"));
        NOVA_CHECK_TRUE(HtmlSanitizer::isSafeUrl("/relative"));
        NOVA_CHECK_FALSE(HtmlSanitizer::isSafeUrl("javascript:alert(1)"));
        NOVA_CHECK_FALSE(HtmlSanitizer::isSafeUrl("vbscript:x"));
        NOVA_CHECK_FALSE(HtmlSanitizer::isSafeUrl("data:text/html,x"));
    }

    // ------------------------------------------------------------
    //  9. Sab ek saath: Router pipeline
    // ------------------------------------------------------------
    {
        SessionStore pipeStore;
        SessionAuth pipeAuth(pipeStore);
        Csrf pipeCsrf(pipeStore);
        SecurityHeaders pipeHeaders;
        Cors pipeCors;
        pipeCors.allowOrigin("https://app.example.com");

        Router router;
        router.use(pipeHeaders.middleware());     // global
        router.use(pipeCors.middleware());
        router.use(pipeCsrf.middleware());
        router.get("/ping", [](const Request&, Response& res) { res.setBody("pong"); });

        Request req = Request::create("GET", "/ping");
        req.setHeader("Origin", "https://app.example.com");
        req.setHeader("X-Forwarded-Proto", "https");
        Response res;
        router.handle(req, res);
        NOVA_CHECK_EQ(res.status(), 200);
        NOVA_CHECK_STR_EQ(res.body(), "pong");
        NOVA_CHECK_STR_EQ(res.header("Access-Control-Allow-Origin"), "https://app.example.com");
        NOVA_CHECK_STR_EQ(res.header("X-Frame-Options"), "DENY");
        NOVA_CHECK_TRUE(res.header("Strict-Transport-Security").rfind("max-age=", 0) == 0);

        // login -> csrf token -> POST chalta hai
        Request loginReq = Request::create("POST", "/login");
        Response loginRes;
        Session& s = pipeAuth.login(loginReq, loginRes, "user-55");
        const std::string tok = pipeCsrf.token(s);

        router.post("/ping", [](const Request&, Response& res) { res.setBody("posted"); });
        Request postReq = withSession("POST", "/ping", s.id());
        postReq.setHeader("X-CSRF-Token", tok);
        Response postRes;
        router.handle(postReq, postRes);
        NOVA_CHECK_EQ(postRes.status(), 200);
        NOVA_CHECK_STR_EQ(postRes.body(), "posted");
    }
}
NOVA_TEST_END()
