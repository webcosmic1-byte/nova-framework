#pragma once

#include <string>
#include <vector>

#include <nova/Dusk/Error.hpp>
#include <nova/Dusk/Element.hpp>
#include <nova/Dusk/Selector.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Dusk {

// ============================================================
//  nova::Dusk::WebDriver — W3C WebDriver protocol ka client
//
//  Ye sirf protocol baat karta hai: HTTP par ChromeDriver/geckodriver ko
//  JSON bhejta hai aur uska jawab Json me deta hai. Browser (high-level
//  fluent API, waits, assertions) isi ke upar banta hai.
//
//  Usage:
//      nova::Dusk::WebDriver driver("http://127.0.0.1:9515");   // chromedriver
//      driver.startSession({{"browserName", "chrome"}});
//      driver.navigate("https://example.com");
//      driver.element(Selector::css("#q")).type("nova").submit();
//      driver.endSession();
//
//  Har response {"value": ...} hota hai. Galti aaye to server
//  {"value": {"error": "no such element", "message": "..."}} bhejta hai —
//  wo DuskError(message, error) ban jaati hai.
//
//  Network ka saara kaam nova::Http::Client se hota hai (koi naya socket
//  code nahi), isliye timeouts/redirect/proxy wagairah usi ke rules par
//  chalte hain. Connection fail hua to bhi DuskError aata hai, koi
//  Http layer ka exception nahi.
// ============================================================
class WebDriver {
public:
    // baseUrl = WebDriver server ka pata (chromedriver --port=9515 ka default)
    explicit WebDriver(std::string baseUrl = "http://127.0.0.1:9515");

    void setBaseUrl(const std::string& baseUrl);
    const std::string& baseUrl() const { return baseUrl_; }

    // per HTTP request timeout (milliseconds). Default 30000.
    void setHttpTimeout(int ms);

    // ---- session ----
    // POST /session. capabilities ko seedha {{"browserName","chrome"}} bhej sakte ho
    // (client usko {"capabilities":{"alwaysMatch":{...}}} me lapet deta hai).
    // Server ka diya hua session id store hota hai aur wahi return hota hai.
    std::string startSession(const Json& capabilities = Json());
    void endSession();                                   // DELETE /session/{id}
    bool hasSession() const { return !sessionId_.empty(); }
    const std::string& sessionId() const { return sessionId_; }
    Json status();                                       // GET /status (server ki jaankari)

    // ---- generic call ----
    // `path` /session/{id} ke relative hai, jaise "/url" ya "/element/abc/click".
    // Wrapped method jo yahan nahi hai (jaise /alert/accept) uske liye ye use karo.
    Json call(const std::string& method, const std::string& path, const Json& body = Json());

    // ---- navigation ----
    void navigate(const std::string& url);
    std::string url() const;
    std::string title() const;
    void back();
    void forward();
    void refresh();
    std::string source() const;                          // poora page HTML
    std::string screenshotBase64() const;                // base64 PNG
    void saveScreenshot(const std::string& path) const;  // decode karke file me likho

    // ---- elements ----
    // W3C element id: {"element-6066-11e4-a52e-4f735466cecf": "<id>"}
    // (purane server ka "ELEMENT" bhi chal jaata hai).
    std::vector<std::string> elementIds(const Selector& selector);
    // ek hi element ka id; nahi mila to DuskError("no such element")
    std::string elementId(const Selector& selector) const;
    Element element(const Selector& selector);           // pehla match
    Element elementById(const std::string& elementId);   // already-known id se
    std::vector<Element> elements(const Selector& selector);
    bool exists(const Selector& selector);

    // ---- script ----
    // POST /execute/sync — `arguments[0..n]` script me args aate hain
    Json execute(const std::string& script, const std::vector<Json>& args = {});
    // wahi, ek array ke saath (args = Json::array())
    Json execute(const std::string& script, const Json& argsArray);

    // ---- cookies ----
    std::vector<Json> cookies();
    void setCookie(const Json& cookie);                  // {{"name","a"},{"value","1"}}
    void deleteCookies();

    // ---- windows ----
    std::string windowHandle();
    std::vector<std::string> windowHandles();
    void switchToWindow(const std::string& handle);
    void closeWindow();

    // ---- timeouts ----
    void setImplicitWait(int ms);                        // POST /timeouts {implicit: ms}
    void setPageLoadTimeout(int ms);                     // POST /timeouts {pageLoad: ms}

    // ---- W3C actions (Element::hover inhi par khada hai) ----
    void pointerMove(int x, int y);                      // pointer ko (x, y) le jao
    void pointerMoveTo(const std::string& elementId);    // pointer ko element ke beech me
    void actionsRelease();                               // DELETE /actions

    // ---- retry ----
    // Connection-level galti (server abhi uthta raha ho) par kitni baar + kitni der
    // baad try karna hai. Default: 1 attempt (koi retry nahi).
    WebDriver& setRetry(int attempts, int delayMs);

    // aakhri response ka poora JSON (debug/tests ke liye)
    const Json& lastResponse() const { return lastResponse_; }

private:
    // /session/{id} + suffix (session na ho to DuskError)
    std::string sessionPath(const std::string& suffix) const;
    // poora HTTP round-trip: request bhejo, {"value": ...} nikalo, error ko DuskError banao
    Json requestJson(const std::string& method, const std::string& path,
                     const Json& body, bool withBody) const;

    std::string baseUrl_;
    int timeoutMs_ = 30000;
    int retryAttempts_ = 1;
    int retryDelayMs_ = 100;
    std::string sessionId_;
    mutable Json lastResponse_ = Json();
};

} // namespace Dusk
} // namespace nova
