// ============================================================
//  nova::Http::Client self-check — local nova::Server par asli HTTP calls
// ============================================================

#include <nova/Http/Client.hpp>
#include <nova/Http/Server.hpp>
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
        std::printf("[PASS] %3d  %-34s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-34s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-34s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-34s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-34s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-34s got \"%s\", expected \"%s\"\n", gNum, name,
                    got.c_str(), expected.c_str());
    }
}

} // namespace

int main()
{
    std::printf("nova::Http::Client self-check\n");
    std::printf("=============================\n\n");

    Router router;
    router.get("/hello", [](const Request&, Response& res) {
        res.setText("hi from nova");
    });
    router.get("/users/{id}", [](const Request& req, Response& res) {
        res = Api::ok({{"id", req.param("id")}, {"q", req.queryParam("q")}});
    });
    router.post("/echo", [](const Request& req, Response& res) {
        res = Api::created(req.json());
    });
    router.put("/items/{id}", [](const Request& req, Response& res) {
        res.setBody("put " + req.param("id"));
    });
    router.patch("/items/{id}", [](const Request& req, Response& res) {
        res.setBody("patch " + req.param("id"));
    });
    router.del("/items/{id}", [](const Request& req, Response& res) {
        res.setBody("del " + req.param("id"));
    });
    router.get("/auth", [](const Request& req, Response& res) {
        res.setBody(req.bearerToken());
    });
    router.get("/boom", [](const Request&, Response&) {
        throw std::runtime_error("handler failed");
    });

    Server server(router);
    server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(4);
    if (!server.startAsync()) {
        std::printf("server start failed: %s\n", server.lastError().c_str());
        return 1;
    }
    const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

    // ---- GET ----
    {
        Http::Client client(base);
        const Http::ClientResponse res = client.get("/hello");
        checkInt("GET status", res.status(), 200);
        checkBool("GET ok", res.ok(), true);
        checkStr("GET body", res.body(), "hi from nova");
        checkStr("GET content-type", res.header("Content-Type"), "text/plain; charset=utf-8");
    }

    // ---- GET with query + JSON response ----
    {
        Http::Client client(base);
        const Http::ClientResponse res = client.get("/users/42", {{"q", "hello world"}});
        checkInt("GET query status", res.status(), 200);
        const Json body = res.json();
        checkStr("GET query param", body["data"]["q"].asString(), "hello world");
        checkStr("GET route param", body["data"]["id"].asString(), "42");
    }

    // ---- POST JSON ----
    {
        Http::Client client(base);
        const Http::ClientResponse res = client.post("/echo", {{"name", "nova"}, {"n", 5}});
        checkInt("POST status", res.status(), 201);
        const Json body = res.json();
        checkStr("POST body name", body["data"]["name"].asString(), "nova");
        checkInt("POST body n", body["data"]["n"].toInt(), 5);
    }

    // ---- PUT / PATCH / DELETE ----
    {
        Http::Client client(base);
        checkStr("PUT body", client.put("/items/7", Json::object()).body(), "put 7");
        checkStr("PATCH body", client.patch("/items/7", Json::object()).body(), "patch 7");
        checkStr("DELETE body", client.del("/items/7").body(), "del 7");
    }

    // ---- token header ----
    {
        Http::Client client(base);
        client.withToken("tok-123");
        checkStr("bearer token sent", client.get("/auth").body(), "tok-123");
    }

    // ---- 404 ----
    {
        Http::Client client(base);
        const Http::ClientResponse res = client.get("/missing");
        checkInt("404 status", res.status(), 404);
        checkBool("404 failed()", res.failed(), true);
    }

    // ---- handler exception -> 500, client ko response milta hai ----
    {
        Http::Client client(base);
        const Http::ClientResponse res = client.get("/boom");
        checkInt("500 status", res.status(), 500);
    }

    // ---- connection refused -> transport error ----
    {
        Http::Client client("http://127.0.0.1:1");
        client.timeout(2).connectTimeout(2);
        const Http::ClientResponse res = client.get("/x");
        checkBool("transport error set", res.hasError(), true);
        checkInt("transport status 0", res.status(), 0);
        checkBool("transport failed()", res.failed(), true);
    }

    server.stop();
    server.wait();

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
