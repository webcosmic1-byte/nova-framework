#pragma once

#include <nova/Dusk/AssertionFailed.hpp>
#include <nova/Dusk/Element.hpp>
#include <nova/Dusk/Error.hpp>
#include <nova/Dusk/Page.hpp>
#include <nova/Dusk/Selector.hpp>
#include <nova/Dusk/WebDriver.hpp>

#include <nova/Json/Json.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Ye class me `assert(Page&)` member hai, aur <cassert> pehle include ho to
// `assert` macro usko tod deta hai. Isliye header ke andar macro hata dete
// hain aur file ke ant me wapas laga dete hain (user code par asar nahi).
#pragma push_macro("assert")
#undef assert

namespace nova {
namespace Dusk {

// ============================================================
//  nova::Dusk::BrowserOptions — browser kholne ki settings
//
//  Sab fields ke default chalte hain: headless Chrome, 1280x800, aur
//  failure par screenshot + source "storage/dusk-failures" me.
// ============================================================
struct BrowserOptions {
    std::string browser = "chrome";          // "chrome" ya "firefox"
    bool headless = true;                    // --headless=new
    int width = 1280;                        // --window-size=W,H
    int height = 800;
    std::vector<std::string> args;           // extra browser flags
    int implicitWaitMs = 0;                  // WebDriver ka implicit wait (0 = off)
    int httpTimeoutMs = 10000;               // WebDriver HTTP call ka timeout
    std::string screenshotDir = "storage/dusk-failures";  // failure artifacts
    bool screenshotOnFailure = true;         // fail hone par screenshot+source
};

// ============================================================
//  nova::Dusk::Browser — fluent, Dusk-style browser testing API
//
//  Ek WebDriver (W3C protocol client) ke upar ek patli, aasan layer:
//  navigate -> interact -> wait -> assert, sab chain me.
//
//  Usage:
//      nova::Dusk::WebDriver driver("http://127.0.0.1:9515");
//      nova::Dusk::Browser browser = nova::Dusk::Browser::open(driver);   // headless chrome
//
//      browser.setBaseUrl("http://127.0.0.1:8000")
//             .visit("/login")
//             .type(nova::Dusk::Selector::id("email"), "a@b.test")
//             .click(nova::Dusk::Selector::css("button[type=submit]"))
//             .waitFor(nova::Dusk::Selector::id("dashboard"))
//             .assertPathIs("/dashboard")
//             .assertSee("Welcome");
//
//  Har assertion fail hone par `AssertionFailed` (jo DuskError hai) throw
//  hota hai, aur usse pehle failure ka screenshot + page source
//  `options.screenshotDir` me save ho jaata hai. Error message me wo path
//  bhi likha hota hai.
//
//  Waits (waitFor*, waitUntil*) timeout par plain `DuskError` throw karte hain
//  (wo assertion nahi hai), par artifacts phir bhi save hote hain.
// ============================================================
class Browser {
public:
    // ---- banawat ----
    // driver ko Browser apne andar le leta hai (move) — session ka malik Browser hai.
    Browser(WebDriver driver, std::string baseUrl = "");

    // driver kahin aur bana hua hai (session usi ka) — Browser sirf use karta hai,
    // destructor par session band kar deta hai.
    static Browser attach(WebDriver& driver, std::string baseUrl = "");

    // naya session kholo: capabilities W3C `capabilities.alwaysMatch` ke saath
    // (browserName, goog:chromeOptions args: --headless=new, --window-size=W,H,
    //  --no-sandbox, --disable-dev-shm-usage) aur phir Browser wapas.
    static Browser open(WebDriver& driver, const BrowserOptions& options = BrowserOptions());

    // session khula ho to band kar deta hai (RAII-ish).
    ~Browser();

    Browser(const Browser&) = delete;
    Browser& operator=(const Browser&) = delete;
    Browser(Browser&& other) noexcept;
    Browser& operator=(Browser&& other) noexcept;

    // ---- options / config ----
    // W3C session-creation body jo `open()` bhejta hai (test/debug ke liye bhi).
    static Json capabilitiesFor(const BrowserOptions& options);
    Json capabilities() const { return capabilitiesFor(options_); }

    Browser& setOptions(const BrowserOptions& options);
    const BrowserOptions& options() const { return options_; }

    Browser& setBaseUrl(const std::string& baseUrl);
    const std::string& baseUrl() const { return baseUrl_; }

    // WebDriver ke andar retry (attempts, delayMs) — flaky driver ke liye
    Browser& retry(int attempts, int delayMs = 0);

    WebDriver& driver();
    const WebDriver& driver() const;
    bool hasSession() const;

    // ---- navigation ----
    Browser& visit(const std::string& url);          // relative URL baseUrl se resolve hota hai
    Browser& visit(Page& page);                      // page.url() par jao
    Browser& assert(Page& page);                     // visit + page.assert(*this)
    Browser& assertPage(Page& page) { return assert(page); }
    std::string url() const;
    std::string title() const;
    Browser& back();
    Browser& forward();
    Browser& refresh();
    Browser& close();                                // session band (endSession)
    Browser& quit();                                 // close() ka alias
    bool isOpen() const;

