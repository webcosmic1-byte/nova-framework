// ============================================================
//  nova::Dusk::Browser self-check (fake WebDriver server)
//
//  OFFLINE: koi asli browser nahi. 127.0.0.1:0 par ek fake W3C WebDriver
//  HTTP server chalta hai (nova::Http::Server + onRequest), aur hum wo sab
//  assert karte hain jo Browser ne usko bheja: capabilities body, navigate
//  URL, element dhoondhne ke payload, execute ke script, etc.
//
//  Waits ke timeouts jaan-boojh kar chhote (50 ms) rakhe hain.
// ============================================================

#include <nova/Dusk/AssertionFailed.hpp>
#include <nova/Dusk/Browser.hpp>
#include <nova/Dusk/Page.hpp>
#include <nova/Dusk/Selector.hpp>
#include <nova/Dusk/WebDriver.hpp>

#include <nova/Encoding/Base64.hpp>
#include <nova/File/Directory.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>

#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

using namespace nova;
using nova::Dusk::AssertionFailed;
using nova::Dusk::Browser;
using nova::Dusk::BrowserOptions;
using nova::Dusk::DuskError;
using nova::Dusk::Page;
using nova::Dusk::Selector;
using nova::Dusk::WebDriver;

namespace {

const std::string kSession = "fake-session";
const std::string kSessionPath = "/session/fake-session";
const std::string kElementKey = "element-6066-11e4-a52e-4f735466cecf";

// ------------------------------------------------------------
//  FakeDriver — nakli W3C WebDriver server + request log
// ------------------------------------------------------------
class FakeDriver {
public:
    struct Rec {
        std::string method;
        std::string path;
        std::string body;
    };

    // ---- page/element ka state (test badalta rehta hai) ----
    std::string currentUrl = "http://app.test/dashboard?tab=2";
    std::string pageTitle = "Nova Dusk";
    std::string pageSource = "<html><body><h1>Hello Dusk</h1><p>Nova Dusk Framework</p></body></html>";
    std::string bodyText = "Hello Dusk";
    std::string elementText = "Submit";
    std::string elementValue = "";
    std::map<std::string, std::string> attributes;
    bool elementPresent = true;
    bool elementDisplayed = true;
    std::string lastSelector;   // aakhri POST /element ka selector value
    std::vector<std::string> missingSelectors;   // ye selectors "nahi milte"
    std::string liveComponent;  // [wire\:name="X"] sirf isi naam par milta hai
    bool elementEnabled = true;
    bool elementSelected = false;
    std::size_t elementCount = 1;
    Json scriptResult = Json("ok");

    FakeDriver()
    {
        attributes["class"] = "btn btn-primary";
        attributes["type"] = "submit";
        server_.onRequest([this](const Http::Request& req, Http::Response& res) { handle(req, res); });
        server_.setHost("127.0.0.1").setPort(0).setTimeout(5);
        started_ = server_.startAsync();
        port_ = server_.boundPort();
    }

    ~FakeDriver()
    {
        server_.stop();
        server_.wait();
    }

    FakeDriver(const FakeDriver&) = delete;
    FakeDriver& operator=(const FakeDriver&) = delete;

    bool started() const { return started_; }
    int port() const { return port_; }
    std::string baseUrl() const { return "http://127.0.0.1:" + std::to_string(port_); }

    std::vector<Rec> requests() const
    {
        std::lock_guard<std::mutex> lock(mu_);
        return log_;
    }

    void clearLog()
    {
        std::lock_guard<std::mutex> lock(mu_);
        log_.clear();
    }

    // default state wapas
    void resetState()
    {
        currentUrl = "http://app.test/dashboard?tab=2";
        pageTitle = "Nova Dusk";
        pageSource = "<html><body><h1>Hello Dusk</h1><p>Nova Dusk Framework</p></body></html>";
        bodyText = "Hello Dusk";
        elementText = "Submit";
        elementValue = "";
        attributes.clear();
        attributes["class"] = "btn btn-primary";
        attributes["type"] = "submit";
        elementPresent = true;
        elementDisplayed = true;
        lastSelector.clear();
        missingSelectors.clear();
        liveComponent.clear();
        elementEnabled = true;
        elementSelected = false;
        elementCount = 1;
        scriptResult = Json("ok");
    }

private:
    static Json valueOf(const Json& v) { return Json::object({{"value", v}}); }

    // ye selector page par nahi hai?
    bool selectorMissing(const std::string& sel) const
    {
        for (std::size_t i = 0; i < missingSelectors.size(); ++i) {
            if (missingSelectors[i] == sel) return true;
        }
        const std::string marker = "wire\\:name";
        const std::size_t at = sel.find(marker);
        if (at != std::string::npos && !liveComponent.empty()) {
            const std::size_t q1 = sel.find('"', at);
            const std::size_t q2 = (q1 == std::string::npos) ? std::string::npos : sel.find('"', q1 + 1);
            if (q1 != std::string::npos && q2 != std::string::npos) {
                const std::string name = sel.substr(q1 + 1, q2 - q1 - 1);
                if (name != liveComponent) return true;
            }
        }
        return false;
    }

    static Json w3cError(int& status, int code, const std::string& error, const std::string& message)
    {
        status = code;
        return Json::object({{"value", Json::object({{"error", Json(error)},
                                                     {"message", Json(message)}})}});
    }

