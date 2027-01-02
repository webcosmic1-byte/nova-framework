// ============================================================
//  nova::Dusk::WebDriver self-check (fake WebDriver server)
//
//  Poora test OFFLINE hai: 127.0.0.1 par ek nakli (fake) W3C WebDriver
//  server chalta hai (nova::Server + Router, port 0 = OS koi khali port
//  dega). Wo har request ko record karta hai aur canned JSON jawab deta
//  hai — isliye hum exactly check kar sakte hain ki client ne kaun sa
//  method, kaun sa path aur kya body bheji.
//
//  Koi asli chromedriver/geckodriver nahi chahiye, koi network nahi,
//  koi time-dependent check nahi.
// ============================================================

#include <nova/Dusk.hpp>

#include <nova/Encoding/Base64.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>

#include <functional>
#include <mutex>
#include <string>
#include <vector>

using nova::Dusk::DuskError;
using nova::Dusk::Element;
using nova::Dusk::Selector;
using nova::Dusk::WebDriver;
using nova::Http::Request;
using nova::Http::Response;
using nova::Router;
using nova::Server;
using nova::Json;

namespace {

const char* const kElementKey = "element-6066-11e4-a52e-4f735466cecf";
const char* const kSession = "sess-1";

// ek request jo fake server ne dekhi
struct Recorded {
    std::string method;
    std::string path;
    std::string body;
};

// ============================================================
//  Fake WebDriver server
// ============================================================
struct FakeDriver {
    std::mutex mutex;
    std::vector<Recorded> requests;
    Router router;
    Server server;

    FakeDriver() : server(router) {}

    // ---- records ----
    std::size_t count()
    {
        std::lock_guard<std::mutex> lock(mutex);
        return requests.size();
    }

    Recorded last()
    {
        std::lock_guard<std::mutex> lock(mutex);
        return requests.empty() ? Recorded{} : requests.back();
    }

    // index se request (0-based, purane se naye ki taraf)
    Recorded at(std::size_t index)
    {
        std::lock_guard<std::mutex> lock(mutex);
        return index < requests.size() ? requests[index] : Recorded{};
    }

    Json jsonAt(std::size_t index)
    {
        const Recorded r = at(index);
        Json out;
        if (!r.body.empty()) Json::tryParse(r.body, out);
        return out;
    }

    Json lastJson()
    {
        const Recorded r = last();
        Json out;
        if (!r.body.empty()) Json::tryParse(r.body, out);
        return out;
    }

    // ---- response helpers ----
    static void ok(Response& res, const Json& value)
    {
        Json body = Json::object();
        body["value"] = value;
        res.setStatus(200).setContentType("application/json").setBody(body.dump());
    }

    static void fail(Response& res, int status, const std::string& error,
                     const std::string& message)
    {
        Json value = Json::object();
        value["error"] = error;
        value["message"] = message;
        Json body = Json::object();
        body["value"] = value;
        res.setStatus(status).setContentType("application/json").setBody(body.dump());
    }

    static Json elementRef(const std::string& id)
    {
        Json out = Json::object();
        out[kElementKey] = id;
        return out;
    }

    // ---- dispatch ----
    void handle(const Request& req, Response& res)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            Recorded r;
            r.method = req.method();
            r.path = req.path();
            r.body = req.body();
            requests.push_back(r);
        }

        const std::string method = req.method();
        const std::string path = req.path();

        Json body;
        if (!req.body().empty()) Json::tryParse(req.body(), body);

        // ---- server info ----
        if (method == "GET" && path == "/status") {
            Json value = Json::object();
            value["ready"] = true;
            value["message"] = "fake chromedriver";
            Json build = Json::object();
            build["version"] = "1.0-fake";
            value["build"] = build;
            ok(res, value);
            return;
        }

        // ---- session ----
        if (method == "POST" && path == "/session") {
            Json value = Json::object();
            value["sessionId"] = kSession;
            Json caps = Json::object();
            caps["browserName"] = "chrome";
            value["capabilities"] = caps;
            ok(res, value);
            return;
        }
        if (method == "DELETE" && path == std::string("/session/") + kSession) {
            ok(res, Json());
            return;
        }

        const std::string base = std::string("/session/") + kSession;

        // ---- "invalid session id" wala error (generic call ke liye) ----
        if (path == std::string("/session/") + kSession + "/alert/accept") {
            fail(res, 404, "invalid session id", "invalid session id: session is gone");
            return;
        }

