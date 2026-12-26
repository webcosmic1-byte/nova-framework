// ============================================================
//  nova::Http::Response self-check
// ============================================================

#include <nova/Http/Response.hpp>

#include <cstdio>
#include <string>

using namespace nova;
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

template <typename Fn>
void checkThrows(const char* name, Fn fn)
{
    ++gNum;
    bool threw = false;
    try {
        fn();
    } catch (const std::exception&) {
        threw = true;
    }
    if (threw) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s threw\n", gNum, name);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s did not throw\n", gNum, name);
    }
}

} // namespace

int main()
{
    std::printf("nova::Http::Response self-check\n");
    std::printf("================================\n\n");

    // ---- default ----
    {
        const Response r;
        checkInt("default status", r.status(), 200);
        checkStr("default statusText", r.statusText(), "OK");
        checkStr("default statusLine", r.statusLine(), "HTTP/1.1 200 OK");
        checkStr("default protocol", r.protocol(), "HTTP/1.1");
        checkBool("default hasBody", r.hasBody(), false);
        checkInt("default headerCount", static_cast<long long>(r.headerCount()), 0);
        checkBool("isOk", r.isOk(), true);
        checkBool("isSuccessful", r.isSuccessful(), true);
        checkBool("isError", r.isError(), false);
        checkInt("statusClass", r.statusClass(), 2);
    }

    // ---- factories ----
    checkInt("ok", Response::ok().status(), 200);
    checkInt("created", Response::created("x").status(), 201);
    checkStr("created body", Response::created("x").body(), "x");
    checkInt("accepted", Response::accepted().status(), 202);
    checkInt("noContent", Response::noContent().status(), 204);
    checkStr("noContent body empty", Response::noContent().body(), "");
    checkInt("empty(418)", Response::empty(418).status(), 418);
    checkInt("badRequest", Response::badRequest().status(), 400);
    checkStr("badRequest default msg", Response::badRequest().body(), "Bad Request");
    checkInt("unauthorized", Response::unauthorized().status(), 401);
    checkInt("forbidden", Response::forbidden().status(), 403);
    checkInt("notFound", Response::notFound().status(), 404);
    checkStr("notFound default msg", Response::notFound().body(), "Not Found");
    checkInt("methodNotAllowed", Response::methodNotAllowed().status(), 405);
    checkInt("conflict", Response::conflict().status(), 409);
    checkInt("unprocessable", Response::unprocessable().status(), 422);
    checkInt("tooManyRequests", Response::tooManyRequests().status(), 429);
    checkInt("serverError", Response::serverError().status(), 500);
    checkInt("notImplemented", Response::notImplemented().status(), 501);
    checkInt("badGateway", Response::badGateway().status(), 502);
    checkInt("serviceUnavailable", Response::serviceUnavailable().status(), 503);
    checkInt("gatewayTimeout", Response::gatewayTimeout().status(), 504);
    checkInt("error(418)", Response::error(418, "teapot").status(), 418);
    checkStr("error body", Response::error(418, "teapot").body(), "teapot");
    checkStr("error default body", Response::error(418).body(), "I'm a teapot");

    // ---- redirects ----
    {
        const Response r = Response::redirect("/login");
        checkInt("redirect status", r.status(), 302);
        checkStr("redirect location", r.location(), "/login");
        checkStr("redirect header", r.header("Location"), "/login");
        checkInt("movedPermanently", Response::movedPermanently("/a").status(), 301);
        checkInt("found", Response::found("/a").status(), 302);
        checkInt("seeOther", Response::seeOther("/a").status(), 303);
        checkInt("temporaryRedirect", Response::temporaryRedirect("/a").status(), 307);
        checkInt("permanentRedirect", Response::permanentRedirect("/a").status(), 308);
        checkInt("notModified", Response::notModified().status(), 304);
        checkInt("redirect custom code", Response::redirect("/x", 301).status(), 301);
    }

    // ---- content type factories ----
    {
        const Response h = Response::html("<h1>hi</h1>");
        checkStr("html content-type", h.contentType(), "text/html; charset=utf-8");
        checkStr("html body", h.body(), "<h1>hi</h1>");
        const Response t = Response::text("hello");
        checkStr("text content-type", t.contentType(), "text/plain; charset=utf-8");
        const Response j = Response::json(Json::object({{"ok", true}, {"n", 3}}));
        checkStr("json content-type", j.contentType(), "application/json; charset=utf-8");
        checkBool("json isJson", j.isJson(), true);
        checkBool("json round-trip", j.json()["ok"].toBool(), true);
        checkInt("json status", j.status(), 200);
        const Response je = Response::jsonError(400, "bad input");
        checkInt("jsonError status", je.status(), 400);
        checkStr("jsonError message", je.json()["error"].asString(), "bad input");
        checkInt("jsonError status field", je.json()["status"].toInt(), 400);
    }

    // ---- status helpers ----
    checkStr("statusText 404", Response::statusTextFor(404), "Not Found");
    checkStr("statusText 418", Response::statusTextFor(418), "I'm a teapot");
    checkStr("statusText 503", Response::statusTextFor(503), "Service Unavailable");
    checkStr("statusText unknown", Response::statusTextFor(499), "");
    checkBool("isValidStatus 100", Response::isValidStatus(100), true);
    checkBool("isValidStatus 599", Response::isValidStatus(599), true);
    checkBool("isValidStatus 99", Response::isValidStatus(99), false);
    checkBool("isValidStatus 600", Response::isValidStatus(600), false);
    checkThrows("ctor bad status", [] { Response r(99); (void)r; });
    checkThrows("setStatus bad", [] { Response r; r.setStatus(700); });
    checkBool("isInformational 101", Response(101).isInformational(), true);
    checkBool("isRedirection 302", Response(302).isRedirection(), true);
    checkBool("isClientError 404", Response(404).isClientError(), true);
    checkBool("isServerError 500", Response(500).isServerError(), true);
    checkBool("isError 500", Response(500).isError(), true);
    checkBool("isError 302", Response(302).isError(), false);
    checkInt("statusClass 404", Response(404).statusClass(), 4);
    checkStr("Status::NotFound", std::to_string(Http::Status::NotFound), "404");
    checkStr("Status::OK", std::to_string(Http::Status::OK), "200");

    // ---- headers ----
    {
        Response r;
        r.setHeader("X-A", "1").setHeader("x-a", "2");
        checkStr("setHeader replaces", r.header("X-A"), "2");
        checkInt("headerCount after replace", static_cast<long long>(r.headerCount()), 1);
        r.addHeader("X-A", "3");
        checkStr("addHeader appends", r.header("x-a"), "2, 3");
        checkBool("hasHeader case-insensitive", r.hasHeader("X-A"), true);
        r.removeHeader("X-A");
        checkBool("removeHeader", r.hasHeader("X-A"), false);
        r.setContentType("text/plain").setContentLength(5).setCacheControl("no-cache")
            .setEtag("\"abc\"").setServer("nova").setConnection("close").setAllow({"GET", "POST"})
            .setLocation("/x").setDateNow();
        checkStr("setContentType", r.contentType(), "text/plain");
        checkStr("setContentLength", r.header("Content-Length"), "5");
        checkStr("setCacheControl", r.cacheControl(), "no-cache");
        checkStr("setEtag", r.etag(), "\"abc\"");
        checkStr("setServer", r.header("Server"), "nova");
        checkStr("setConnection", r.header("Connection"), "close");
        checkStr("setAllow", r.header("Allow"), "GET, POST");
        checkStr("setLocation", r.location(), "/x");
        checkBool("setDateNow", r.hasHeader("Date"), true);
        checkStr("header default", r.header("X-Nope", "d"), "d");
        checkInt("headers() size", static_cast<long long>(r.headers().size()), 9);
        checkInt("headerNames size", static_cast<long long>(r.headerNames().size()), 9);
    }

    // ---- body ----
    {
        Response r;
        r.setBody("abc");
        r.appendBody("def");
        checkStr("appendBody", r.body(), "abcdef");
        checkInt("bodySize", static_cast<long long>(r.bodySize()), 6);
        checkBool("hasBody", r.hasBody(), true);
        r.clearBody();
        checkBool("clearBody", r.hasBody(), false);
        r.setText("hi");
        checkStr("setText content-type", r.contentType(), "text/plain; charset=utf-8");
        r.setHtml("<b>hi</b>");
        checkStr("setHtml content-type", r.contentType(), "text/html; charset=utf-8");
        r.setJson(Json::object({{"a", 1}}));
        checkBool("setJson isJson", r.isJson(), true);
        checkStr("setJson body", r.body(), "{\"a\":1}");
    }

    // ---- cookies ----
    {
        Response r;
        r.setCookie("session", "abc");
        checkBool("hasCookie", r.hasCookie("session"), true);
        checkInt("cookies size", static_cast<long long>(r.cookies().size()), 1);
        r.setCookie("session", "xyz");
        checkInt("setCookie replaces same name", static_cast<long long>(r.cookies().size()), 1);
        checkStr("cookie value replaced", r.cookies()[0].value(), "xyz");
        Cookie c("theme", "dark");
        c.setHttpOnly(true).setPath("/");
        r.setCookie(c);
        checkInt("cookies size 2", static_cast<long long>(r.cookies().size()), 2);
        checkStr("cookieHeaders[1]", r.cookieHeaders()[1], "theme=dark; Path=/; HttpOnly");
        r.removeCookie("theme");
        checkBool("removeCookie", r.hasCookie("theme"), true);
        checkStr("removeCookie is expired", r.cookies()[1].value(), "");
        checkBool("removeCookie maxAge 0", r.cookies()[1].maxAge() == 0, true);
        r.clearCookies();
        checkInt("clearCookies", static_cast<long long>(r.cookies().size()), 0);
    }

    // ---- toRaw ----
    {
        Response r = Response::text("hello");
        r.setCookie("a", "1");
        const std::string raw = r.toRaw();
        checkBool("toRaw starts with status line", raw.rfind("HTTP/1.1 200 OK\r\n", 0) == 0, true);
        checkBool("toRaw has content-type", raw.find("Content-Type: text/plain; charset=utf-8\r\n") != std::string::npos, true);
        checkBool("toRaw has Set-Cookie", raw.find("Set-Cookie: a=1\r\n") != std::string::npos, true);
        checkBool("toRaw ends with body", raw.size() >= 5 && raw.substr(raw.size() - 5) == "hello", true);
        checkBool("toRaw header/body separator", raw.find("\r\n\r\nhello") != std::string::npos, true);
        checkStr("toString == toRaw", r.toString(), raw);
        checkBool("protocol set", Response().setProtocol("HTTP/1.0").statusLine().rfind("HTTP/1.0 200 OK", 0) == 0, true);
    }

    // ---- comparison / clear ----
    {
        Response a = Response::ok("x");
        Response b = Response::ok("x");
        checkBool("== same", a == b, true);
        b.setBody("y");
        checkBool("!= different body", a != b, true);
        a.clear();
        checkStr("clear -> 200 empty", a.statusLine() + "|" + a.body(), "HTTP/1.1 200 OK|");
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