    void handle(const Http::Request& req, Http::Response& res)
    {
        const std::string method = req.method();
        const std::string path = req.path();
        const std::string body = req.body();
        {
            std::lock_guard<std::mutex> lock(mu_);
            log_.push_back(Rec{method, path, body});
        }

        int status = 200;
        Json reply = valueOf(Json());

        if (method == "POST" && path == "/session") {
            reply = valueOf(Json::object({{"sessionId", Json(kSession)},
                                          {"capabilities", Json::object()}}));
        } else if (path.rfind(kSessionPath, 0) == 0) {
            const std::string tail = path.substr(kSessionPath.size());
            Json parsed;
            const bool hasBody = Json::tryParse(body, parsed);
            reply = routeSession(method, tail, hasBody ? parsed : Json(), status);
        } else {
            reply = w3cError(status, 404, "unknown command", "unknown command: " + path);
        }

        res.setStatus(status);
        res.setHeader("Content-Type", "application/json; charset=utf-8");
        res.setBody(reply.dump());
    }

    Json routeSession(const std::string& method, const std::string& tail, const Json& body,
                      int& status)
    {
        if (method == "DELETE" && tail.empty()) return valueOf(Json());

        if (tail == "/url") {
            if (method == "POST") {
                currentUrl = body.value("url", Json("")).asString();
                return valueOf(Json());
            }
            return valueOf(Json(currentUrl));
        }
        if (tail == "/title") return valueOf(Json(pageTitle));
        if (tail == "/source") return valueOf(Json(pageSource));
        if (tail == "/screenshot") return valueOf(Json(Base64::encode("PNGDATA-fake")));
        if (tail == "/timeouts") return valueOf(Json());
        if (tail == "/back" || tail == "/forward" || tail == "/refresh") return valueOf(Json());
        if (tail == "/actions") return valueOf(Json());
        if (tail == "/cookie") return valueOf(Json::array());
        if (tail == "/window") return valueOf(Json("window-1"));
        if (tail == "/window/handles") return valueOf(Json::array({Json("window-1")}));

        if (tail == "/element" || tail == "/elements") {
            if (tail == "/element") lastSelector = body.value("value", Json("")).asString();
            if (!elementPresent || selectorMissing(body.value("value", Json("")).asString())) {
                if (tail == "/elements") return valueOf(Json::array());
                return w3cError(status, 404, "no such element", "no such element: unable to locate element");
            }
            Json list = Json::array();
            const std::size_t total = (tail == "/element") ? 1 : elementCount;
            for (std::size_t i = 0; i < total; ++i) {
                list.pushBack(Json::object({{kElementKey, Json("el-1")}}));
            }
            if (tail == "/element") return valueOf(list[std::size_t(0)]);
            return valueOf(list);
        }

        if (tail == "/execute/sync") return valueOf(scriptResult);

        // ---- element ke andar ke commands (sab el-1 par) ----
        const std::string elementPrefix = "/element/el-1";
        if (tail.rfind(elementPrefix, 0) == 0) {
            const std::string sub = tail.substr(elementPrefix.size());
            if (sub == "/click" || sub == "/submit") return valueOf(Json());
            if (sub == "/clear") {
                elementValue.clear();
                return valueOf(Json());
            }
            if (sub == "/value") {
                if (method == "POST") {
                    elementValue += body.value("text", Json("")).asString();
                    return valueOf(Json());
                }
                return valueOf(Json(elementValue));
            }
            if (sub == "/property/value") return valueOf(Json(elementValue));
            if (sub == "/text") {
                // body ka text alag rakhte hain (assertSeeText ke liye)
                if (lastSelector.find("body") != std::string::npos) return valueOf(Json(bodyText));
                return valueOf(Json(elementText));
            }
            if (sub == "/name") return valueOf(Json("input"));
            if (sub == "/displayed") return valueOf(Json(elementDisplayed));
            if (sub == "/enabled") return valueOf(Json(elementEnabled));
            if (sub == "/selected") return valueOf(Json(elementSelected));
            if (sub.rfind("/attribute/", 0) == 0) {
                const std::string name = sub.substr(std::string("/attribute/").size());
                if (name == "value") return valueOf(Json(elementValue));
                const std::map<std::string, std::string>::const_iterator it = attributes.find(name);
                if (it == attributes.end()) return valueOf(Json());
                return valueOf(Json(it->second));
            }
            if (sub == "/elements") return valueOf(Json::array());
            return w3cError(status, 404, "unknown command", "unknown element command: " + sub);
        }

        return w3cError(status, 404, "unknown command", "unknown command: " + tail);
    }

    Server server_;
    mutable std::mutex mu_;
    std::vector<Rec> log_;
    bool started_ = false;
    int port_ = 0;
};

// ------------------------------------------------------------
//  chhote helpers
// ------------------------------------------------------------

std::string lastBody(const std::vector<FakeDriver::Rec>& log, const std::string& method,
                     const std::string& path)
{
    for (std::size_t i = log.size(); i > 0; --i) {
        if (log[i - 1].method == method && log[i - 1].path == path) return log[i - 1].body;
    }
    return std::string();
}

bool hasRequest(const std::vector<FakeDriver::Rec>& log, const std::string& method,
                const std::string& path)
{
    for (std::size_t i = 0; i < log.size(); ++i) {
        if (log[i].method == method && log[i].path == path) return true;
    }
    return false;
}

int countRequests(const std::vector<FakeDriver::Rec>& log, const std::string& method,
                  const std::string& path)
{
    int total = 0;
    for (std::size_t i = 0; i < log.size(); ++i) {
        if (log[i].method == method && log[i].path == path) ++total;
    }
    return total;
}

// /element/{id}/value ka body -> "text" field
// (Part 1 ka Element::type() W3C ke hisaab se {"text":"...","value":["c","h",...]}
//  bhejta hai — value char-array bhi spec ka hissa hai — isliye poora string
//  compare karne ke bajaye "text" field dekhte hain.)
std::string valueTextOf(const std::vector<FakeDriver::Rec>& log, const std::string& path)
{
    Json body;
    if (!Json::tryParse(lastBody(log, "POST", path), body)) return std::string();
    return body.value("text", Json("")).asString();
}

// POST /session ka body -> capabilities.alwaysMatch (ya alwaysMatch)
Json alwaysMatchOf(const Json& body)
{
    if (!body.isObject()) return Json();
    if (body.contains("capabilities")) {
        const Json caps = body["capabilities"];
        if (caps.isObject() && caps.contains("alwaysMatch")) return caps["alwaysMatch"];
    }
    if (body.contains("alwaysMatch")) return body["alwaysMatch"];
    return Json();
}

bool jsonHasString(const Json& list, const std::string& wanted)
{
    if (!list.isArray()) return false;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i].isString() && list[i].asString() == wanted) return true;
    }
    return false;
}