        // ---- element ke andar wale endpoints ----
        const std::string elemPrefix = base + "/element/";
        if (path.rfind(elemPrefix, 0) == 0) {
            const std::string rest = path.substr(elemPrefix.size());
            const std::size_t slash = rest.find('/');
            const std::string action = slash == std::string::npos
                                           ? std::string()
                                           : rest.substr(slash + 1);

            if (method == "POST" && (action == "click" || action == "clear"
                                     || action == "submit" || action == "value")) {
                ok(res, Json());
                return;
            }
            if (method == "GET" && action == "text") {
                ok(res, Json("Hello Nova"));
                return;
            }
            if (method == "GET" && action == "attribute/href") {
                ok(res, Json("https://example.test/x"));
                return;
            }
            if (method == "GET" && action == "attribute/data-missing") {
                ok(res, Json());                     // attribute nahi hai -> null
                return;
            }
            if (method == "GET" && action == "property/value") {
                ok(res, Json("typed value"));
                return;
            }
            if (method == "GET" && action == "name") {
                ok(res, Json("input"));
                return;
            }
            if (method == "GET" && action == "displayed") {
                ok(res, Json(true));
                return;
            }
            if (method == "GET" && action == "enabled") {
                ok(res, Json(true));
                return;
            }
            if (method == "GET" && action == "selected") {
                ok(res, Json(false));
                return;
            }
            if (method == "POST" && action == "elements") {
                Json list = Json::array();
                list.pushBack(elementRef("opt-1"));
                list.pushBack(elementRef("opt-2"));
                ok(res, list);
                return;
            }
            if (method == "POST" && action == "element") {
                // <option value="7"> aur text se "Blue" — baaki sab "no such element"
                const std::string value = body.value("value", Json("")).asString();
                if (value == "option[value=\"7\"]") {
                    ok(res, elementRef("opt-7"));
                } else if (value.find("normalize-space") != std::string::npos
                           && value.find("'Blue'") != std::string::npos) {
                    ok(res, elementRef("opt-blue"));
                } else {
                    fail(res, 404, "no such element",
                         "no such element: Unable to locate element: " + value);
                }
                return;
            }
            fail(res, 404, "unknown command", "unknown element action: " + action);
            return;
        }

        // ---- baaki session commands ----
        if (method == "POST" && path == base + "/url") {
            ok(res, Json());
            return;
        }
        if (method == "GET" && path == base + "/url") {
            ok(res, Json("https://example.test/page"));
            return;
        }
        if (method == "GET" && path == base + "/title") {
            ok(res, Json("Nova Test Page"));
            return;
        }
        if (method == "POST" && (path == base + "/back" || path == base + "/forward"
                                 || path == base + "/refresh")) {
            ok(res, Json());
            return;
        }
        if (method == "GET" && path == base + "/source") {
            ok(res, Json("<html><body><h1>hi</h1></body></html>"));
            return;
        }
        if (method == "GET" && path == base + "/screenshot") {
            ok(res, Json(nova::Base64::encode("PNGDATA")));
            return;
        }
        if (method == "POST" && path == base + "/element") {
            const std::string value = body.value("value", Json("")).asString();
            if (value == "#missing" || value == "//div[@id='missing']") {
                fail(res, 404, "no such element",
                     "no such element: Unable to locate element: " + value);
            } else {
                ok(res, elementRef("el-1"));
            }
            return;
        }
        if (method == "POST" && path == base + "/elements") {
            const std::string value = body.value("value", Json("")).asString();
            Json list = Json::array();
            if (value == "#missing") {
                ok(res, list);                       // kuch nahi mila -> khali array
                return;
            }
            list.pushBack(elementRef("el-1"));
            list.pushBack(elementRef("el-2"));
            ok(res, list);
            return;
        }
        if (method == "POST" && path == base + "/execute/sync") {
            ok(res, body);                           // jo bheja wahi wapas (args check ke liye)
            return;
        }
        if (method == "GET" && path == base + "/cookie") {
            Json list = Json::array();
            Json cookie = Json::object();
            cookie["name"] = "nova_sid";
            cookie["value"] = "abc123";
            list.pushBack(cookie);
            ok(res, list);
            return;
        }
        if (method == "POST" && path == base + "/cookie") {
            ok(res, Json());
            return;
        }
        if (method == "DELETE" && path == base + "/cookie") {
            ok(res, Json());
            return;
        }
        if (method == "GET" && path == base + "/window") {
            ok(res, Json("win-1"));
            return;
        }
        if (method == "GET" && path == base + "/window/handles") {
            Json list = Json::array();
            list.pushBack(Json("win-1"));
            list.pushBack(Json("win-2"));
            ok(res, list);
            return;
        }
        if (method == "POST" && path == base + "/window") {
            ok(res, Json());
            return;
        }
        if (method == "DELETE" && path == base + "/window") {
            ok(res, Json());
            return;
        }
        if (method == "POST" && path == base + "/timeouts") {
            ok(res, Json());
            return;
        }
        if (method == "POST" && path == base + "/actions") {
            ok(res, Json());
            return;
        }
        if (method == "DELETE" && path == base + "/actions") {
            ok(res, Json());
            return;
        }

