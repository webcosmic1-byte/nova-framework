// ============================================================
//  nova::Router self-check
// ============================================================

#include <nova/Http/Router.hpp>

#include <cstdio>
#include <string>

using namespace nova;
using nova::Http::Request;
using nova::Http::Response;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

} // namespace

int main()
{
    std::printf("nova::Router self-check\n");
    std::printf("=======================\n\n");

    // ---- pattern matching (static) ----
    {
        std::map<std::string, std::string> params;
        checkBool("static match", Router::matchPattern("/about", "/about", params), true);
        checkBool("static no match", Router::matchPattern("/about", "/contact", params), false);
        checkBool("param match", Router::matchPattern("/user/{id}", "/user/42", params), true);
        checkStr("param value", params["id"], "42");
        checkBool("param missing segment", Router::matchPattern("/user/{id}", "/user", params), false);
        checkBool("extra segment", Router::matchPattern("/user/{id}", "/user/42/extra", params), false);
        checkBool("trailing slash ok", Router::matchPattern("/user/{id}", "/user/42/", params), true);
        checkBool("two params", Router::matchPattern("/post/{pid}/comment/{cid}", "/post/7/comment/9", params), true);
        checkStr("two params 1", params["pid"], "7");
        checkStr("two params 2", params["cid"], "9");
        checkBool("optional present", Router::matchPattern("/page/{n?}", "/page/3", params), true);
        checkStr("optional value", params["n"], "3");
        checkBool("optional missing", Router::matchPattern("/page/{n?}", "/page", params), true);
        checkBool("wildcard rest", Router::matchPattern("/files/{path*}", "/files/a/b/c.txt", params), true);
        checkStr("wildcard value", params["path"], "a/b/c.txt");
        checkBool("wildcard empty", Router::matchPattern("/files/{path*}", "/files", params), true);
        checkStr("wildcard empty value", params["path"], "");
        checkBool("glob star", Router::matchPattern("/static/*", "/static/css/app.css", params), true);
        checkBool("glob star empty", Router::matchPattern("/static/*", "/static", params), true);
        checkBool("glob ?", Router::matchPattern("/img/?.png", "/img/a.png", params), true);
        checkBool("glob ? no match", Router::matchPattern("/img/?.png", "/img/ab.png", params), false);
        checkBool("root", Router::matchPattern("/", "/", params), true);
        checkBool("isParamSegment", Router::isParamSegment("{id}"), true);
        checkBool("isParamSegment literal", Router::isParamSegment("id"), false);
    }

    // ---- adding routes + dispatch ----
    {
        Router router;
        router.get("/", [](const Request&, Response& res) { res.setBody("home"); });
        router.get("/user/{id}", [](const Request& req, Response& res) {
            res.setBody("user " + req.param("id"));
        }).name("user.show");
        router.post("/user/{id}", [](const Request& req, Response& res) {
            res.setStatus(201).setBody("created " + req.param("id"));
        });
        router.any("/any", [](const Request& req, Response& res) { res.setBody("any " + req.method()); });

        checkInt("routeCount", static_cast<long long>(router.routeCount()), 4);
        checkBool("hasRoute name", router.hasRoute("user.show"), true);
        checkBool("hasRoute missing", router.hasRoute("nope"), false);
        checkStr("route(name) pattern", router.route("user.show")->pattern, "/user/{id}");
        checkInt("routeNames size", static_cast<long long>(router.routeNames().size()), 1);

        {
            Request req = Request::create("GET", "/");
            Response res;
            checkBool("dispatch home", router.dispatch(req, res), true);
            checkStr("dispatch home body", res.body(), "home");
        }
        {
            Request req = Request::create("GET", "/user/42");
            Response res;
            checkBool("dispatch param", router.dispatch(req, res), true);
            checkStr("dispatch param body", res.body(), "user 42");
            checkStr("request got param", req.param("id"), "42");
        }
        {
            Request req = Request::create("POST", "/user/7");
            Response res;
            router.dispatch(req, res);
            checkInt("POST status", res.status(), 201);
            checkStr("POST body", res.body(), "created 7");
        }
        {
            Request req = Request::create("DELETE", "/any");
            Response res;
            router.dispatch(req, res);
            checkStr("any method", res.body(), "any DELETE");
        }
        {
            Request req = Request::create("GET", "/missing");
            Response res;
            checkBool("dispatch miss -> false", router.dispatch(req, res), false);
        }
        {
            Request req = Request::create("DELETE", "/user/1");
            Response res;
            router.handle(req, res);
            checkInt("handle 405 status", res.status(), 405);
            checkStr("handle 405 Allow", res.header("Allow"), "GET, POST");
        }
        {
            Request req = Request::create("GET", "/nope");
            Response res;
            router.handle(req, res);
            checkInt("handle 404 status", res.status(), 404);
            checkStr("handle 404 body", res.body(), "Not Found");
        }
        {
            Request req = Request::create("HEAD", "/user/9");
            Response res;
            checkBool("HEAD falls back to GET", router.dispatch(req, res), true);
            checkStr("HEAD body from GET", res.body(), "user 9");
        }
    }

    // ---- method helpers ----
    {
        Router router;
        router.put("/a", [](const Request&, Response& res) { res.setBody("put"); });
        router.patch("/b", [](const Request&, Response& res) { res.setBody("patch"); });
        router.del("/c", [](const Request&, Response& res) { res.setBody("del"); });
        router.options("/d", [](const Request&, Response& res) { res.setBody("opt"); });
        router.head("/e", [](const Request&, Response& res) { res.setBody("head"); });
        checkBool("put", router.has("PUT", "/a"), true);
        checkBool("patch", router.has("PATCH", "/b"), true);
        checkBool("del", router.has("DELETE", "/c"), true);
        checkBool("options", router.has("OPTIONS", "/d"), true);
        checkBool("head", router.has("HEAD", "/e"), true);
        checkInt("methods count", static_cast<long long>(router.methods().size()), 5);
        router.matchMethods({"GET", "POST"}, "/multi", [](const Request&, Response& res) { res.setBody("multi"); });
        checkBool("matchMethods GET", router.has("GET", "/multi"), true);
        checkBool("matchMethods POST", router.has("POST", "/multi"), true);
        checkBool("matchMethods PUT no", router.has("PUT", "/multi"), false);
        router.clear();
        checkInt("clear", static_cast<long long>(router.routeCount()), 0);
    }

    // ---- middleware ----
    {
        Router router;
        std::vector<std::string> order;

        router.use("auth", [&order](const Request& req, Response& res) {
            if (req.header("X-Token") != "ok") {
                res.setStatus(401).setBody("no token");
                return false;
            }
            order.push_back("auth");
            return true;
        });
        router.use([&order](const Request&, Response&) {
            order.push_back("global");
            return true;
        });

        router.get("/secret", [&order](const Request&, Response& res) {
            order.push_back("handler");
            res.setBody("secret");
        }).middleware("auth");

        router.get("/open", [&order](const Request&, Response& res) {
            order.push_back("handler");
            res.setBody("open");
        });

        checkBool("hasMiddleware", router.hasMiddleware("auth"), true);
        checkBool("hasMiddleware missing", router.hasMiddleware("nope"), false);

        {
            Request req = Request::create("GET", "/secret");
            Response res;
            router.dispatch(req, res);
            checkInt("auth blocks 401", res.status(), 401);
            checkStr("auth block body", res.body(), "no token");
            checkInt("handler not called when blocked", static_cast<long long>(order.size()), 1);
            checkStr("global ran before auth", order[0], "global");
        }
        order.clear();
        {
            Request req = Request::create("GET", "/secret");
            req.setHeader("X-Token", "ok");
            Response res;
            router.dispatch(req, res);
            checkStr("auth passes body", res.body(), "secret");
            checkInt("order size", static_cast<long long>(order.size()), 3);
            checkStr("order 0", order[0], "global");
            checkStr("order 1", order[1], "auth");
            checkStr("order 2", order[2], "handler");
        }
        order.clear();
        {
            Request req = Request::create("GET", "/open");
            Response res;
            router.dispatch(req, res);
            checkStr("open route", res.body(), "open");
            checkInt("open order size", static_cast<long long>(order.size()), 2);
        }
    }

    // ---- groups ----
    {
        Router router;
        router.group("/api", [](Router& r) {
            r.get("/health", [](const Request&, Response& res) { res.setBody("ok"); });
            r.group("/v1", [](Router& r2) {
                r2.get("/users/{id}", [](const Request& req, Response& res) {
                    res.setBody("v1 user " + req.param("id"));
                }).name("api.v1.user");
            });
        });
        checkInt("group routeCount", static_cast<long long>(router.routeCount()), 2);
        checkStr("group pattern", router.routes()[0].pattern, "/api/health");
        checkStr("nested group pattern", router.routes()[1].pattern, "/api/v1/users/{id}");
        {
            Request req = Request::create("GET", "/api/health");
            Response res;
            router.handle(req, res);
            checkStr("group dispatch", res.body(), "ok");
        }
        {
            Request req = Request::create("GET", "/api/v1/users/5");
            Response res;
            router.handle(req, res);
            checkStr("nested group dispatch", res.body(), "v1 user 5");
        }
        checkStr("url() nested", router.url("api.v1.user", {{"id", "5"}}), "/api/v1/users/5");
        checkStr("url() missing param", router.url("api.v1.user"), "");
        checkStr("url() unknown name", router.url("nope"), "");
    }

    // ---- group with middleware ----
    {
        Router router;
        router.use("onlyAdmin", [](const Request& req, Response& res) {
            if (req.header("X-Admin") != "1") {
                res.setStatus(401).setBody("admin only");
                return false;
            }
            return true;
        });
        router.group("/admin", {"onlyAdmin"}, [](Router& r) {
            r.get("/stats", [](const Request&, Response& res) { res.setBody("stats"); });
        });
        {
            Request req = Request::create("GET", "/admin/stats");
            Response res;
            router.handle(req, res);
            checkInt("group middleware blocks", res.status(), 401);
            checkStr("group middleware body", res.body(), "admin only");
        }
        {
            Request req = Request::create("GET", "/admin/stats");
            req.setHeader("X-Admin", "1");
            Response res;
            router.handle(req, res);
            checkStr("group middleware passes", res.body(), "stats");
        }
        checkInt("group middleware attached", static_cast<long long>(router.routes()[0].middleware.size()), 1);
        checkStr("group middleware name", router.routes()[0].middleware[0], "onlyAdmin");
    }

    // ---- where constraints ----
    {
        Router router;
        router.get("/item/{id}", [](const Request& req, Response& res) { res.setBody("item " + req.param("id")); })
            .where("id", "???");
        router.get("/item/{slug}", [](const Request& req, Response& res) { res.setBody("slug " + req.param("slug")); });

        Request num = Request::create("GET", "/item/123");
        Response res;
        router.handle(num, res);
        checkStr("where 3-char route", res.body(), "item 123");

        Request text = Request::create("GET", "/item/hello");
        Response res2;
        router.handle(text, res2);
        checkStr("where non-matching falls through", res2.body(), "slug hello");
    }

    // ---- url() with optional / wildcard / encoding ----
    {
        Router router;
        router.get("/page/{n?}", [](const Request&, Response&) {}).name("page");
        router.get("/files/{path*}", [](const Request&, Response&) {}).name("files");
        router.get("/user/{id}", [](const Request&, Response&) {}).name("user");
        checkStr("url optional given", router.url("page", {{"n", "2"}}), "/page/2");
        checkStr("url optional missing", router.url("page"), "/page");
        checkStr("url wildcard", router.url("files", {{"path", "a/b/c.txt"}}), "/files/a/b/c.txt");
        checkStr("url wildcard missing", router.url("files"), "/files");
        checkStr("url encodes space", router.url("user", {{"id", "a b"}}), "/user/a%20b");
    }

    // ---- custom 404 / 405 ----
    {
        Router router;
        router.setNotFound([](const Request&, Response& res) {
            res.setStatus(404).setBody("custom 404");
        });
        router.setMethodNotAllowed([](const Request&, Response& res) {
            res.setBody("custom 405");
        });
        router.get("/x", [](const Request&, Response&) {});
        {
            Request req = Request::create("GET", "/nope");
            Response res;
            router.handle(req, res);
            checkStr("custom 404", res.body(), "custom 404");
        }
        {
            Request req = Request::create("POST", "/x");
            Response res;
            router.handle(req, res);
            checkInt("custom 405 status", res.status(), 405);
            checkStr("custom 405 body", res.body(), "custom 405");
            checkStr("405 still has Allow", res.header("Allow"), "GET");
        }
    }

    // ---- match() inspection ----
    {
        Router router;
        router.get("/a", [](const Request&, Response&) {});
        router.post("/a", [](const Request&, Response&) {});
        const Router::Match m = router.match("PUT", "/a");
        checkBool("match found false", m.found, false);
        checkInt("allowedMethods size", static_cast<long long>(m.allowedMethods.size()), 2);
        checkStr("allowed 0", m.allowedMethods[0], "GET");
        checkStr("allowed 1", m.allowedMethods[1], "POST");
        const Router::Match ok = router.match("GET", "/a");
        checkBool("match found", ok.found, true);
        checkInt("routeIndex", ok.routeIndex, 0);
        checkStr("match pattern", ok.pattern, "/a");
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