// fn chalao; AssertionFailed aaya to message + paths nikaal do
template <typename Fn>
bool catchAssertion(Fn fn, std::string& message, std::string& shot, std::string& src)
{
    try {
        fn();
    } catch (const AssertionFailed& error) {
        message = error.what();
        shot = error.screenshotPath();
        src = error.sourcePath();
        return true;
    } catch (const DuskError& error) {
        message = std::string("(DuskError, not AssertionFailed) ") + error.what();
        return false;
    }
    return false;
}

template <typename Fn>
bool catchDusk(Fn fn, std::string& message, std::string& code)
{
    try {
        fn();
    } catch (const DuskError& error) {
        message = error.what();
        code = error.errorCode();
        return true;
    }
    return false;
}

template <typename Fn>
void expectPass(const std::string& label, Fn fn)
{
    std::string message;
    try {
        fn();
        NOVA_CHECK_MSG(true, label);
    } catch (const std::exception& error) {
        message = error.what();
        NOVA_CHECK_MSG(false, label + " -> " + message);
    }
}

template <typename Fn>
void expectFail(const std::string& label, Fn fn)
{
    std::string message;
    std::string shot;
    std::string src;
    const bool failed = catchAssertion(fn, message, shot, src);
    NOVA_CHECK_MSG(failed, label + (failed ? "" : " -> AssertionFailed nahi aaya"));
}

bool fileExists(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    return in.good();
}

std::string readFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return text;
}

// ------------------------------------------------------------
//  page object (test me use hone wala)
// ------------------------------------------------------------
class DashboardPage : public Page {
public:
    std::string url() const override { return "/dashboard"; }
    void assert(Browser& browser) override
    {
        browser.assertTitleContains("Nova").assertSee("Hello Dusk");
    }
};

class BadPage : public Page {
public:
    std::string url() const override { return "/bad"; }
    void assert(Browser& browser) override { browser.assertTitle("Kahin aur"); }
};

} // namespace