    // ---- interaction (sab chainable) ----
    Browser& click(const Selector& selector);
    Browser& type(const Selector& selector, const std::string& text);     // clear + type
    Browser& append(const Selector& selector, const std::string& text);   // bina clear
    Browser& clear(const Selector& selector);
    Browser& press(const Selector& selector);        // click
    Browser& submit(const Selector& selector);
    Browser& select(const Selector& selector, const std::string& value);
    Browser& attach(const Selector& selector, const std::string& filePath);
    Browser& check(const Selector& selector);
    Browser& uncheck(const Selector& selector);
    Browser& hover(const Selector& selector);
    Browser& scrollTo(const Selector& selector);
    Browser& keys(const std::string& text);          // focused element par type
    Json script(const std::string& js, const Json& args = Json::array());

    // ---- element lookup ----
    Element element(const Selector& selector);
    std::vector<Element> elements(const Selector& selector);
    bool exists(const Selector& selector);
    std::size_t count(const Selector& selector);

    // ---- reading ----
    std::string text(const Selector& selector);
    std::string value(const Selector& selector);
    std::string attribute(const Selector& selector, const std::string& name);
    std::string source();

    // ---- waiting (timeout par DuskError) ----
    Browser& waitFor(const Selector& selector, int timeoutMs = 5000);
    Browser& waitForText(const Selector& selector, const std::string& text, int timeoutMs = 5000);
    Browser& waitForLink(const std::string& text, int timeoutMs = 5000);
    Browser& waitUntilMissing(const Selector& selector, int timeoutMs = 5000);
    Browser& waitUntilGone(const Selector& selector, int timeoutMs = 5000);
    Browser& waitUntil(const std::function<bool()>& predicate, int timeoutMs = 5000,
                       int intervalMs = 100);
    Browser& pause(int ms);

    // ---- assertions (fail -> AssertionFailed + screenshot + source) ----
    Browser& assertSee(const std::string& text);
    Browser& assertDontSee(const std::string& text);
    Browser& assertSeeText(const std::string& text);
    Browser& assertDontSeeText(const std::string& text);
    Browser& assertSeeInOrder(const std::vector<std::string>& texts);
    Browser& assertTitle(const std::string& text);
    Browser& assertTitleContains(const std::string& text);
    Browser& assertUrlIs(const std::string& url);
    Browser& assertPathIs(const std::string& path);
    Browser& assertPathBeginsWith(const std::string& prefix);
    Browser& assertQueryStringHas(const std::string& key, const std::string& value = "");
    Browser& assertVisible(const Selector& selector);
    Browser& assertMissing(const Selector& selector);
    Browser& assertPresent(const Selector& selector);
    Browser& assertChecked(const Selector& selector);
    Browser& assertNotChecked(const Selector& selector);
    Browser& assertSelected(const Selector& selector, const std::string& value);
    Browser& assertInputValue(const Selector& selector, const std::string& value);
    Browser& assertAttribute(const Selector& selector, const std::string& name,
                             const std::string& value);
    Browser& assertHasClass(const Selector& selector, const std::string& cls);
    Browser& assertEnabled(const Selector& selector);
    Browser& assertDisabled(const Selector& selector);
    Browser& assertSourceHas(const std::string& text);
    Browser& assertSourceMissing(const std::string& text);
    Browser& assertDontSeeInSource(const std::string& text) { return assertSourceMissing(text); }
    Browser& assertScript(const std::string& js, const Json& expected);

    // ---- screenshots ----
    std::string screenshot(const std::string& name);        // screenshotDir/name.png
    std::string saveScreenshotTo(const std::string& path);  // poora path do

    // ---- Live-aware helpers (nova::Live components) ----
    // page par wire:name="<name>" wala Live component hona chahiye
    Browser& assertLiveComponent(const std::string& name);
    // component ka wire:snapshot attribute bhara hua + valid base64 hona chahiye
    Browser& assertLiveSnapshotValid(const std::string& name = "");
    // $wire.<method>(...args) chalao (execute ke through), return value Json me
    Json liveCall(const Selector& component, const std::string& method,
                  const Json& args = Json::array());
    // $wire.<prop> = value (aur commit)
    Json liveSet(const Selector& component, const std::string& prop, const Json& value);
    // component ke andar ka visible text
    std::string liveText(const Selector& component);
    // wire:snapshot ko base64 se decode karke Json me
    Json liveSnapshot(const Selector& component);

private:
    explicit Browser(std::shared_ptr<WebDriver> driver, std::string baseUrl);

    WebDriver& wd();                                  // session na ho to DuskError
    // failure par artifacts save karke AssertionFailed throw karta hai
    [[noreturn]] void failNow(const std::string& label, const std::string& message);
    // timeout par artifacts save karke DuskError throw karta hai
    [[noreturn]] void timeoutNow(const std::string& label, const std::string& message);
    // artifacts (screenshot + source) save karo; paths wapas milte hain
    void captureArtifacts(const std::string& label, std::string& outScreenshot,
                          std::string& outSource);
    std::string resolveUrl(const std::string& url) const;
    std::string bodyText();
    Element elementOrFail(const Selector& selector, const std::string& label);
    std::string valueOf(const Selector& selector, const std::string& label);
    bool waitForCondition(const std::function<bool()>& predicate, int timeoutMs, int intervalMs);
    std::string artifactStem(const std::string& label);
    bool ensureDir(const std::string& dir) const;

    std::shared_ptr<WebDriver> driver_;
    std::string baseUrl_;
    BrowserOptions options_;
    bool closed_ = false;
    int artifactSeq_ = 0;
};

} // namespace Dusk
} // namespace nova

#pragma pop_macro("assert")
