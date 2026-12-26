// ============================================================
//  nova::Api self-check — JSON responses, validator, resource routes, middleware
// ============================================================

#include <nova/Api/Api.hpp>

#include <cstdio>
#include <string>

using namespace nova;
using nova::Http::Request;
using nova::Http::Response;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-36s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-36s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-36s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-36s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-36s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-36s got \"%s\", expected \"%s\"\n", gNum, name,
                    got.c_str(), expected.c_str());
    }
}

} // namespace

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // crash ho to bhi jo print hua wo dikhe
    std::printf("nova::Api self-check\n");
    std::printf("====================\n\n");

    try {
    // ---- response helpers ----
    {
        const Response res = Api::ok({{"id", 7}}, "Fetched");
        checkInt("ok status", res.status(), 200);
        checkBool("ok json content-type", res.isJson(), true);
        const Json body = res.json();
        checkBool("ok success true", body["success"].toBool(), true);
        checkStr("ok message", body["message"].asString(), "Fetched");
        checkInt("ok data.id", body["data"]["id"].toInt(), 7);
    }
    {
        const Response res = Api::created({{"id", 9}});
        checkInt("created status", res.status(), 201);
        checkBool("created success", res.json()["success"].toBool(), true);
    }
    {
        const Response res = Api::noContent();
        checkInt("noContent status", res.status(), 204);
        checkStr("noContent body", res.body(), "");
    }
    {
        const Response res = Api::error("Nope", 400);
        checkInt("error status", res.status(), 400);
        const Json body = res.json();
        checkBool("error success false", body["success"].toBool(), false);
        checkStr("error message", body["message"].asString(), "Nope");
    }
    {
        const Response res = Api::notFound();
        checkInt("notFound status", res.status(), 404);
        checkInt("unauthorized status", Api::unauthorized().status(), 401);
        checkInt("forbidden status", Api::forbidden().status(), 403);
    }
    {
        const Response res = Api::paginated({Json(1), Json(2)}, 10, 2, 2);
        checkInt("paginated status", res.status(), 200);
        const Json body = res.json();
        checkInt("paginated data size", static_cast<long long>(body["data"].size()), 2);
        checkInt("paginated total", body["meta"]["total"].toInt(), 10);
        checkInt("paginated lastPage", body["meta"]["lastPage"].toInt(), 5);
    }

    // ---- validator: passes ----
    {
        const Json input = Json::parse(R"({"name":"nova","email":"a@b.com","age":5})");
        const Api::Validator v = Api::Validator::make(input, {
            {"name", "required|string|min:3|max:20"},
            {"email", "required|email"},
            {"age", "required|integer|between:1,100"},
        });
        checkBool("validator passes", v.passes(), true);
        checkBool("validator fails false", v.fails(), false);
        checkBool("validator errors empty", v.errors().empty(), true);
        checkInt("validated size", static_cast<long long>(v.validated().size()), 3);
    }

    // ---- validator: fails ----
    {
        const Json input = Json::parse(R"({"name":"ab","email":"not-an-email"})");
        const Api::Validator v = Api::Validator::make(input, {
            {"name", "required|string|min:3"},
            {"email", "required|email"},
            {"password", "required"},
        });
        checkBool("validator fails", v.fails(), true);
        checkBool("name error present", v.errors().count("name") == 1, true);
        checkBool("email error present", v.errors().count("email") == 1, true);
        checkBool("password error present", v.errors().count("password") == 1, true);
        checkBool("firstError not empty", !v.firstError().empty(), true);
        checkBool("validated omits missing", v.validated().contains("password"), false);
    }

    // ---- validator: rules ----
    {
        const Json input = Json::parse(R"({"tags":"a","kind":"x","n":3.5,"flag":true,"arr":[1,2]})");
        const Api::Validator v = Api::Validator::make(input, {
            {"tags", "array"},
            {"kind", "in:a,b,c"},
            {"n", "integer"},
            {"flag", "boolean"},
            {"arr", "array|min:2|max:2"},
        });
        checkBool("tags not array -> fail", v.errors().count("tags") == 1, true);
        checkBool("kind in -> fail", v.errors().count("kind") == 1, true);
        checkBool("n integer -> fail", v.errors().count("n") == 1, true);
        checkBool("flag boolean ok", v.errors().count("flag") == 0, true);
        checkBool("arr min/max ok", v.errors().count("arr") == 0, true);
    }
    {
        const Json input = Json::parse(R"({"code":"AB-123"})");
        const Api::Validator v = Api::Validator::make(input, {{"code", "regex:^[A-Z]{2}-[0-9]{3}$"}});
        checkBool("regex passes", v.passes(), true);
    }
    {
        const Json input = Json::parse(R"({"note":null})");
        const Api::Validator v = Api::Validator::make(input, {{"note", "nullable|string"}});
        checkBool("nullable passes", v.passes(), true);
    }

    // ---- validation error response ----
    {
        const Json input = Json::parse(R"({"name":""})");
        const Api::Validator v = Api::Validator::make(input, {{"name", "required|min:3"}});
        const Response res = Api::validationError(v.errors());
        checkInt("validationError 422", res.status(), 422);
        checkBool("validationError has errors", res.json()["errors"].contains("name"), true);
    }

    // ---- resource routes ----
    {
        Router router;
        const Api::ResourceHandlers handlers{
            [](const Request&, Response& res) { res.setBody("index"); },
            [](const Request& req, Response& res) { res.setBody("show " + req.param("id")); },
            [](const Request&, Response& res) { res.setStatus(201).setBody("store"); },
            [](const Request& req, Response& res) { res.setBody("update " + req.param("id")); },
            [](const Request& req, Response& res) { res.setBody("destroy " + req.param("id")); },
        };
        Api::resource(router, "/api/users", handlers, "users");

        checkInt("resource route count", static_cast<long long>(router.routeCount()), 6);
        checkBool("resource name index", router.hasRoute("users.index"), true);
        checkStr("resource url show", router.url("users.show", {{"id", "4"}}), "/api/users/4");

        Request req = Request::create("GET", "/api/users");
        Response res;
        router.handle(req, res);
        checkStr("resource GET index", res.body(), "index");

        req = Request::create("GET", "/api/users/9");
        res.clear();
        router.handle(req, res);
        checkStr("resource GET show", res.body(), "show 9");

        req = Request::create("POST", "/api/users");
        res.clear();
        router.handle(req, res);
        checkInt("resource POST store", res.status(), 201);

        req = Request::create("PUT", "/api/users/3");
        res.clear();
        router.handle(req, res);
        checkStr("resource PUT update", res.body(), "update 3");

        req = Request::create("PATCH", "/api/users/3");
        res.clear();
        router.handle(req, res);
        checkStr("resource PATCH update", res.body(), "update 3");

        req = Request::create("DELETE", "/api/users/5");
        res.clear();
        router.handle(req, res);
        checkStr("resource DELETE destroy", res.body(), "destroy 5");
    }

    // ---- middleware: cors ----
    {
        const RouteMiddleware mw = Api::cors();
        Request req = Request::create("GET", "/x");
        Response res;
        checkBool("cors continues", mw(req, res), true);
        checkStr("cors header", res.header("Access-Control-Allow-Origin"), "*");

        Request pre = Request::create("OPTIONS", "/x");
        Response pres;
        checkBool("cors preflight stops", mw(pre, pres), false);
        checkInt("cors preflight 204", pres.status(), 204);
    }

    // ---- middleware: requireJson ----
    {
        const RouteMiddleware mw = Api::requireJson();
        Request req = Request::create("POST", "/x");
        req.setHeader("Content-Type", "application/json");
        Response res;
        checkBool("requireJson passes", mw(req, res), true);

        Request bad = Request::create("POST", "/x");
        bad.setHeader("Content-Type", "text/plain");
        Response badRes;
        checkBool("requireJson blocks", mw(bad, badRes), false);
        checkInt("requireJson 415", badRes.status(), 415);
    }

    // ---- middleware: bearer + apiKey ----
    {
        const RouteMiddleware mw = Api::bearerAuth("secret-token");
        Request req = Request::create("GET", "/x");
        Response res;
        checkBool("bearer missing -> block", mw(req, res), false);
        checkInt("bearer 401", res.status(), 401);

        Request ok = Request::create("GET", "/x");
        ok.setHeader("Authorization", "Bearer secret-token");
        Response okRes;
        checkBool("bearer correct -> pass", mw(ok, okRes), true);
    }
    {
        const RouteMiddleware mw = Api::apiKey("X-API-Key", "k123");
        Request req = Request::create("GET", "/x");
        req.setHeader("X-API-Key", "k123");
        Response res;
        checkBool("apiKey pass", mw(req, res), true);
    }

    // ---- end to end: router + middleware + Api::ok ----
    {
        Router router;
        router.use("cors", Api::cors());
        router.use("json", Api::requireJson());
        router.post("/api/echo", [](const Request& req, Response& res) {
            const Json body = req.json();
            const Api::Validator v = Api::Validator::make(body, {{"name", "required|string|min:2"}});
            if (v.fails()) { res = Api::validationError(v.errors()); return; }
            res = Api::ok({{"name", body["name"]}}, "Saved");
        }).middleware(std::vector<std::string>{"cors", "json"});

        Request req = Request::create("POST", "/api/echo");
        req.setHeader("Content-Type", "application/json");
        req.setBody(R"({"name":"nova"})");
        Response res;
        router.handle(req, res);
        checkInt("e2e status", res.status(), 200);
        checkStr("e2e name", res.json()["data"]["name"].asString(), "nova");
        checkStr("e2e cors header", res.header("Access-Control-Allow-Origin"), "*");

        Request bad = Request::create("POST", "/api/echo");
        bad.setHeader("Content-Type", "application/json");
        bad.setBody(R"({"name":"x"})");
        Response badRes;
        router.handle(bad, badRes);
        checkInt("e2e validation 422", badRes.status(), 422);
    }

    } catch (const std::exception& e) {
        std::printf("\nEXCEPTION: %s\n", e.what());
        return 1;
    } catch (...) {
        std::printf("\nEXCEPTION: unknown\n");
        return 1;
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