NOVA_TEST_MAIN("nova::Dusk::Browser (fake WebDriver server)")
{
    const std::string artifactsDir = "nova-dusk-browser-artifacts";
    Directory(artifactsDir).removeAll();

    FakeDriver fake;
    NOVA_CHECK_TRUE(fake.started());
    NOVA_CHECK_TRUE(fake.port() > 0);

    // ============================================================
    //  1. Browser::open() -> W3C capabilities + implicit wait
    // ============================================================
    BrowserOptions options;
    options.browser = "chrome";
    options.headless = true;
    options.width = 1024;
    options.height = 768;
    options.args.push_back("--disable-gpu");
    options.implicitWaitMs = 0;
    options.screenshotDir = artifactsDir;

    WebDriver driver(fake.baseUrl());
    Browser browser = Browser::open(driver, options);
    NOVA_CHECK_TRUE(browser.hasSession());
    NOVA_CHECK_TRUE(browser.isOpen());

    {
        const std::vector<FakeDriver::Rec> log = fake.requests();
        NOVA_CHECK_TRUE(hasRequest(log, "POST", "/session"));
        NOVA_CHECK_TRUE(hasRequest(log, "POST", kSessionPath + "/timeouts"));

        Json body;
        NOVA_CHECK_TRUE(Json::tryParse(lastBody(log, "POST", "/session"), body));
        const Json alwaysMatch = alwaysMatchOf(body);
        NOVA_CHECK_TRUE(alwaysMatch.isObject());
        NOVA_CHECK_STR_EQ(alwaysMatch.value("browserName", Json("")).asString(), "chrome");
        const Json chrome = alwaysMatch["goog:chromeOptions"];
        NOVA_CHECK_TRUE(chrome.isObject());
        const Json args = chrome["args"];
        NOVA_CHECK_TRUE(jsonHasString(args, "--headless=new"));
        NOVA_CHECK_TRUE(jsonHasString(args, "--window-size=1024,768"));
        NOVA_CHECK_TRUE(jsonHasString(args, "--no-sandbox"));
        NOVA_CHECK_TRUE(jsonHasString(args, "--disable-dev-shm-usage"));
        NOVA_CHECK_TRUE(jsonHasString(args, "--disable-gpu"));
        NOVA_CHECK_FALSE(jsonHasString(args, "--headless=old"));
    }

    // headless off + firefox -> moz:firefoxOptions, --headless=new nahi
    {
        BrowserOptions ff;
        ff.browser = "firefox";
        ff.headless = false;
        const Json caps = Browser::capabilitiesFor(ff);
        const Json alwaysMatch = alwaysMatchOf(caps);
        NOVA_CHECK_STR_EQ(alwaysMatch.value("browserName", Json("")).asString(), "firefox");
        NOVA_CHECK_TRUE(alwaysMatch.contains("moz:firefoxOptions"));
        NOVA_CHECK_FALSE(alwaysMatch.contains("goog:chromeOptions"));
        NOVA_CHECK_FALSE(jsonHasString(alwaysMatch["moz:firefoxOptions"]["args"], "--headless=new"));
        NOVA_CHECK_TRUE(jsonHasString(alwaysMatch["moz:firefoxOptions"]["args"], "--window-size=1280,800"));
    }

    // ============================================================
    //  2. navigation: relative + absolute URL
    // ============================================================
    browser.setBaseUrl("http://app.test");
    NOVA_CHECK_STR_EQ(browser.baseUrl(), std::string("http://app.test"));

    fake.clearLog();
    browser.visit("/login");
    NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                      std::string("{\"url\":\"http://app.test/login\"}"));
    NOVA_CHECK_STR_EQ(browser.url(), std::string("http://app.test/login"));

    fake.clearLog();
    browser.visit("login");
    NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                      std::string("{\"url\":\"http://app.test/login\"}"));

    fake.clearLog();
    browser.visit("http://other.test/page");
    NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                      std::string("{\"url\":\"http://other.test/page\"}"));

    // trailing slash wala baseUrl
    fake.clearLog();
    browser.setBaseUrl("http://app.test/");
    browser.visit("/dashboard");
    NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                      std::string("{\"url\":\"http://app.test/dashboard\"}"));

    fake.resetState();
    NOVA_CHECK_STR_EQ(browser.title(), std::string("Nova Dusk"));
    NOVA_CHECK_TRUE(browser.source().find("Hello Dusk") != std::string::npos);
    browser.back().forward().refresh();
    {
        const std::vector<FakeDriver::Rec> log = fake.requests();
        NOVA_CHECK_TRUE(hasRequest(log, "POST", kSessionPath + "/back"));
        NOVA_CHECK_TRUE(hasRequest(log, "POST", kSessionPath + "/forward"));
        NOVA_CHECK_TRUE(hasRequest(log, "POST", kSessionPath + "/refresh"));
    }

    // ============================================================
    //  3. interaction: click / type / append / clear / select / check /
    //     attach / hover / scrollTo / submit / press
    // ============================================================
    fake.clearLog();
    browser.click(Selector::id("go"));
    {
        const std::vector<FakeDriver::Rec> log = fake.requests();
        NOVA_CHECK_TRUE(hasRequest(log, "POST", kSessionPath + "/element"));
        NOVA_CHECK_TRUE(hasRequest(log, "POST", kSessionPath + "/element/el-1/click"));
        Json payload;
        NOVA_CHECK_TRUE(Json::tryParse(lastBody(log, "POST", kSessionPath + "/element"), payload));
        NOVA_CHECK_STR_EQ(payload.value("using", Json("")).asString(), "css selector");
        NOVA_CHECK_STR_EQ(payload.value("value", Json("")).asString(), "#go");
    }

    fake.clearLog();
    browser.type(Selector::css("input[name=email]"), "a@b.test");
    {
        const std::vector<FakeDriver::Rec> log = fake.requests();
        NOVA_CHECK_TRUE(hasRequest(log, "POST", kSessionPath + "/element/el-1/clear"));
        NOVA_CHECK_STR_EQ(valueTextOf(log, kSessionPath + "/element/el-1/value"),
                          std::string("a@b.test"));
        Json payload;
        NOVA_CHECK_TRUE(Json::tryParse(lastBody(log, "POST", kSessionPath + "/element"), payload));
        NOVA_CHECK_STR_EQ(payload.value("value", Json("")).asString(), "input[name=email]");
    }
    NOVA_CHECK_STR_EQ(browser.value(Selector::id("email")), std::string("a@b.test"));

    fake.clearLog();
    browser.append(Selector::id("email"), "@more");
    NOVA_CHECK_FALSE(hasRequest(fake.requests(), "POST", kSessionPath + "/element/el-1/clear"));
    NOVA_CHECK_STR_EQ(browser.value(Selector::id("email")), std::string("a@b.test@more"));

    fake.clearLog();
    browser.clear(Selector::id("email"));
    NOVA_CHECK_STR_EQ(browser.value(Selector::id("email")), std::string(""));

    fake.clearLog();
    browser.select(Selector::id("country"), "IN");
    {
        const std::vector<FakeDriver::Rec> log = fake.requests();
        Json payload;
        NOVA_CHECK_TRUE(Json::tryParse(lastBody(log, "POST", kSessionPath + "/execute/sync"), payload));
        NOVA_CHECK_TRUE(payload.value("script", Json("")).asString().find("selectedIndex") != std::string::npos);
        const Json args = payload["args"];
        NOVA_CHECK_EQ(args.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(args[std::size_t(0)].value(kElementKey, Json("")).asString(), "el-1");
        NOVA_CHECK_STR_EQ(args[std::size_t(1)].asString(), "IN");
    }

    // check / uncheck
    fake.elementSelected = false;
    fake.clearLog();
    browser.check(Selector::id("terms"));
    NOVA_CHECK_TRUE(hasRequest(fake.requests(), "POST", kSessionPath + "/element/el-1/click"));

    fake.elementSelected = true;
    fake.clearLog();
    browser.check(Selector::id("terms"));   // pehle se checked -> click nahi
    NOVA_CHECK_FALSE(hasRequest(fake.requests(), "POST", kSessionPath + "/element/el-1/click"));

    fake.clearLog();
    browser.uncheck(Selector::id("terms"));
    NOVA_CHECK_TRUE(hasRequest(fake.requests(), "POST", kSessionPath + "/element/el-1/click"));

    fake.elementSelected = false;
    fake.clearLog();
    browser.uncheck(Selector::id("terms"));  // pehle se unchecked -> click nahi
    NOVA_CHECK_FALSE(hasRequest(fake.requests(), "POST", kSessionPath + "/element/el-1/click"));

    // attach / submit / press / hover / scrollTo
    fake.clearLog();
    browser.attach(Selector::id("avatar"), "/tmp/photo.png");
    NOVA_CHECK_STR_EQ(valueTextOf(fake.requests(), kSessionPath + "/element/el-1/value"),
                      std::string("/tmp/photo.png"));

    fake.clearLog();
    browser.submit(Selector::id("form"));
    NOVA_CHECK_TRUE(hasRequest(fake.requests(), "POST", kSessionPath + "/element/el-1/submit"));

    fake.clearLog();
    browser.press(Selector::id("go"));
    NOVA_CHECK_TRUE(hasRequest(fake.requests(), "POST", kSessionPath + "/element/el-1/click"));

    fake.clearLog();
    browser.hover(Selector::id("menu"));
    {
        const std::vector<FakeDriver::Rec> log = fake.requests();
        NOVA_CHECK_TRUE(hasRequest(log, "POST", kSessionPath + "/actions"));
        NOVA_CHECK_TRUE(hasRequest(log, "DELETE", kSessionPath + "/actions"));
    }

    fake.clearLog();
    browser.scrollTo(Selector::id("footer"));
    {
        const std::vector<FakeDriver::Rec> log = fake.requests();
        Json payload;
        NOVA_CHECK_TRUE(Json::tryParse(lastBody(log, "POST", kSessionPath + "/execute/sync"), payload));
        NOVA_CHECK_TRUE(payload.value("script", Json("")).asString().find("scrollIntoView")
                        != std::string::npos);
    }

    // script() seedha execute karta hai
    fake.scriptResult = Json(42);
    NOVA_CHECK_EQ(browser.script("return 42;").toInt(), 42);

    // element lookup
    fake.elementPresent = true;
    NOVA_CHECK_TRUE(browser.exists(Selector::css(".x")));
    NOVA_CHECK_EQ(browser.count(Selector::css(".x")), static_cast<std::size_t>(1));
    fake.elementCount = 3;
    NOVA_CHECK_EQ(browser.elements(Selector::css(".x")).size(), static_cast<std::size_t>(3));
    fake.elementCount = 1;
    NOVA_CHECK_STR_EQ(browser.text(Selector::id("h1")), std::string("Submit"));
    NOVA_CHECK_STR_EQ(browser.attribute(Selector::id("go"), "class"), std::string("btn btn-primary"));

    // element nahi mila -> click par AssertionFailed (screenshot ke saath)
    fake.elementPresent = false;
    {
        std::string message;
        std::string shot;
        std::string src;
        const bool failed = catchAssertion([&browser] { browser.click(Selector::id("nope")); },
                                           message, shot, src);
        NOVA_CHECK_TRUE(failed);
        NOVA_CHECK_TRUE(message.find("nope") != std::string::npos);
        NOVA_CHECK_TRUE(fileExists(shot));
    }
    fake.elementPresent = true;

    // ============================================================
    //  4. waits (chhote timeouts)
    // ============================================================
    fake.resetState();
    NOVA_CHECK_NO_THROW(browser.waitFor(Selector::id("h1"), 50));
    NOVA_CHECK_NO_THROW(browser.waitForText(Selector::id("h1"), "Subm", 50));
    fake.missingSelectors.push_back("#nope");
    NOVA_CHECK_NO_THROW(browser.waitUntilMissing(Selector::id("nope"), 50));
    NOVA_CHECK_NO_THROW(browser.waitUntil([&browser] { return browser.exists(Selector::id("h1")); },
                                          50, 10));
    NOVA_CHECK_NO_THROW(browser.pause(1));

    // timeout -> DuskError (AssertionFailed nahi), errorCode "timeout"
    fake.elementPresent = false;
    {
        std::string message;
        std::string code;
        const bool threw = catchDusk([&browser] { browser.waitFor(Selector::id("ghost"), 50); },
                                     message, code);
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_TRUE(message.find("waitFor") != std::string::npos);
        NOVA_CHECK_STR_EQ(code, std::string("timeout"));
    }
    {
        fake.elementPresent = true;   // ghost page par hai -> waitUntilGone timeout khaye
        std::string message;
        std::string code;
        const bool threw = catchDusk([&browser] { browser.waitUntilGone(Selector::id("ghost"), 50); },
                                     message, code);
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_TRUE(message.find("waitUntilMissing") != std::string::npos);
        fake.elementPresent = false;
    }
    {
        std::string message;
        std::string code;
        const bool threw = catchDusk([&browser] { browser.waitForText(Selector::id("ghost"), "x", 50); },
                                     message, code);
        NOVA_CHECK_TRUE(threw);
    }
    {
        std::string message;
        std::string code;
        const bool threw = catchDusk([&browser] { browser.waitForLink("Kahin bhi", 50); }, message, code);
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_TRUE(message.find("waitForLink") != std::string::npos);
    }
    {
        std::string message;
        std::string code;
        const bool threw = catchDusk([&browser] { browser.waitUntil([] { return false; }, 50, 10); },
                                     message, code);
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_TRUE(message.find("waitUntil") != std::string::npos);
    }
    fake.elementPresent = true;

    // waitForLink pass
    NOVA_CHECK_NO_THROW(browser.waitForLink("Nova Dusk", 50));

    // ============================================================
    //  5. assertions — pass aur fail dono
    // ============================================================
    fake.resetState();
    browser.setBaseUrl("http://app.test");

    expectPass("assertSee pass", [&browser] { browser.assertSee("Hello Dusk"); });
    expectFail("assertSee fail", [&browser] { browser.assertSee("YeNahiHai"); });
    expectPass("assertDontSee pass", [&browser] { browser.assertDontSee("YeNahiHai"); });
    expectFail("assertDontSee fail", [&browser] { browser.assertDontSee("Hello Dusk"); });
    expectPass("assertSeeText pass", [&browser] { browser.assertSeeText("Hello Dusk"); });
    expectFail("assertSeeText fail", [&browser] { browser.assertSeeText("YeNahiHai"); });
    expectPass("assertDontSeeText pass", [&browser] { browser.assertDontSeeText("YeNahiHai"); });
    expectFail("assertDontSeeText fail", [&browser] { browser.assertDontSeeText("Hello Dusk"); });
    expectPass("assertSeeInOrder pass", [&browser] {
        browser.assertSeeInOrder({"Hello Dusk", "Nova Dusk"});
    });
    expectFail("assertSeeInOrder fail (order ulta)", [&browser] {
        browser.assertSeeInOrder({"Nova Dusk", "Hello Dusk"});
    });
    expectFail("assertSeeInOrder fail (missing)", [&browser] {
        browser.assertSeeInOrder({"Hello Dusk", "YeNahiHai"});
    });
    expectPass("assertTitle pass", [&browser] { browser.assertTitle("Nova Dusk"); });
    expectFail("assertTitle fail", [&browser] { browser.assertTitle("Kahin aur"); });
    expectPass("assertTitleContains pass", [&browser] { browser.assertTitleContains("Nova"); });
    expectFail("assertTitleContains fail", [&browser] { browser.assertTitleContains("Kahin"); });
    expectPass("assertUrlIs pass", [&browser] { browser.assertUrlIs("/dashboard?tab=2"); });
    expectPass("assertUrlIs pass (absolute)", [&browser] {
        browser.assertUrlIs("http://app.test/dashboard?tab=2");
    });
    expectFail("assertUrlIs fail", [&browser] { browser.assertUrlIs("/kahin-aur"); });
    expectPass("assertPathIs pass", [&browser] { browser.assertPathIs("/dashboard"); });
    expectFail("assertPathIs fail", [&browser] { browser.assertPathIs("/kahin"); });
    expectPass("assertPathBeginsWith pass", [&browser] { browser.assertPathBeginsWith("/dash"); });
    expectFail("assertPathBeginsWith fail", [&browser] { browser.assertPathBeginsWith("/kahin"); });
    expectPass("assertQueryStringHas pass (value)", [&browser] {
        browser.assertQueryStringHas("tab", "2");
    });
    expectPass("assertQueryStringHas pass (sirf key)", [&browser] {
        browser.assertQueryStringHas("tab");
    });
    expectFail("assertQueryStringHas fail (key)", [&browser] {
        browser.assertQueryStringHas("nahi-hai", "2");
    });
    expectFail("assertQueryStringHas fail (value)", [&browser] {
        browser.assertQueryStringHas("tab", "99");
    });

    expectPass("assertVisible pass", [&browser] { browser.assertVisible(Selector::id("h1")); });
    fake.elementDisplayed = false;
    expectFail("assertVisible fail", [&browser] { browser.assertVisible(Selector::id("h1")); });
    fake.elementDisplayed = true;
    expectPass("assertPresent pass", [&browser] { browser.assertPresent(Selector::id("h1")); });
    fake.elementPresent = false;
    expectFail("assertPresent fail", [&browser] { browser.assertPresent(Selector::id("h1")); });
    expectPass("assertMissing pass", [&browser] { browser.assertMissing(Selector::id("h1")); });
    fake.elementPresent = true;
    expectFail("assertMissing fail", [&browser] { browser.assertMissing(Selector::id("h1")); });

    fake.elementSelected = true;
    expectPass("assertChecked pass", [&browser] { browser.assertChecked(Selector::id("terms")); });
    expectFail("assertNotChecked fail", [&browser] { browser.assertNotChecked(Selector::id("terms")); });
    fake.elementSelected = false;
    expectPass("assertNotChecked pass", [&browser] { browser.assertNotChecked(Selector::id("terms")); });
    expectFail("assertChecked fail", [&browser] { browser.assertChecked(Selector::id("terms")); });

    fake.elementValue = "IN";
    expectPass("assertSelected pass", [&browser] { browser.assertSelected(Selector::id("country"), "IN"); });
    expectFail("assertSelected fail", [&browser] { browser.assertSelected(Selector::id("country"), "US"); });
    expectPass("assertInputValue pass", [&browser] { browser.assertInputValue(Selector::id("email"), "IN"); });
    expectFail("assertInputValue fail", [&browser] { browser.assertInputValue(Selector::id("email"), "x"); });

    expectPass("assertAttribute pass", [&browser] {
        browser.assertAttribute(Selector::id("go"), "type", "submit");
    });
    expectFail("assertAttribute fail", [&browser] {
        browser.assertAttribute(Selector::id("go"), "type", "button");
    });
    expectPass("assertHasClass pass", [&browser] { browser.assertHasClass(Selector::id("go"), "btn-primary"); });
    expectFail("assertHasClass fail", [&browser] { browser.assertHasClass(Selector::id("go"), "btn-dange"); });

    fake.elementEnabled = true;
    expectPass("assertEnabled pass", [&browser] { browser.assertEnabled(Selector::id("go")); });
    expectFail("assertDisabled fail", [&browser] { browser.assertDisabled(Selector::id("go")); });
    fake.elementEnabled = false;
    expectPass("assertDisabled pass", [&browser] { browser.assertDisabled(Selector::id("go")); });
    expectFail("assertEnabled fail", [&browser] { browser.assertEnabled(Selector::id("go")); });
    fake.elementEnabled = true;

    expectPass("assertSourceHas pass", [&browser] { browser.assertSourceHas("Nova Dusk Framework"); });
    expectFail("assertSourceHas fail", [&browser] { browser.assertSourceHas("YeNahiHai"); });
    expectPass("assertSourceMissing pass", [&browser] { browser.assertSourceMissing("YeNahiHai"); });
    expectFail("assertSourceMissing fail", [&browser] { browser.assertSourceMissing("Hello Dusk"); });
    expectFail("assertDontSeeInSource fail", [&browser] { browser.assertDontSeeInSource("Hello Dusk"); });

    fake.scriptResult = Json(2);
    expectPass("assertScript pass", [&browser] { browser.assertScript("return 1 + 1;", Json(2)); });
    expectFail("assertScript fail", [&browser] { browser.assertScript("return 1 + 1;", Json(3)); });

    // chainable: sab Browser& wapas dete hain
    {
        fake.resetState();
        browser.assertSee("Hello Dusk")
            .assertDontSee("YeNahiHai")
            .assertTitleContains("Nova")
            .assertPathIs("/dashboard")
            .assertVisible(Selector::id("h1"));
        NOVA_CHECK(true);   // chain chali gayi
    }

    // ============================================================
    //  6. failure par screenshot + source save
    // ============================================================
    {
        Directory(artifactsDir).removeAll();
        std::string message;
        std::string shot;
        std::string src;
        const bool failed = catchAssertion([&browser] { browser.assertSee("BilkulNahiHai"); }, message,
                                           shot, src);
        NOVA_CHECK_TRUE(failed);
        NOVA_CHECK_TRUE(message.find("assertSee") != std::string::npos);
        NOVA_CHECK_TRUE(message.find(artifactsDir) != std::string::npos);
        NOVA_CHECK_TRUE(shot.find(artifactsDir) == 0);
        NOVA_CHECK_TRUE(src.find(artifactsDir) == 0);
        NOVA_CHECK_TRUE(fileExists(shot));
        NOVA_CHECK_TRUE(fileExists(src));
        NOVA_CHECK_STR_EQ(readFile(src), fake.pageSource);
        NOVA_CHECK_STR_EQ(readFile(shot), std::string("PNGDATA-fake"));
        NOVA_CHECK_TRUE(shot.find(".png") == shot.size() - 4);
        NOVA_CHECK_TRUE(src.find(".html") == src.size() - 5);
        NOVA_CHECK_TRUE(message.find(shot) != std::string::npos);
        NOVA_CHECK_TRUE(message.find(src) != std::string::npos);

        // doosri failure -> naya file (overwrite nahi)
        std::string message2;
        std::string shot2;
        std::string src2;
        const bool failed2 = catchAssertion([&browser] { browser.assertTitle("Galat"); }, message2,
                                            shot2, src2);
        NOVA_CHECK_TRUE(failed2);
        NOVA_CHECK_TRUE(shot2 != shot);
        NOVA_CHECK_TRUE(fileExists(shot2));
    }

    // screenshotOnFailure = false -> koi file nahi, message me path nahi
    {
        Directory(artifactsDir).removeAll();
        BrowserOptions quiet;
        quiet.screenshotOnFailure = false;
        quiet.screenshotDir = artifactsDir;
        WebDriver driver2(fake.baseUrl());
        Browser quietBrowser = Browser::open(driver2, quiet);
        quietBrowser.setBaseUrl("http://app.test");
        std::string message;
        std::string shot;
        std::string src;
        const bool failed = catchAssertion([&quietBrowser] { quietBrowser.assertSee("NahiHai"); },
                                           message, shot, src);
        NOVA_CHECK_TRUE(failed);
        NOVA_CHECK_TRUE(shot.empty());
        NOVA_CHECK_TRUE(src.empty());
        NOVA_CHECK_TRUE(message.find(artifactsDir) == std::string::npos);
        NOVA_CHECK_FALSE(Directory(artifactsDir).exists());
        quietBrowser.quit();
    }

    // screenshot() / saveScreenshotTo()
    {
        fake.resetState();
        const std::string shot = browser.screenshot("dashboard-home");
        NOVA_CHECK_TRUE(shot.find(artifactsDir) == 0);
        NOVA_CHECK_TRUE(shot.find("dashboard-home.png") != std::string::npos);
        NOVA_CHECK_TRUE(fileExists(shot));

        const std::string custom = artifactsDir + "/nested/deep.png";
        const std::string saved = browser.saveScreenshotTo(custom);
        NOVA_CHECK_STR_EQ(saved, custom);
        NOVA_CHECK_TRUE(fileExists(custom));
    }

    // ============================================================
    //  7. Live-aware helpers
    // ============================================================
    {
        fake.resetState();
        Json snapshot = Json::object({{"data", Json::object({{"count", Json(0)}})},
                                      {"memo", Json::object({{"id", Json("c1")},
                                                             {"name", Json("counter")}})}});
        const std::string encoded = Base64::encode(snapshot.dump());
        fake.attributes["wire:snapshot"] = encoded;
        fake.attributes["wire:name"] = "counter";
        fake.liveComponent = "counter";
        fake.elementText = "Count: 0";
        fake.pageSource = "<html><body><div wire:id=\"c1\" wire:name=\"counter\" wire:snapshot=\""
                          + encoded + "\">Count: 0</div></body></html>";

        expectPass("assertLiveComponent pass", [&browser] { browser.assertLiveComponent("counter"); });
        expectFail("assertLiveComponent fail", [&browser] { browser.assertLiveComponent("nope"); });
        expectPass("assertLiveSnapshotValid pass", [&browser] { browser.assertLiveSnapshotValid(); });
        expectPass("assertLiveSnapshotValid pass (naam se)", [&browser] {
            browser.assertLiveSnapshotValid("counter");
        });

        // snapshot base64 nahi hai -> fail
        fake.attributes["wire:snapshot"] = "!!! ye base64 nahi hai !!!";
        expectFail("assertLiveSnapshotValid fail", [&browser] { browser.assertLiveSnapshotValid(); });
        fake.attributes["wire:snapshot"] = encoded;

        // liveSnapshot() decode karke Json deta hai
        NOVA_CHECK_STR_EQ(browser.liveSnapshot(Selector::css("[wire\\:name=\"counter\"]"))
                              .value("memo", Json())
                              .value("name", Json(""))
                              .asString(),
                          std::string("counter"));

        // liveText()
        NOVA_CHECK_STR_EQ(browser.liveText(Selector::css("[wire\\:name=\"counter\"]")),
                          std::string("Count: 0"));

        // liveCall() -> $wire.<method>(...args) execute hota hai
        fake.clearLog();
        fake.scriptResult = Json(1);
        const Json called = browser.liveCall(Selector::css("[wire\\:name=\"counter\"]"), "increment",
                                             Json::array({Json(1)}));
        NOVA_CHECK_EQ(called.toInt(), 1);
        {
            Json payload;
            NOVA_CHECK_TRUE(Json::tryParse(lastBody(fake.requests(), "POST", kSessionPath + "/execute/sync"),
                                           payload));
            const std::string script = payload.value("script", Json("")).asString();
            NOVA_CHECK_TRUE(script.find("window.Live.wire") != std::string::npos);
            NOVA_CHECK_TRUE(script.find("\"increment\"") != std::string::npos);
            const Json args = payload["args"];
            NOVA_CHECK_EQ(args.size(), static_cast<std::size_t>(2));
            NOVA_CHECK_STR_EQ(args[std::size_t(0)].value(kElementKey, Json("")).asString(), "el-1");
            NOVA_CHECK_EQ(args[std::size_t(1)][std::size_t(0)].toInt(), 1);
        }

        // liveSet() -> $wire.<prop> = value + commit
        fake.clearLog();
        browser.liveSet(Selector::css("[wire\\:name=\"counter\"]"), "count", Json(5));
        {
            Json payload;
            NOVA_CHECK_TRUE(Json::tryParse(lastBody(fake.requests(), "POST", kSessionPath + "/execute/sync"),
                                           payload));
            const std::string script = payload.value("script", Json("")).asString();
            NOVA_CHECK_TRUE(script.find("[\"count\"] = v") != std::string::npos);
            NOVA_CHECK_TRUE(script.find("$commit") != std::string::npos);
            const Json args = payload["args"];
            NOVA_CHECK_EQ(args[std::size_t(1)].toInt(), 5);
        }
    }

    // ============================================================
    //  8. page objects
    // ============================================================
    {
        fake.resetState();
        browser.setBaseUrl("http://app.test");

        fake.clearLog();
        DashboardPage dashboard;
        NOVA_CHECK_STR_EQ(dashboard.url(), std::string("/dashboard"));
        browser.assert(dashboard);
        NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                          std::string("{\"url\":\"http://app.test/dashboard\"}"));

        fake.clearLog();
        browser.visit(dashboard);
        NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                          std::string("{\"url\":\"http://app.test/dashboard\"}"));

        fake.clearLog();
        dashboard.with(browser);
        NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                          std::string("{\"url\":\"http://app.test/dashboard\"}"));

        // page ka apna assert fail -> AssertionFailed
        BadPage bad;
        std::string message;
        std::string shot;
        std::string src;
        const bool failed = catchAssertion([&browser, &bad] { browser.assert(bad); }, message, shot, src);
        NOVA_CHECK_TRUE(failed);
        NOVA_CHECK_TRUE(message.find("assertTitle") != std::string::npos);
        NOVA_CHECK_TRUE(fileExists(shot));
    }

    // ============================================================
    //  9. quit() / RAII
    // ============================================================
    {
        fake.clearLog();
        browser.quit();
        NOVA_CHECK_FALSE(browser.isOpen());
        NOVA_CHECK_FALSE(browser.hasSession());
        NOVA_CHECK_EQ(countRequests(fake.requests(), "DELETE", kSessionPath), 1);
        browser.quit();   // dobara -> koi nayi DELETE nahi
        NOVA_CHECK_EQ(countRequests(fake.requests(), "DELETE", kSessionPath), 1);
    }
    // scope se bahar nikalne par browser ka destructor dobara DELETE nahi bhejta
    NOVA_CHECK_EQ(countRequests(fake.requests(), "DELETE", kSessionPath), 1);

    // attach(): session caller ka, destructor par band ho jaata hai
    {
        WebDriver attachedDriver(fake.baseUrl());
        attachedDriver.startSession();
        fake.clearLog();
        {
            Browser attached = Browser::attach(attachedDriver, "http://app.test");
            NOVA_CHECK_TRUE(attached.hasSession());
            attached.visit("/attach-page");
            NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                              std::string("{\"url\":\"http://app.test/attach-page\"}"));
        }
        NOVA_CHECK_EQ(countRequests(fake.requests(), "DELETE", kSessionPath), 1);
        NOVA_CHECK_FALSE(attachedDriver.hasSession());
    }

    // WebDriver ko by-value dene wala constructor (Browser driver ka malik)
    {
        WebDriver owned(fake.baseUrl());
        owned.startSession();
        fake.clearLog();
        {
            Browser byValue(std::move(owned), "http://app.test");
            byValue.visit("/by-value");
            NOVA_CHECK_STR_EQ(lastBody(fake.requests(), "POST", kSessionPath + "/url"),
                              std::string("{\"url\":\"http://app.test/by-value\"}"));
        }
        NOVA_CHECK_EQ(countRequests(fake.requests(), "DELETE", kSessionPath), 1);
    }

    // close() bhi wahi kaam karta hai
    {
        WebDriver closing(fake.baseUrl());
        closing.startSession();
        Browser b = Browser::attach(closing, "http://app.test");
        fake.clearLog();
        b.close();
        NOVA_CHECK_EQ(countRequests(fake.requests(), "DELETE", kSessionPath), 1);
        NOVA_CHECK_FALSE(b.isOpen());
    }

    Directory(artifactsDir).removeAll();
}
NOVA_TEST_END();
