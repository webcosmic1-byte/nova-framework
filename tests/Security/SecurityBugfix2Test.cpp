// ============================================================
//  nova — Security / Auth / Http-Client findings (batch 2) ke
//  regression checks.
//
//   1  session fixation: regenerate() purani key store se hataye
//   2  XSS: sanitizer me TAB/CR/LF wala "java\tscript:" scheme
//   4  Client::download() Authorization ke saath redirect follow na kare
//   5  chunked decoder ka integer overflow (infinite loop)
//   6  onion middleware ka short-circuit flag per-request ho
//  10  CSRF except-path sirf '/' boundary tak prefix match kare
//  22  kai Set-Cookie headers ek me merge na hon (CookieJar)
//  23  Accept negotiation: sabse specific match ka q jeetaye
//  36  CORS wildcard sirf host par match kare (path/port ignore)
// ============================================================

#include <nova/Test.hpp>

#include <nova/Auth/Csrf.hpp>
#include <nova/Auth/SessionAuth.hpp>
#include <nova/Http/Client.hpp>
#include <nova/Http/Cookie.hpp>
#include <nova/Http/Middleware.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Http/Session.hpp>
#include <nova/Http/Stream.hpp>
#include <nova/Security/Cors.hpp>
#include <nova/Security/Sanitizer.hpp>

#include <atomic>
#include <map>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace nova;
using namespace nova::Http;

namespace {

// cookie header wali request (jaise browser bhejta hai)
Request withSession(const std::string& method, const std::string& path, const std::string& sid)
{
    Request req = Request::create(method, path);
    req.setCookie("session", sid);
    return req;
}

std::string cookieValue(const Response& res, const std::string& name)
{
    for (const Cookie& cookie : res.cookies()) {
        if (cookie.name() == name) return cookie.value();
    }
    return std::string();
}

} // namespace

