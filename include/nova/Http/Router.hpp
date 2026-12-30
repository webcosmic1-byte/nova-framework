#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <nova/Http/Middleware.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Json/Json.hpp>

namespace nova {

// Ek route ka handler: request padho, response bhar do.
using RouteHandler = std::function<void(const Http::Request&, Http::Response&)>;

// Middleware: true = aage badho, false = yahin rok do (response bhar chuka hai).
using RouteMiddleware = std::function<bool(const Http::Request&, Http::Response&)>;

// ============================================================
//  nova::Route — ek registered route
// ============================================================
struct Route {
    std::string method;                        // "GET", "POST", ... ya "*" (any)
    std::string pattern;                       // "/user/{id}", "/files/{path*}", "/static/*"
    std::string name;                          // "user.show" (url() ke liye)
    RouteHandler handler;
    std::vector<std::string> middleware;       // named middleware, is order me
    std::vector<RouteMiddleware> middlewareFns; // anonymous per-route middleware (chain)
    std::map<std::string, std::string> where;  // param -> glob pattern (nova::Wildcard: "*", "?")
};

// ============================================================
//  nova::Router — routes, params, middleware, groups
//
//  Usage:
//      nova::Router router;
//      router.get("/user/{id}", [](const nova::Http::Request& req, nova::Http::Response& res) {
//                  res.setBody("user " + req.param("id"));
//              }).name("user.show");
//
//      router.post("/users", handler).middleware("auth");
//      router.group("/api", [](nova::Router& r) {
//          r.get("/health", handler);            // -> /api/health
//      });
//      router.use("auth", myMiddleware);
//
//      nova::Http::Request req = nova::Http::Request::create("GET", "/user/42");
//      nova::Http::Response res;
//      router.handle(req, res);                  // 404/405 bhi khud likh deta hai
//
//  Pattern rules:
//      /user/{id}        ek segment param
//      /user/{id?}       optional segment (missing bhi chalega)
//      /user/{id:\d+}    regex constraint (ECMAScript std::regex, poora segment match)
//      /files/{path*}    baaki ka poora path (slash ke saath)
//      /static/*         Wildcard glob (kisi bhi segment me * aur ?)
// ============================================================
class Router {
public:
    using Handler = RouteHandler;
    using Middleware = RouteMiddleware;

    // match() ka result
    struct Match {
        bool found = false;
        int routeIndex = -1;
        std::map<std::string, std::string> params;
        std::vector<std::string> allowedMethods;   // 405 ke liye
        std::string pattern;
    };

    Router();

    // ---- routes add karo ----
    Router& get(const std::string& pattern, Handler handler);
    Router& post(const std::string& pattern, Handler handler);
    Router& put(const std::string& pattern, Handler handler);
    Router& patch(const std::string& pattern, Handler handler);
    Router& del(const std::string& pattern, Handler handler);
    Router& options(const std::string& pattern, Handler handler);
    Router& head(const std::string& pattern, Handler handler);
    Router& any(const std::string& pattern, Handler handler);          // har method
    // seedha view: router.view("/", "home", {{"title", "Nova"}}) -> GET route jo view render karta hai
    Router& view(const std::string& pattern, const std::string& viewName,
                 const Json& data = Json::object());
    Router& add(const std::string& method, const std::string& pattern, Handler handler);
    Router& matchMethods(const std::vector<std::string>& methods, const std::string& pattern, Handler handler);

    // ---- last added route ki settings (chain me lagao) ----
    Router& name(const std::string& routeName);
    Router& middleware(const std::string& middlewareName);
    Router& middleware(const std::vector<std::string>& names);
    Router& middlewareFn(Middleware fn);       // last route ka anonymous middleware
    Router& where(const std::string& param, const std::string& wildcardPattern);   // glob: "*" koi bhi run, "?" ek char (regex nahi)

    // ---- global middleware ----
    Router& use(const std::string& middlewareName, Middleware fn);
    Router& use(Middleware fn);                                        // har request par
    // handler ke BAAD chalne wala hook (ETag, gzip, logging...) — registration order me
    Router& useAfter(std::function<void(const Http::Request&, Http::Response&)> fn);
    // before + after dono phase wala middleware (responseCache, gzipCompression,
    // contentNegotiation...). before short-circuit kar sakta hai.
    Router& use(const Http::MiddlewareDef& def);
    bool hasMiddleware(const std::string& middlewareName) const;

    // ---- groups ----
    Router& group(const std::string& prefix, const std::function<void(Router&)>& callback);
    Router& group(const std::string& prefix, const std::vector<std::string>& middlewareNames,
                  const std::function<void(Router&)>& callback);

    // ---- matching ----
    Match match(const std::string& method, const std::string& path) const;
    bool has(const std::string& method, const std::string& path) const;
    static bool matchPattern(const std::string& pattern, const std::string& path,
                             std::map<std::string, std::string>& params);
    static bool isParamSegment(const std::string& segment);            // "{id}"

    // ---- dispatch ----
    bool dispatch(Http::Request& request, Http::Response& response) const;   // false = koi route nahi
    void handle(Http::Request& request, Http::Response& response) const;     // 404/405 ke saath

    // ---- names / url ----
    std::string url(const std::string& routeName,
                    const std::map<std::string, std::string>& params = {}) const;
    // alias: route("user.show", {{"id", "42"}}) == url(...)
    std::string route(const std::string& routeName,
                      const std::map<std::string, std::string>& params) const;

    // ---- route cache (route table dump/load) ----
    // JSON me sirf method/pattern/name/middleware/where jaate hain (handlers nahi)
    std::string dumpRoutes() const;
    bool loadRoutes(const std::string& json, std::string* error = nullptr);
    bool hasRoute(const std::string& routeName) const;
    const Route* route(const std::string& routeName) const;

    // ---- fallbacks ----
    Router& setNotFound(Handler handler);
    Router& setMethodNotAllowed(Handler handler);

    // ---- inspection ----
    const std::vector<Route>& routes() const;
    std::size_t routeCount() const;
    std::vector<std::string> methods() const;
    std::vector<std::string> routeNames() const;
    void clear();

private:
    std::vector<Route> routes_;
    std::vector<Middleware> globalMiddleware_;
    Http::MiddlewarePipeline globalStages_;
    std::vector<std::function<void(const Http::Request&, Http::Response&)>> globalAfter_;
    std::map<std::string, Middleware> namedMiddleware_;
    std::string prefix_;
    std::vector<std::string> groupMiddleware_;
    Handler notFoundHandler_;
    Handler methodNotAllowedHandler_;
};

} // namespace nova
