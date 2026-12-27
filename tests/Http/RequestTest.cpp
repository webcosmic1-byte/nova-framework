// ============================================================
//  nova::Http::Request self-check
// ============================================================

#include <nova/Http/Request.hpp>

#include <cstdio>
#include <string>

using namespace nova;
using nova::Http::Request;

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
    std::printf("nova::Http::Request self-check\n");
    std::printf("===============================\n\n");

    // ---- create() ----
    {
        const Request r = Request::create("GET", "/user/42?page=2&sort=asc");
        checkStr("method", r.method(), "GET");
        checkStr("path", r.path(), "/user/42");
        checkStr("rawPath", r.rawPath(), "/user/42");
        checkStr("queryString", r.queryString(), "page=2&sort=asc");
        checkStr("uri", r.uri(), "/user/42?page=2&sort=asc");
        checkStr("queryParam page", r.queryParam("page"), "2");
        checkInt("queryInt page", r.queryInt("page"), 2);
        checkStr("queryParam missing default", r.queryParam("nope", "x"), "x");
        checkBool("hasQuery page", r.hasQuery("page"), true);
        checkBool("hasQuery nope", r.hasQuery("nope"), false);
        checkInt("queryCount", static_cast<long long>(r.queryCount()), 2);
        checkBool("isGet", r.isGet(), true);
        checkBool("isPost", r.isPost(), false);
        checkBool("isMethod get lower", r.isMethod("get"), true);
        checkStr("protocol default", r.protocol(), "HTTP/1.1");
        checkBool("isSecure default", r.isSecure(), false);
        checkStr("scheme", r.scheme(), "http");
        checkInt("port default http", r.port(), 80);
        checkStr("baseUrl no host", r.baseUrl(), "http://");
    }

    // ---- query helpers ----
    {
        Request r = Request::create("GET", "/search?q=hello+world&flag=true&n=3.5");
        checkStr("query '+' -> space", r.queryParam("q"), "hello world");
        checkBool("queryBool true", r.queryBool("flag"), true);
        checkBool("queryBool missing default", r.queryBool("nope", true), true);
        checkBool("queryDouble", r.queryDouble("n") == 3.5, true);
        checkInt("queryInt bad value -> default", r.queryInt("q", -1), -1);
        r.setQueryParam("page", "3");
        // Naya behaviour: original order/encoding preserve hoti hai, sirf naya
        // param end me add hota hai (pehle map se poora rebuild hota tha).
        checkStr("setQueryParam -> queryString", r.queryString(), "q=hello+world&flag=true&n=3.5&page=3");
        r.removeQueryParam("page");
        checkBool("removeQueryParam", r.hasQuery("page"), false);
    }

    // ---- url encode / decode ----
    checkStr("urlEncode space", Request::urlEncode("a b"), "a%20b");
    checkStr("urlEncode symbols", Request::urlEncode("a+b&c=d"), "a%2Bb%26c%3Dd");
    checkStr("urlEncode unreserved", Request::urlEncode("A-z_0.9~"), "A-z_0.9~");
    checkStr("urlDecode %20", Request::urlDecode("a%20b"), "a b");
    checkStr("urlDecode +", Request::urlDecode("a+b"), "a b");
    checkStr("urlDecode bad %", Request::urlDecode("a%2"), "a%2");
    checkStr("urlDecode %zz", Request::urlDecode("%zz"), "%zz");
    {
        const auto parsed = Request::parseQueryString("a=1&b=hello%20world&c");
        checkStr("parseQueryString a", parsed.at("a"), "1");
        checkStr("parseQueryString b", parsed.at("b"), "hello world");
        checkStr("parseQueryString c (no =)", parsed.at("c"), "");
        checkStr("buildQueryString", Request::buildQueryString({{"a", "1"}, {"b", "x y"}}), "a=1&b=x%20y");
    }

    // ---- parse raw ----
    {
        const std::string raw =
            "POST /api/users?active=1 HTTP/1.1\r\n"
            "Host: example.com:8080\r\n"
            "Content-Type: application/json\r\n"
            "Content-Length: 23\r\n"
            "Cookie: session=abc123; theme=dark\r\n"
            "User-Agent: nova-test/1.0\r\n"
            "Accept: application/json\r\n"
            "\r\n"
            "{\"name\":\"nova\",\"age\":3}";
        const Request r = Request::parse(raw);
        checkStr("parse method", r.method(), "POST");
        checkStr("parse path", r.path(), "/api/users");
        checkStr("parse query", r.queryParam("active"), "1");
        checkStr("parse protocol", r.protocol(), "HTTP/1.1");
        checkStr("parse Host", r.header("Host"), "example.com:8080");
        checkStr("parse hostName", r.hostName(), "example.com");
        checkInt("parse port", r.port(), 8080);
        checkStr("parse url", r.url(), "http://example.com:8080/api/users?active=1");
        checkStr("parse contentType", r.contentType(), "application/json");
        checkInt("parse contentLength", static_cast<long long>(r.contentLength()), 23);
        checkStr("parse userAgent", r.userAgent(), "nova-test/1.0");
        checkStr("parse accept", r.accept(), "application/json");
        checkBool("parse isPost", r.isPost(), true);
        checkBool("parse isJson", r.isJson(), true);
        checkBool("parse wantsJson", r.wantsJson(), true);
        checkBool("parse hasBody", r.hasBody(), true);
        checkInt("parse bodySize", static_cast<long long>(r.bodySize()), 23);
        checkBool("parse hasCookie", r.hasCookie("session"), true);
        checkStr("parse cookie value", r.cookie("session"), "abc123");
        checkStr("parse cookie theme", r.cookie("theme"), "dark");
        checkInt("parse cookie count", static_cast<long long>(r.cookies().size()), 2);
        checkInt("parse headerCount", static_cast<long long>(r.headerCount()), 6);
        checkBool("parse hasHeader case-insensitive", r.hasHeader("content-type"), true);
        checkStr("parse header case-insensitive", r.header("CONTENT-TYPE"), "application/json");
        checkInt("parse headerInt", r.headerInt("Content-Length"), 23);
        checkStr("parse headerInt missing", std::to_string(r.headerInt("X-Nope", -5)), "-5");
        checkInt("parse queryCount", static_cast<long long>(r.queryCount()), 1);
        const Json body = r.json();
        checkStr("parse json name", body["name"].asString(), "nova");
        checkInt("parse json age", body["age"].toInt(), 3);
        checkStr("parse segments count", std::to_string(r.segmentCount()), "2");
        checkStr("parse segment 0", r.segment(0), "api");
        checkStr("parse segment 1", r.segment(1), "users");
        checkStr("parse segment missing", r.segment(9, "none"), "none");
        checkStr("parse toString", r.toString(), "POST /api/users?active=1 HTTP/1.1");
    }

    // ---- toRaw round-trip ----
    {
        const Request original = Request::create("PUT", "/things/7?x=1");
        Request r = original;
        r.setHeader("Host", "example.com");
        r.setHeader("Content-Type", "text/plain");
        r.setBody("hello");
        const Request parsed = Request::parse(r.toRaw());
        checkStr("toRaw round-trip method", parsed.method(), "PUT");
        checkStr("toRaw round-trip path", parsed.path(), "/things/7");
        checkStr("toRaw round-trip query", parsed.queryParam("x"), "1");
        checkStr("toRaw round-trip body", parsed.body(), "hello");
        checkStr("toRaw round-trip header", parsed.header("Host"), "example.com");
    }

    // ---- parse errors ----
    checkBool("isValid good", Request::isValid("GET / HTTP/1.1\r\nHost: x\r\n\r\n"), true);
    checkBool("isValid empty", Request::isValid(""), false);
    checkBool("isValid no protocol", Request::isValid("GET / something\r\n\r\n"), false);
    checkBool("isValid bad header", Request::isValid("GET / HTTP/1.1\r\nNoColonHere\r\n\r\n"), false);
    checkThrows("parse empty throws", [] { (void)Request::parse(""); });
    checkThrows("parse bad line throws", [] { (void)Request::parse("GARBAGE"); });
    {
        Request out;
        checkBool("tryParse bad -> false", Request::tryParse("nope", out), false);
        checkBool("tryParse good -> true", Request::tryParse("GET / HTTP/1.1\r\n\r\n", out), true);
    }

    // ---- LF-only raw text ----
    {
        const Request r = Request::parse("GET /a/b HTTP/1.1\nHost: h\n\n");
        checkStr("LF-only path", r.path(), "/a/b");
        checkStr("LF-only host", r.header("Host"), "h");
        checkInt("LF-only segments", static_cast<long long>(r.segmentCount()), 2);
    }

    // ---- absolute-form target ----
    {
        const Request r = Request::parse("GET http://example.com/hello?x=1 HTTP/1.1\r\nHost: example.com\r\n\r\n");
        checkStr("absolute target path", r.path(), "/hello");
        checkStr("absolute target query", r.queryParam("x"), "1");
    }

    // ---- headers ----
    {
        Request r;
        r.setHeader("X-A", "1");
        r.setHeader("x-a", "2");
        checkStr("setHeader replaces (case-insensitive)", r.header("X-A"), "2");
        checkInt("headerCount after replace", static_cast<long long>(r.headerCount()), 1);
        r.addHeader("X-A", "3");
        checkStr("addHeader appends", r.header("x-a"), "2, 3");
        r.removeHeader("X-A");
        checkBool("removeHeader", r.hasHeader("X-A"), false);
        r.setHeader("Host", "a.b:9090");
        checkInt("port from host", r.port(), 9090);
        r.setSecure(true);
        checkStr("scheme https", r.scheme(), "https");
        r.removeHeader("Host");
        checkInt("port default https", r.port(), 443);
        checkStr("url default port", r.url(), "https:///");
    }

    // ---- auth ----
    {
        Request r;
        r.setHeader("Authorization", "Bearer abc.def.ghi");
        checkBool("hasAuthorization", r.hasAuthorization(), true);
        checkStr("bearerToken", r.bearerToken(), "abc.def.ghi");

        Request b;
        b.setHeader("Authorization", "Basic dXNlcjpwYXNz");
        std::string user;
        std::string pass;
        checkBool("basicAuth ok", b.basicAuth(user, pass), true);
        checkStr("basicAuth user", user, "user");
        checkStr("basicAuth pass", pass, "pass");
        checkBool("basicAuth on bearer fails", r.basicAuth(user, pass), false);
        checkStr("bearerToken missing", Request().bearerToken(), "");
    }

    // ---- form body ----
    {
        Request r = Request::create("POST", "/login");
        r.setHeader("Content-Type", "application/x-www-form-urlencoded");
        r.setBody("user=raj&pass=hello+world");
        checkBool("isForm", r.isForm(), true);
        checkBool("isJson false", r.isJson(), false);
        checkStr("formParam user", r.formParam("user"), "raj");
        checkStr("formParam pass", r.formParam("pass"), "hello world");
        checkInt("form size", static_cast<long long>(r.form().size()), 2);
    }

    // ---- cookies set/remove ----
    {
        Request r;
        r.setCookie("a", "1");
        checkBool("setCookie", r.hasCookie("a"), true);
        checkStr("cookie default", r.cookie("nope", "d"), "d");
        r.removeCookie("a");
        checkBool("removeCookie", r.hasCookie("a"), false);
    }

    // ---- params / attributes / client ----
    {
        Request r;
        r.setParam("id", "42");
        checkBool("hasParam", r.hasParam("id"), true);
        checkStr("param", r.param("id"), "42");
        checkInt("paramInt", r.paramInt("id"), 42);
        checkStr("param default", r.param("nope", "x"), "x");
        r.setParams({{"a", "1"}, {"b", "2"}});
        checkInt("setParams", static_cast<long long>(r.params().size()), 2);
        r.setAttribute("user", "raj");
        checkBool("hasAttribute", r.hasAttribute("user"), true);
        checkStr("attribute", r.attribute("user"), "raj");
        r.removeAttribute("user");
        checkBool("removeAttribute", r.hasAttribute("user"), false);
        r.setRemoteAddress("10.0.0.1").setRemotePort(5555);
        checkStr("remoteAddress", r.remoteAddress(), "10.0.0.1");
        checkInt("remotePort", r.remotePort(), 5555);
    }

    // ---- misc ----
    {
        Request r = Request::create("GET", "/");
        r.setHeader("X-Requested-With", "XMLHttpRequest");
        checkBool("isAjax", r.isAjax(), true);
        r.setHeader("Accept", "text/html,application/xhtml+xml");
        checkBool("accepts html", r.accepts("text/html"), true);
        checkBool("accepts json false", r.accepts("application/json"), false);
        checkBool("wantsJson false", r.wantsJson(), false);
        checkBool("isOptions false", r.isOptions(), false);
        r.setMethod("OPTIONS");
        checkBool("isOptions", r.isOptions(), true);
        r.setPath("/");
        checkInt("root segments", static_cast<long long>(r.segmentCount()), 0);
        r.clear();
        checkStr("clear -> GET /", r.method() + " " + r.path(), "GET /");
    }
    {
        Request a = Request::create("GET", "/x?a=1");
        Request b = Request::create("GET", "/x?a=1");
        checkBool("== same", a == b, true);
        b.setMethod("POST");
        checkBool("!= different", a != b, true);
        checkBool("isPut", Request::create("PUT", "/").isPut(), true);
        checkBool("isPatch", Request::create("PATCH", "/").isPatch(), true);
        checkBool("isDelete", Request::create("DELETE", "/").isDelete(), true);
        checkBool("isHead", Request::create("HEAD", "/").isHead(), true);
        checkBool("isPost", Request::create("POST", "/").isPost(), true);
        checkBool("isGet", Request::create("GET", "/").isGet(), true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