        fail(res, 404, "unknown command", "unknown command: " + method + " " + path);
    }
};

// fake server ko chalu karo (port 0 = OS khali port dega)
bool startFake(FakeDriver& fake)
{
    fake.router.any("/{path*}", [&fake](const Request& req, Response& res) {
        fake.handle(req, res);
    });
    fake.server.setHost("127.0.0.1").setPort(0).setTimeout(5);
    return fake.server.startAsync();
}

std::string baseUrlOf(FakeDriver& fake)
{
    return "http://127.0.0.1:" + std::to_string(fake.server.boundPort());
}

// DuskError ka errorCode() nikaalo; throw na ho to "<no error>"
std::string codeOf(const std::function<void()>& fn)
{
    try {
        fn();
    } catch (const DuskError& e) {
        return e.errorCode();
    } catch (const std::exception&) {
        return "<std::exception>";
    }
    return "<no error>";
}

} // namespace

NOVA_TEST_MAIN("nova::Dusk::WebDriver (fake W3C WebDriver server)")

// ============================================================
//  1. Selector factories (server ki zaroorat nahi)
// ============================================================
{
    NOVA_CHECK_STR_EQ(Selector::css("#login").using_(), "css selector");
    NOVA_CHECK_STR_EQ(Selector::css("#login").value(), "#login");
    NOVA_CHECK_STR_EQ(Selector::xpath("//a").using_(), "xpath");
    NOVA_CHECK_STR_EQ(Selector::xpath("//a").value(), "//a");

    NOVA_CHECK_STR_EQ(Selector::id("login").value(), "#login");
    NOVA_CHECK_STR_EQ(Selector::id("a.b").value(), "#a\\.b");            // css escape
    NOVA_CHECK_STR_EQ(Selector::id("7up").value(), "#\\37 up");           // digit se shuru
    NOVA_CHECK_STR_EQ(Selector::name("email").value(), "[name=\"email\"]");
    NOVA_CHECK_STR_EQ(Selector::className("btn-primary").value(), ".btn-primary");
    NOVA_CHECK_STR_EQ(Selector::tag("form").value(), "form");
    NOVA_CHECK_STR_EQ(Selector::data("test", "submit").value(), "[data-test=\"submit\"]");
    NOVA_CHECK_STR_EQ(Selector::data("id", "a\"b").value(), "[data-id=\"a\\\"b\"]");

    NOVA_CHECK_STR_EQ(Selector::linkText("Login").using_(), "xpath");
    NOVA_CHECK_STR_EQ(Selector::linkText("Login").value(), "//a[normalize-space(.)='Login']");
    NOVA_CHECK_STR_EQ(Selector::linkText("it's").value(), "//a[normalize-space(.)=\"it's\"]");
    NOVA_CHECK_STR_EQ(Selector::text("Submit").using_(), "xpath");
    NOVA_CHECK_STR_EQ(Selector::text("Submit").value(), "//*[contains(., 'Submit')]");
    NOVA_CHECK_STR_EQ(Selector::text("a'b\"c").value(),
                      "//*[contains(., concat('a', \"'\", 'b\"c'))]");

    // toJson: W3C pair
    const Json pair = Selector::css("#q").toJson();
    NOVA_CHECK_STR_EQ(pair["using"].asString(), "css selector");
    NOVA_CHECK_STR_EQ(pair["value"].asString(), "#q");

    // toString: error message ke liye
    NOVA_CHECK_STR_EQ(Selector::css("#q").toString(), "css selector: #q");
    NOVA_CHECK_STR_EQ(Selector::xpath("//a").toString(), "xpath: //a");

    // any(): alternatives ki list, pehla wala using_()/value() deta hai
    const Selector multi = Selector::any({Selector::css("#a"), Selector::xpath("//b")});
    NOVA_CHECK_EQ(multi.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(multi.using_(), "css selector");
    NOVA_CHECK_STR_EQ(multi.value(), "#a");
    NOVA_CHECK_STR_EQ(multi.alternatives()[1].using_, "xpath");
    NOVA_CHECK_STR_EQ(multi.alternatives()[1].value, "//b");
    NOVA_CHECK_TRUE(multi.toString().find("any(") == 0);

    // any() duplicate hata deta hai
    const Selector dup = Selector::any({Selector::css("#a"), Selector::css("#a")});
    NOVA_CHECK_EQ(dup.size(), static_cast<std::size_t>(1));
}

// ============================================================
//  2. fake server + session start/end (method + path + body)
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));
    const std::string base = baseUrlOf(fake);

    WebDriver driver(base);
    NOVA_CHECK_STR_EQ(driver.baseUrl(), base);
    NOVA_CHECK_FALSE(driver.hasSession());
    driver.setHttpTimeout(5000);

    // ---- GET /status ----
    {
        const Json info = driver.status();
        NOVA_CHECK_STR_EQ(fake.last().method, "GET");
        NOVA_CHECK_STR_EQ(fake.last().path, "/status");
        NOVA_CHECK_TRUE(fake.last().body.empty());          // GET par body nahi
        NOVA_CHECK_TRUE(info["ready"].toBool());
        NOVA_CHECK_STR_EQ(info["message"].asString(), "fake chromedriver");
    }

    // ---- POST /session (capabilities alwaysMatch me lapet hoti hai) ----
    {
        const std::string sid = driver.startSession({{"browserName", "chrome"}});
        NOVA_CHECK_STR_EQ(sid, "sess-1");
        NOVA_CHECK_TRUE(driver.hasSession());
        NOVA_CHECK_STR_EQ(driver.sessionId(), "sess-1");

        NOVA_CHECK_STR_EQ(fake.last().method, "POST");
        NOVA_CHECK_STR_EQ(fake.last().path, "/session");
        const Json sent = fake.lastJson();
        NOVA_CHECK_STR_EQ(sent["capabilities"]["alwaysMatch"]["browserName"].asString(), "chrome");
    }

    // ---- khali capabilities: {"capabilities":{}} ----
    {
        WebDriver plain(base);
        NOVA_CHECK_STR_EQ(plain.startSession(), "sess-1");
        const Json sent = fake.lastJson();
        NOVA_CHECK_TRUE(sent["capabilities"].isObject());
        NOVA_CHECK_TRUE(sent["capabilities"].empty());
    }

    // ---- DELETE /session/{id} ----
    {
        driver.endSession();
        NOVA_CHECK_STR_EQ(fake.last().method, "DELETE");
        NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1");
        NOVA_CHECK_FALSE(driver.hasSession());
        NOVA_CHECK_TRUE(driver.sessionId().empty());

        // session ke bina koi command -> DuskError (network par kuch nahi jata)
        const std::size_t before = fake.count();
        NOVA_CHECK_STR_EQ(codeOf([&driver]() { driver.title(); }), "");
        NOVA_CHECK_EQ(fake.count(), before);

        // dusri baar endSession() = no-op
        driver.endSession();
        NOVA_CHECK_EQ(fake.count(), before);
    }

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  3. navigation
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    // ---- navigate: POST /session/{id}/url {"url": ...} ----
    driver.navigate("https://example.test/page");
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/url");
    NOVA_CHECK_STR_EQ(fake.lastJson()["url"].asString(), "https://example.test/page");

    // ---- url() ----
    NOVA_CHECK_STR_EQ(driver.url(), "https://example.test/page");
    NOVA_CHECK_STR_EQ(fake.last().method, "GET");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/url");

    // ---- title() ----
    NOVA_CHECK_STR_EQ(driver.title(), "Nova Test Page");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/title");

    // ---- source() ----
    NOVA_CHECK_STR_EQ(driver.source(), "<html><body><h1>hi</h1></body></html>");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/source");

    // ---- back / forward / refresh ----
    driver.back();
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/back");
    NOVA_CHECK_STR_EQ(fake.lastJson().dump(), "{}");            // khali body = {}

    driver.forward();
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/forward");
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");

    driver.refresh();
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/refresh");
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  4. elements: element / elements / exists
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    // ---- elementId(): W3C key se id nikalti hai ----
    const std::string eid = driver.elementId(Selector::css("#q"));
    NOVA_CHECK_STR_EQ(eid, "el-1");
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element");
    NOVA_CHECK_STR_EQ(fake.lastJson()["using"].asString(), "css selector");
    NOVA_CHECK_STR_EQ(fake.lastJson()["value"].asString(), "#q");

    // ---- nahi mila: 404 {"value":{"error":"no such element"}} -> DuskError ----
    NOVA_CHECK_STR_EQ(codeOf([&driver]() { driver.elementId(Selector::css("#missing")); }),
                      "no such element");
    {
        // message me selector aur server ka message dono aate hain
        std::string message;
        try {
            driver.elementId(Selector::css("#missing"));
        } catch (const DuskError& e) {
            message = e.what();
        }
        NOVA_CHECK_TRUE(message.find("Unable to locate element") != std::string::npos);
        NOVA_CHECK_TRUE(message.find("#missing") != std::string::npos);
    }

    // ---- exists(): true / false ----
    NOVA_CHECK_TRUE(driver.exists(Selector::css("#q")));
    NOVA_CHECK_FALSE(driver.exists(Selector::css("#missing")));

    // ---- elementIds(): POST /elements, array se saare ids ----
    const std::vector<std::string> ids = driver.elementIds(Selector::css(".row"));
    NOVA_CHECK_EQ(ids.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(ids[0], "el-1");
    NOVA_CHECK_STR_EQ(ids[1], "el-2");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/elements");
    NOVA_CHECK_STR_EQ(fake.lastJson()["value"].asString(), ".row");

    NOVA_CHECK_TRUE(driver.elementIds(Selector::css("#missing")).empty());

    // ---- element() / elements() / elementById() ----
    Element first = driver.element(Selector::css("#q"));
    NOVA_CHECK_TRUE(first.valid());
    NOVA_CHECK_STR_EQ(first.id(), "el-1");

    const std::vector<Element> all = driver.elements(Selector::css(".row"));
    NOVA_CHECK_EQ(all.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(all[1].id(), "el-2");

    Element known = driver.elementById("el-9");
    NOVA_CHECK_TRUE(known.valid());
    NOVA_CHECK_STR_EQ(known.id(), "el-9");

    // khali Element: valid() false, aur kuch bhi karne par DuskError
    const Element none;
    NOVA_CHECK_FALSE(none.valid());
    NOVA_CHECK_STR_EQ(codeOf([&none]() { Element copy = none; copy.click(); }), "");

    // ---- any(): pehla alternative fail -> dusra try hota hai ----
    {
        const Selector multi = Selector::any({Selector::css("#missing"),
                                              Selector::xpath("//div[@id='missing']"),
                                              Selector::css("#q")});
        const std::size_t before = fake.count();
        NOVA_CHECK_STR_EQ(driver.elementId(multi), "el-1");
        NOVA_CHECK_EQ(fake.count() - before, static_cast<std::size_t>(3));   // teen try
    }

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  5. Element: actions (click / clear / type / submit)
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    Element el = driver.element(Selector::css("#q"));
    NOVA_CHECK_STR_EQ(el.id(), "el-1");

    // ---- click ----
    el.click();
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/click");

    // ---- clear ----
    el.clear();
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/clear");

    // ---- type: {"text": "...", "value": ["h","i"]} ----
    el.type("hi");
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/value");
    NOVA_CHECK_STR_EQ(fake.lastJson()["text"].asString(), "hi");
    NOVA_CHECK_EQ(fake.lastJson()["value"].size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(fake.lastJson()["value"][0].asString(), "h");
    NOVA_CHECK_STR_EQ(fake.lastJson()["value"][1].asString(), "i");

    // ---- submit ----
    el.submit();
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/submit");

    // ---- chainable: type().submit().click() ----
    const std::size_t before = fake.count();
    el.type("a").submit().click();
    NOVA_CHECK_EQ(fake.count() - before, static_cast<std::size_t>(3));
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/click");

    // ---- attach(): file path sendKeys hota hai ----
    el.attach("/tmp/photo.png");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/value");
    NOVA_CHECK_STR_EQ(fake.lastJson()["text"].asString(), "/tmp/photo.png");

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  6. Element: reads
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();
    Element el = driver.element(Selector::css("#q"));

    // ---- text ----
    NOVA_CHECK_STR_EQ(el.text(), "Hello Nova");
    NOVA_CHECK_STR_EQ(fake.last().method, "GET");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/text");

    // ---- attribute ----
    NOVA_CHECK_STR_EQ(el.attribute("href"), "https://example.test/x");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/attribute/href");

    // attribute jo nahi hai (null) -> khali string
    NOVA_CHECK_STR_EQ(el.attribute("data-missing"), "");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/attribute/data-missing");

    // ---- property ----
    NOVA_CHECK_STR_EQ(el.property("value"), "typed value");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/property/value");

    // ---- value(): property("value") ----
    NOVA_CHECK_STR_EQ(el.value(), "typed value");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/property/value");

    // ---- tagName ----
    NOVA_CHECK_STR_EQ(el.tagName(), "input");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/name");

    // ---- displayed / enabled / selected ----
    NOVA_CHECK_TRUE(el.isDisplayed());
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/displayed");
    NOVA_CHECK_TRUE(el.isEnabled());
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/enabled");
    NOVA_CHECK_FALSE(el.isSelected());
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/selected");

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  7. Element: children (element ke andar dhoondhna)
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();
    Element el = driver.element(Selector::css("#q"));

    // ---- element(selector): POST /element/{id}/element ----
    Element child = el.element(Selector::css("option[value=\"7\"]"));
    NOVA_CHECK_STR_EQ(child.id(), "opt-7");
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/element");
    NOVA_CHECK_STR_EQ(fake.lastJson()["using"].asString(), "css selector");
    NOVA_CHECK_STR_EQ(fake.lastJson()["value"].asString(), "option[value=\"7\"]");

    // nahi mila -> "no such element"
    NOVA_CHECK_STR_EQ(codeOf([&el]() { el.element(Selector::css("span")); }),
                      "no such element");

    // ---- elements(selector): POST /element/{id}/elements ----
    const std::vector<Element> kids = el.elements(Selector::css("option"));
    NOVA_CHECK_EQ(kids.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(kids[0].id(), "opt-1");
    NOVA_CHECK_STR_EQ(kids[1].id(), "opt-2");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/el-1/elements");

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  8. execute/sync (args ke saath)
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    // ---- bina args ----
    driver.execute("return 1;");
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/execute/sync");
    NOVA_CHECK_STR_EQ(fake.lastJson()["script"].asString(), "return 1;");
    NOVA_CHECK_TRUE(fake.lastJson()["args"].isArray());
    NOVA_CHECK_EQ(fake.lastJson()["args"].size(), static_cast<std::size_t>(0));

    // ---- args ke saath ----
    std::vector<Json> args;
    args.push_back(Json(21));
    args.push_back(Json("nova"));
    const Json out = driver.execute("return arguments[0] + 1;", args);
    NOVA_CHECK_EQ(fake.lastJson()["args"].size(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(fake.lastJson()["args"][0].toInt(), 21);
    NOVA_CHECK_STR_EQ(fake.lastJson()["args"][1].asString(), "nova");
    // server ne jo bheja wahi wapas aata hai
    NOVA_CHECK_STR_EQ(out["script"].asString(), "return arguments[0] + 1;");

    // ---- Json array wala overload ----
    driver.execute("return arguments.length;", Json::array({Json(1), Json(2), Json(3)}));
    NOVA_CHECK_EQ(fake.lastJson()["args"].size(), static_cast<std::size_t>(3));

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  9. screenshot (base64 + file me save)
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    const std::string encoded = driver.screenshotBase64();
    NOVA_CHECK_STR_EQ(fake.last().method, "GET");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/screenshot");
    NOVA_CHECK_STR_EQ(encoded, nova::Base64::encode("PNGDATA"));

    // ---- saveScreenshot: base64 decode hokar file me ----
    const std::string file = "dusk_webdriver_test_shot.png";
    nova::FileSystem::remove(file);
    driver.saveScreenshot(file);
    NOVA_CHECK_TRUE(nova::FileSystem::exists(file));
    NOVA_CHECK_STR_EQ(nova::FileSystem::readAll(file), "PNGDATA");
    nova::FileSystem::remove(file);

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  10. cookies
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    // ---- GET /cookie ----
    const std::vector<Json> jar = driver.cookies();
    NOVA_CHECK_STR_EQ(fake.last().method, "GET");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/cookie");
    NOVA_CHECK_EQ(jar.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(jar[0]["name"].asString(), "nova_sid");
    NOVA_CHECK_STR_EQ(jar[0]["value"].asString(), "abc123");

    // ---- POST /cookie {"cookie": {...}} ----
    driver.setCookie({{"name", "theme"}, {"value", "dark"}});
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/cookie");
    NOVA_CHECK_STR_EQ(fake.lastJson()["cookie"]["name"].asString(), "theme");
    NOVA_CHECK_STR_EQ(fake.lastJson()["cookie"]["value"].asString(), "dark");

    // ---- DELETE /cookie ----
    driver.deleteCookies();
    NOVA_CHECK_STR_EQ(fake.last().method, "DELETE");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/cookie");

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  11. windows
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    // ---- current handle ----
    NOVA_CHECK_STR_EQ(driver.windowHandle(), "win-1");
    NOVA_CHECK_STR_EQ(fake.last().method, "GET");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/window");

    // ---- saare handles ----
    const std::vector<std::string> handles = driver.windowHandles();
    NOVA_CHECK_EQ(handles.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(handles[0], "win-1");
    NOVA_CHECK_STR_EQ(handles[1], "win-2");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/window/handles");

    // ---- switch: POST /window {"handle": ...} ----
    driver.switchToWindow("win-2");
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/window");
    NOVA_CHECK_STR_EQ(fake.lastJson()["handle"].asString(), "win-2");

    // ---- close: DELETE /window ----
    driver.closeWindow();
    NOVA_CHECK_STR_EQ(fake.last().method, "DELETE");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/window");

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  12. timeouts
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    // ---- implicit ----
    driver.setImplicitWait(2500);
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/timeouts");
    NOVA_CHECK_EQ(fake.lastJson()["implicit"].toInt(), 2500);
    NOVA_CHECK_FALSE(fake.lastJson().contains("pageLoad"));

    // ---- page load ----
    driver.setPageLoadTimeout(9000);
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/timeouts");
    NOVA_CHECK_EQ(fake.lastJson()["pageLoad"].toInt(), 9000);
    NOVA_CHECK_FALSE(fake.lastJson().contains("implicit"));

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  13. W3C actions (pointer move = hover)
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();
    Element el = driver.element(Selector::css("#q"));

    // ---- hover: pointer element par ----
    el.hover();
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/actions");
    {
        const Json sent = fake.lastJson();
        NOVA_CHECK_EQ(sent["actions"].size(), static_cast<std::size_t>(1));
        const Json source = sent["actions"][0];
        NOVA_CHECK_STR_EQ(source["type"].asString(), "pointer");
        NOVA_CHECK_STR_EQ(source["id"].asString(), "mouse");
        NOVA_CHECK_STR_EQ(source["parameters"]["pointerType"].asString(), "mouse");
        const Json move = source["actions"][0];
        NOVA_CHECK_STR_EQ(move["type"].asString(), "pointerMove");
        NOVA_CHECK_EQ(move["x"].toInt(), 0);
        NOVA_CHECK_EQ(move["y"].toInt(), 0);
        NOVA_CHECK_STR_EQ(move["origin"][kElementKey].asString(), "el-1");
    }

    // ---- pointerMove(x, y) ----
    driver.pointerMove(120, 45);
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/actions");
    {
        const Json move = fake.lastJson()["actions"][0]["actions"][0];
        NOVA_CHECK_STR_EQ(move["type"].asString(), "pointerMove");
        NOVA_CHECK_EQ(move["x"].toInt(), 120);
        NOVA_CHECK_EQ(move["y"].toInt(), 45);
        NOVA_CHECK_FALSE(move.contains("origin"));
    }

    // ---- actionsRelease: DELETE /actions ----
    driver.actionsRelease();
    NOVA_CHECK_STR_EQ(fake.last().method, "DELETE");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/actions");

    // ---- scrollIntoView: execute/sync + element ref arg ----
    el.scrollIntoView();
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/execute/sync");
    {
        const Json sent = fake.lastJson();
        NOVA_CHECK_TRUE(sent["script"].asString().find("scrollIntoView") != std::string::npos);
        NOVA_CHECK_EQ(sent["args"].size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(sent["args"][0][kElementKey].asString(), "el-1");
    }

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  14. select(): pehle value se, phir visible text se
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();
    Element select = driver.element(Selector::css("select#color"));

    // ---- value path: option[value="7"] mila -> click ----
    {
        const std::size_t before = fake.count();
        select.select("7");
        // 1) /element/el-1/element (option dhoondha)  2) /element/opt-7/click
        NOVA_CHECK_EQ(fake.count() - before, static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(fake.last().method, "POST");
        NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/opt-7/click");
    }

    // ---- text path: css option[value="Blue"] nahi mila -> xpath se ----
    {
        const std::size_t before = fake.count();
        select.select("Blue");
        // 1) css option[value="Blue"] -> 404   2) xpath option text -> opt-blue   3) click
        NOVA_CHECK_EQ(fake.count() - before, static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(fake.at(before).path, "/session/sess-1/element/el-1/element");
        NOVA_CHECK_STR_EQ(fake.jsonAt(before)["using"].asString(), "css selector");
        NOVA_CHECK_STR_EQ(fake.jsonAt(before)["value"].asString(), "option[value=\"Blue\"]");
        NOVA_CHECK_STR_EQ(fake.jsonAt(before + 1)["using"].asString(), "xpath");
        NOVA_CHECK_STR_EQ(fake.jsonAt(before + 1)["value"].asString(),
                          ".//option[normalize-space(.)='Blue']");
        NOVA_CHECK_STR_EQ(fake.last().method, "POST");
        NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/element/opt-blue/click");
    }

    // ---- dono tarah se na mile -> DuskError "no such element" ----
    NOVA_CHECK_STR_EQ(codeOf([&select]() { select.select("Nope"); }), "no such element");

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  15. generic call() + W3C error mapping
// ============================================================
{
    FakeDriver fake;
    NOVA_CHECK_TRUE(startFake(fake));

    WebDriver driver(baseUrlOf(fake));
    driver.startSession();

    // ---- call(): path /session/{id} ke relative ----
    driver.call("POST", "/timeouts", {{"scripts", 30000}});
    NOVA_CHECK_STR_EQ(fake.last().method, "POST");
    NOVA_CHECK_STR_EQ(fake.last().path, "/session/sess-1/timeouts");
    NOVA_CHECK_EQ(fake.lastJson()["scripts"].toInt(), 30000);

    // ---- {"value":{"error":"invalid session id",...}} -> DuskError(code) ----
    NOVA_CHECK_STR_EQ(codeOf([&driver]() { driver.call("POST", "/alert/accept"); }),
                      "invalid session id");
    {
        std::string message;
        try {
            driver.call("POST", "/alert/accept");
        } catch (const DuskError& e) {
            message = e.what();
        }
        NOVA_CHECK_TRUE(message.find("invalid session id") != std::string::npos);
    }

    // ---- unknown command bhi wahi rasta leta hai ----
    NOVA_CHECK_STR_EQ(codeOf([&driver]() { driver.call("GET", "/nope"); }), "unknown command");

    // ---- lastResponse() debug ke liye poora JSON deta hai ----
    NOVA_CHECK_TRUE(driver.lastResponse().isObject());
    NOVA_CHECK_TRUE(driver.lastResponse().contains("value"));
    NOVA_CHECK_STR_EQ(driver.lastResponse()["value"]["error"].asString(), "unknown command");

    // ---- DuskError koi bhi std::runtime_error hai ----
    NOVA_CHECK_THROWS(driver.call("GET", "/nope"));

    fake.server.stop();
    fake.server.wait();
}

// ============================================================
//  16. connection failure -> DuskError (HTTP layer ka exception nahi)
// ============================================================
{
    // ek server chala kar band kar dete hain -> us port par koi nahi sun raha
    Router deadRouter;
    Server deadServer(deadRouter);
    deadServer.setHost("127.0.0.1").setPort(0);
    NOVA_CHECK_TRUE(deadServer.startAsync());
    const int deadPort = deadServer.boundPort();
    deadServer.stop();
    deadServer.wait();

    WebDriver driver("http://127.0.0.1:" + std::to_string(deadPort));
    driver.setHttpTimeout(2000);
    driver.setRetry(2, 5);                        // 2 try, 5ms ke baad

    NOVA_CHECK_STR_EQ(codeOf([&driver]() { driver.status(); }), "connection error");
    {
        std::string message;
        try {
            driver.status();
        } catch (const DuskError& e) {
            message = e.what();
        }
        NOVA_CHECK_TRUE(message.find("WebDriver") != std::string::npos);
    }

    // setRetry() chainable hai
    WebDriver other("http://127.0.0.1:" + std::to_string(deadPort));
    NOVA_CHECK_TRUE(&other.setRetry(3, 1) == &other);
}

NOVA_TEST_END()