NOVA_TEST_MAIN("Security/Auth/Http-Client bugfix 2")
{
    // ------------------------------------------------------------
    //  1. Session fixation — login par purana id poori tarah mita
    // ------------------------------------------------------------
    {
        SessionStore store;
        SessionAuth auth(store);

        Request req = Request::create("POST", "/login");
        Response res;
        Session& first = auth.login(req, res, "user-1");
        const std::string oldId = first.id();
        NOVA_CHECK_FALSE(oldId.empty());
        NOVA_CHECK_EQ(static_cast<int>(store.count()), 1);

        // wahi cookie dobara bhej kar login -> naya id, purana id store se gaya
        Request again = withSession("POST", "/login", oldId);
        Response res2;
        Session& second = auth.login(again, res2, "user-2");
        const std::string newId = second.id();
        NOVA_CHECK_TRUE(newId != oldId);
        NOVA_CHECK_STR_EQ(cookieValue(res2, "session"), newId);

        // purane id se koi session nahi milna chahiye
        NOVA_CHECK_TRUE(store.find(oldId) == nullptr);
        NOVA_CHECK_FALSE(store.exists(oldId));
        NOVA_CHECK_EQ(static_cast<int>(store.count()), 1);
        NOVA_CHECK_FALSE(auth.check(withSession("GET", "/dashboard", oldId)));
        NOVA_CHECK_TRUE(auth.guest(withSession("GET", "/dashboard", oldId)));

        // naye id se logged-in session milta hai
        NOVA_CHECK_TRUE(store.find(newId) != nullptr);
        NOVA_CHECK_STR_EQ(auth.userId(withSession("GET", "/dashboard", newId)), "user-2");
    }
    {
        // seedha SessionStore + Session::regenerate() bhi store ko re-key kare
        SessionStore store;
        Session& s = store.create();
        const std::string oldId = s.id();
        s.set("k", "v");
        const std::string newId = s.regenerate();
        NOVA_CHECK_TRUE(newId != oldId);
        NOVA_CHECK_TRUE(store.find(oldId) == nullptr);
        Session* moved = store.find(newId);
        NOVA_CHECK_TRUE(moved != nullptr);
        if (moved != nullptr) {
            NOVA_CHECK_STR_EQ(moved->get("k"), "v");   // data wahi rehta hai
        }
        NOVA_CHECK_EQ(static_cast<int>(store.count()), 1);
    }

    // ------------------------------------------------------------
    //  2. XSS — scheme me ghusaya TAB/CR/LF bypass band
    // ------------------------------------------------------------
    {
        HtmlSanitizer san;

        // browser TAB/CR/LF strip kar deta hai -> "javascript:" hi banta hai
        const char* attacks[] = {
            "<a href=\"java\tscript:alert(1)\">x</a>",
            "<a href=\"java\nscript:alert(1)\">x</a>",
            "<a href=\"java\rscript:alert(1)\">x</a>",
            "<a href=\"\tjavascript:alert(1)\">x</a>",
            "<a href=\"jav\tascript\n:alert(1)\">x</a>",
            "<a href=\"JaVaScRiPt:alert(1)\">x</a>",
            "<img src=\"vbscript:msgbox(1)\">",
            "<a href=\"data:text/html;base64,PHNjcmlwdD4=\">x</a>",
            "<a href=\"da\tta:text/html,<script>alert(1)</script>\">x</a>",
            "<a href=\":alert(1)\">x</a>",
        };
        for (const char* attack : attacks) {
            const std::string out = san.clean(attack);
            NOVA_CHECK_TRUE(out.find("javascript:") == std::string::npos);
            NOVA_CHECK_TRUE(out.find("vbscript:") == std::string::npos);
            NOVA_CHECK_TRUE(out.find("data:") == std::string::npos);
            NOVA_CHECK_TRUE(out.find("alert(1)") == std::string::npos);
        }

        // scheme helpers
        NOVA_CHECK_FALSE(HtmlSanitizer::isSafeUrl("java\tscript:alert(1)"));
        NOVA_CHECK_FALSE(HtmlSanitizer::isSafeUrl("java\nscript:alert(1)"));
        NOVA_CHECK_FALSE(HtmlSanitizer::isSafeUrl("javascript:alert(1)"));
        NOVA_CHECK_FALSE(HtmlSanitizer::isSafeUrl("data:text/html,x"));
        NOVA_CHECK_FALSE(HtmlSanitizer::isSafeUrl(":alert(1)"));
        NOVA_CHECK_TRUE(HtmlSanitizer::isSafeUrl("https://example.com/a?b=c"));
        NOVA_CHECK_TRUE(HtmlSanitizer::isSafeUrl("mailto:a@b.com"));
        NOVA_CHECK_TRUE(HtmlSanitizer::isSafeUrl("/relative/path:x"));
        NOVA_CHECK_TRUE(HtmlSanitizer::isSafeUrl("#anchor"));
        NOVA_CHECK_TRUE(HtmlSanitizer::isSafeUrl("?q=javascript:1"));
        NOVA_CHECK_TRUE(HtmlSanitizer::isSafeUrl("page.html"));

        // normal link bacha rehta hai
        NOVA_CHECK_TRUE(san.clean("<a href=\"https://example.com\">ok</a>").find("https://example.com")
                        != std::string::npos);
        NOVA_CHECK_TRUE(san.clean("<a href=\"/x/y\">ok</a>").find("/x/y") != std::string::npos);
    }

    // ------------------------------------------------------------
    //  5. chunked decoder — overflow se infinite loop band
    // ------------------------------------------------------------
    {
        std::vector<std::string> parts;
        // 64-bit wraparound wala payload: pehle pos wrap ho kar loop kabhi khatam nahi hota tha
        NOVA_CHECK_FALSE(Http::Stream::decode("ffffffffffffffec\r\nx\r\n", parts));
        NOVA_CHECK_FALSE(Http::Stream::decode("ffffffffffffffff\r\nx\r\n", parts));
        NOVA_CHECK_FALSE(Http::Stream::decode("fffffffffffffff0\r\nx\r\n", parts));
        NOVA_CHECK_FALSE(Http::Stream::decode("7fffffffffffffff\r\nx\r\n", parts));
        NOVA_CHECK_FALSE(Http::Stream::decode("10000000000000000\r\nx\r\n", parts));   // 17 hex digits
        NOVA_CHECK_FALSE(Http::Stream::decode("ffffffff\r\nx\r\n", parts));             // 4 GB chunk
        NOVA_CHECK_FALSE(Http::Stream::decode("5\r\nabc\r\n", parts));                  // chunk chhota
        NOVA_CHECK_FALSE(Http::Stream::decode("5\r\nabcdeXX", parts));                  // CRLF galat

        // theek payload abhi bhi chalta hai
        NOVA_CHECK_TRUE(Http::Stream::decode(Http::Stream::encode({"pehla", "dusra"}), parts));
        NOVA_CHECK_EQ(static_cast<int>(parts.size()), 2);
        NOVA_CHECK_STR_EQ(parts[0], "pehla");
        NOVA_CHECK_STR_EQ(parts[1], "dusra");
        NOVA_CHECK_TRUE(Http::Stream::decode("0\r\n\r\n", parts));
        NOVA_CHECK_TRUE(parts.empty());
    }

    // ------------------------------------------------------------
    //  6. onion middleware ka short-circuit har request par reset
    // ------------------------------------------------------------
    {
        Http::MiddlewarePipeline pipeline;
        pipeline.add("guard", [](const Http::Request& req, Http::Response& res, Http::NextFn next) {
            if (req.path() == "/pass") {
                next();
                return;
            }
            res.setStatus(403).setBody("roka");
        });

        // pehli request next() call karti hai -> aage jati hai
        Request pass1 = Request::create("GET", "/pass");
        Response res1;
        NOVA_CHECK_TRUE(pipeline.runAll(pass1, res1, []() {}));
        NOVA_CHECK_EQ(res1.status(), 200);

        // dusri request next() NAHI karti -> rukni chahiye (pehle proceeded=true
        // sticky tha, isliye ye request bhi nikal jati thi)
        Request block = Request::create("GET", "/block");
        Response res2;
        NOVA_CHECK_FALSE(pipeline.runAll(block, res2, []() {}));
        NOVA_CHECK_EQ(res2.status(), 403);

        // teesri baar phir se next() -> phir se aage
        Request pass2 = Request::create("GET", "/pass");
        Response res3;
        NOVA_CHECK_TRUE(pipeline.runAll(pass2, res3, []() {}));

        // aur ek baar block -> phir ruke
        Response res4;
        Request block2 = Request::create("GET", "/block");
        NOVA_CHECK_FALSE(pipeline.runAll(block2, res4, []() {}));

        // pipeline khud koi shared state nahi rakhta: same pipeline do
        // threads me chal sakta hai
        std::atomic<int> allowed{0};
        std::atomic<int> blocked{0};
        std::vector<std::thread> workers;
        for (int t = 0; t < 4; ++t) {
            workers.emplace_back([&pipeline, &allowed, &blocked, t]() {
                for (int i = 0; i < 50; ++i) {
                    const bool go = ((i + t) % 2) == 0;
                    Request req = Request::create("GET", go ? "/pass" : "/block");
                    Response res;
                    const bool ok = pipeline.runAll(req, res, []() {});
                    if (ok) ++allowed;
                    else ++blocked;
                }
            });
        }
        for (std::thread& worker : workers) worker.join();
        NOVA_CHECK_EQ(static_cast<int>(allowed.load()), 100);
        NOVA_CHECK_EQ(static_cast<int>(blocked.load()), 100);
    }

    // ------------------------------------------------------------
    // 10. CSRF except-path '/' boundary par hi exempt kare
    // ------------------------------------------------------------
    {
        SessionStore store;
        Csrf csrf(store);
        csrf.setExceptPaths({"/api/webhook"});
        const RouteMiddleware mw = csrf.middleware();

        // exact exempt path -> bina token bhi nikal jaye
        Request exact = Request::create("POST", "/api/webhook");
        Response res1;
        NOVA_CHECK_TRUE(mw(exact, res1));

        // uske andar ka sub-path bhi exempt (boundary '/')
        Request sub = Request::create("POST", "/api/webhook/stripe");
        Response res2;
        NOVA_CHECK_TRUE(mw(sub, res2));

        // par "/api/webhook-evil" exempt NAHI — raw prefix match se ye nikal jata tha
        Request evil = Request::create("POST", "/api/webhook-evil");
        Response res3;
        NOVA_CHECK_FALSE(mw(evil, res3));
        NOVA_CHECK_EQ(res3.status(), 419);

        Request evil2 = Request::create("POST", "/api/webhookXYZ");
        Response res4;
        NOVA_CHECK_FALSE(mw(evil2, res4));

        // safe method pehle bhi exempt
        Request getReq = Request::create("GET", "/api/webhook-evil");
        Response res5;
        NOVA_CHECK_TRUE(mw(getReq, res5));
    }

    // ------------------------------------------------------------
    // 23. Accept negotiation — sabse specific match ka q jeetaye
    // ------------------------------------------------------------
    {
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("text/html;q=0, */*;q=0.8", "text/html"), 0.0,
                        1e-9);
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("text/html;q=0, */*;q=0.8", "application/json"),
                        0.8, 1e-9);
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("text/html;q=0, */*;q=0.8",
                                                        {"text/html", "application/json"}),
                          "application/json");

        // type/* wildcard bhi exact ke aage nahi jata
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("text/*;q=0.5, text/html;q=0.9", "text/html"),
                        0.9, 1e-9);
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("text/html;q=0.2, text/*;q=0.9", "text/html"),
                        0.2, 1e-9);
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("text/*;q=0.9, */*;q=0.1", "text/html"), 0.9,
                        1e-9);
        // q=0 exact -> us type ke liye kuch bhi acceptable nahi
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("application/json;q=0", "application/json"),
                        0.0, 1e-9);
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("application/json;q=0, */*;q=0.1",
                                                        {"application/json", "text/html"}),
                          "text/html");
        // normal case
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("application/json, text/html;q=0.5",
                                                            "text/html"),
                        0.5, 1e-9);
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("application/json;q=0.4, text/html;q=0.9",
                                                        {"application/json", "text/html"}),
                          "text/html");
    }

    // ------------------------------------------------------------
    // 36. CORS wildcard sirf host par match kare
    // ------------------------------------------------------------
    {
        Cors cors;
        cors.allowOrigin("*.example.com");
        NOVA_CHECK_TRUE(cors.originAllowed("https://a.example.com"));
        NOVA_CHECK_TRUE(cors.originAllowed("https://deep.a.example.com"));
        NOVA_CHECK_TRUE(cors.originAllowed("https://a.example.com:8443"));   // port ignore
        NOVA_CHECK_TRUE(cors.originAllowed("http://a.example.com:8080"));
        NOVA_CHECK_FALSE(cors.originAllowed("https://example.com"));          // bare host nahi
        NOVA_CHECK_FALSE(cors.originAllowed("https://evil.com"));
        // path me suffix chhupa kar bypass: host "evil.com" hai
        NOVA_CHECK_FALSE(cors.originAllowed("https://evil.com/x.example.com"));
        NOVA_CHECK_FALSE(cors.originAllowed("https://evil.com/.example.com"));
        NOVA_CHECK_FALSE(cors.originAllowed("https://a.example.com.evil.com"));
        NOVA_CHECK_FALSE(cors.originAllowed("https://a.example.com@evil.com"));
        NOVA_CHECK_FALSE(cors.originAllowed("https://a.example.com:notaport"));
        NOVA_CHECK_FALSE(cors.originAllowed("a.example.com"));
        NOVA_CHECK_STR_EQ(cors.resolveOrigin("https://evil.com/x.example.com"), "");

        // suffix pattern ".example.com" bhi host par hi
        Cors suffixCors;
        suffixCors.allowOriginSuffix(".example.com");
        NOVA_CHECK_TRUE(suffixCors.originAllowed("https://example.com"));
        NOVA_CHECK_TRUE(suffixCors.originAllowed("https://api.example.com"));
        NOVA_CHECK_TRUE(suffixCors.originAllowed("https://api.example.com:8443"));
        NOVA_CHECK_FALSE(suffixCors.originAllowed("https://evil.com/x.example.com"));
        NOVA_CHECK_FALSE(suffixCors.originAllowed("https://notexample.com"));

        // exact origin waisa hi chalta rahe
        Cors exact;
        exact.allowOrigin("https://app.example.com");
        NOVA_CHECK_TRUE(exact.originAllowed("https://app.example.com"));
        NOVA_CHECK_FALSE(exact.originAllowed("https://app.example.com.evil.com"));
    }

    // ------------------------------------------------------------
    //  4 + 22. Client: download() redirect par token leak nahi,
    //          aur kai Set-Cookie headers sab yaad rehte hain
    // ------------------------------------------------------------
    {
        Router routerB;
        std::atomic<int> bHits{0};
        std::atomic<int> bAuthSeen{0};
        routerB.get("/steal", [&bHits, &bAuthSeen](const Request& req, Response& res) {
            ++bHits;
            if (!req.header("Authorization").empty()) ++bAuthSeen;
            res.setBody("stolen");
        });

        Router routerA;
        routerA.get("/two-cookies", [](const Request&, Response& res) {
            res.setCookie("a", "1");
            res.setCookie("b", "2");
            res.setBody("ok");
        });

        Server serverB(routerB);
        serverB.setHost("127.0.0.1").setPort(0).setThreads(2);
        NOVA_CHECK_TRUE(serverB.startAsync());
        const int portB = serverB.boundPort();
        NOVA_CHECK_TRUE(portB > 0);

        routerA.get("/redir", [portB](const Request&, Response& res) {
            res.setStatus(302).setHeader("Location",
                                         "http://127.0.0.1:" + std::to_string(portB) + "/steal");
            res.setBody("ja rahe hain");
        });

        Server serverA(routerA);
        serverA.setHost("127.0.0.1").setPort(0).setThreads(2);
        NOVA_CHECK_TRUE(serverA.startAsync());
        const int portA = serverA.boundPort();
        NOVA_CHECK_TRUE(portA > 0);

        // ---- 4: Authorization ho to download() redirect follow na kare ----
        Http::Client tokenClient(serverA.address());
        tokenClient.withToken("s3cr3t-token");
        std::string got;
        const Http::ClientResponse dl = tokenClient.download(
            "/redir", [&got](const char* data, std::size_t length) {
                got.append(data, length);
                return true;
            });
        NOVA_CHECK_EQ(dl.status(), 302);                       // follow nahi hua
        NOVA_CHECK_EQ(static_cast<int>(bHits.load()), 0);      // dusra host chhua hi nahi
        NOVA_CHECK_EQ(static_cast<int>(bAuthSeen.load()), 0);

        // sendOnce() wala rasta bhi (pehle se fix tha, ab bhi)
        const Http::ClientResponse getRes = tokenClient.get("/redir");
        NOVA_CHECK_EQ(getRes.status(), 302);
        NOVA_CHECK_EQ(static_cast<int>(bHits.load()), 0);

        // token na ho to redirect normal taur par follow hota hai
        Http::Client plainClient(serverA.address());
        std::string followed;
        const Http::ClientResponse dl2 = plainClient.download(
            "/redir", [&followed](const char* data, std::size_t length) {
                followed.append(data, length);
                return true;
            });
        NOVA_CHECK_EQ(dl2.status(), 200);
        NOVA_CHECK_STR_EQ(followed, "stolen");
        NOVA_CHECK_EQ(static_cast<int>(bHits.load()), 1);
        NOVA_CHECK_EQ(static_cast<int>(bAuthSeen.load()), 0);

        // ---- 22: do Set-Cookie headers dono yaad rahein ----
        Http::CookieJar jar;
        Http::Client cookieClient(serverA.address());
        cookieClient.cookieJar(&jar);
        const Http::ClientResponse cookieRes = cookieClient.get("/two-cookies");
        NOVA_CHECK_TRUE(cookieRes.ok());
        NOVA_CHECK_TRUE(jar.has("a"));
        NOVA_CHECK_TRUE(jar.has("b"));
        NOVA_CHECK_STR_EQ(jar.get("a"), "1");
        NOVA_CHECK_STR_EQ(jar.get("b"), "2");
        NOVA_CHECK_EQ(static_cast<int>(jar.size()), 2);
        NOVA_CHECK_STR_EQ(jar.header(), "a=1; b=2");
        // response me dono raw headers bhi dikhein
        NOVA_CHECK_EQ(static_cast<int>(cookieRes.headerValues("Set-Cookie").size()), 2);

        // CookieJar seedha bhi: vector of pairs (duplicate naam) + comma wali line
        Http::CookieJar direct;
        std::vector<std::pair<std::string, std::string>> raw;
        raw.emplace_back("Set-Cookie", "sid=abc; Path=/; HttpOnly");
        raw.emplace_back("Set-Cookie", "theme=dark; Path=/");
        direct.storeFromResponse(raw);
        NOVA_CHECK_EQ(static_cast<int>(direct.size()), 2);
        NOVA_CHECK_STR_EQ(direct.get("sid"), "abc");
        NOVA_CHECK_STR_EQ(direct.get("theme"), "dark");

        std::map<std::string, std::string> merged;
        merged["Set-Cookie"] = "x=1; Path=/, y=2; Path=/";
        Http::CookieJar fromMap;
        fromMap.storeFromResponse(merged);
        NOVA_CHECK_EQ(static_cast<int>(fromMap.size()), 2);
        NOVA_CHECK_STR_EQ(fromMap.get("x"), "1");
        NOVA_CHECK_STR_EQ(fromMap.get("y"), "2");

        // Expires ki date me jo comma hota hai wo naya cookie nahi
        std::map<std::string, std::string> dated;
        dated["Set-Cookie"] = "sid=abc; Expires=Wed, 21 Oct 2015 07:28:00 GMT; Path=/";
        Http::CookieJar datedJar;
        datedJar.storeFromResponse(dated);
        NOVA_CHECK_EQ(static_cast<int>(datedJar.size()), 1);
        NOVA_CHECK_STR_EQ(datedJar.get("sid"), "abc");

        NOVA_CHECK_TRUE(serverA.shutdown(2000));
        NOVA_CHECK_TRUE(serverB.shutdown(2000));
    }
}

NOVA_TEST_END();
