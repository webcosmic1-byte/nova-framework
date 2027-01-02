// ============================================================
//  nova::Dusk::WebDriver — W3C WebDriver protocol client
//
//  Poora network kaam nova::Http::Client se hota hai. Yahan sirf:
//    1. method + path + JSON body banao
//    2. jawab ka {"value": ...} nikalo
//    3. {"value":{"error":..,"message":..}} ko DuskError banao
//
//  W3C spec ke endpoints:
//    POST   /session                          naya session
//    DELETE /session/{id}                     session band
//    GET    /status                           server ki jaankari
//    POST   /session/{id}/url                 navigate
//    GET    /session/{id}/url                 current url
//    GET    /session/{id}/title               page title
//    POST   /session/{id}/back|forward|refresh
//    GET    /session/{id}/source              page HTML
//    GET    /session/{id}/screenshot          base64 PNG
//    POST   /session/{id}/element             pehla match
//    POST   /session/{id}/elements            saare match
//    POST   /session/{id}/execute/sync        sync script
//    GET/POST/DELETE /session/{id}/cookie     cookies
//    GET    /session/{id}/window              current handle
//    GET    /session/{id}/window/handles      saare handles
//    POST/DELETE /session/{id}/window         switch / band
//    POST   /session/{id}/timeouts            implicit / pageLoad
//    POST/DELETE /session/{id}/actions        W3C actions / release
// ============================================================

#include <nova/Dusk/WebDriver.hpp>

#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <nova/Dusk/Element.hpp>
#include <nova/Encoding/Base64.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/Http/Client.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Dusk {

namespace {

// W3C ka element id key (spec me tay kiya hua UUID jaisa constant)
const char* const kElementKey = "element-6066-11e4-a52e-4f735466cecf";

// jawab ka thoda sa hissa, error message me daalne ke liye
std::string preview(const std::string& text, std::size_t maxLen = 200)
{
    if (text.size() <= maxLen) return text;
    return text.substr(0, maxLen) + "...";
}

// {"element-6066-...":"abc"} ya purana {"ELEMENT":"abc"} — dono se id nikalo
std::string elementIdFrom(const Json& item)
{
    if (item.isString()) return item.asString();
    if (!item.isObject()) return std::string();

    const Json w3c = item[kElementKey];
    if (w3c.isString()) return w3c.asString();

    const Json legacy = item["ELEMENT"];
    if (legacy.isString()) return legacy.asString();

    return std::string();
}

} // namespace

// ------------------------------------------------------------
//  construction / config
// ------------------------------------------------------------

WebDriver::WebDriver(std::string baseUrl)
    : baseUrl_(std::move(baseUrl))
{
}

void WebDriver::setBaseUrl(const std::string& baseUrl)
{
    baseUrl_ = baseUrl;
}

void WebDriver::setHttpTimeout(int ms)
{
    timeoutMs_ = ms > 0 ? ms : 1;
}

WebDriver& WebDriver::setRetry(int attempts, int delayMs)
{
    retryAttempts_ = attempts > 0 ? attempts : 1;
    retryDelayMs_ = delayMs > 0 ? delayMs : 0;
    return *this;
}

// ------------------------------------------------------------
//  core: ek HTTP round-trip
// ------------------------------------------------------------

std::string WebDriver::sessionPath(const std::string& suffix) const
{
    if (sessionId_.empty()) {
        throw DuskError("Dusk: koi active session nahi — pehle startSession() karo");
    }
    return "/session/" + sessionId_ + suffix;
}

Json WebDriver::requestJson(const std::string& method, const std::string& path,
                            const Json& body, bool withBody) const
{
    // timeout seconds me hi milta hai (Client ka API waisa hi hai)
    const int seconds = (timeoutMs_ + 999) / 1000 > 0 ? (timeoutMs_ + 999) / 1000 : 1;

    // body: GET par kabhi nahi; POST/PUT/PATCH/DELETE par kam se kam {} bhejte hain
    std::string payload;
    if (withBody) payload = body.isNull() ? std::string("{}") : body.dump();

    const int attempts = retryAttempts_ > 0 ? retryAttempts_ : 1;
    Http::ClientResponse res;

    for (int attempt = 0; attempt < attempts; ++attempt) {
        Http::Client client(baseUrl_);
        client.timeout(seconds);
        client.connectTimeout(seconds);
        res = client.request(method, path, payload, "application/json");

        if (!res.hasError()) break;

        // connection-level galti: retry bacha hai to thoda ruk kar phir try karo
        if (attempt + 1 < attempts) {
            if (retryDelayMs_ > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(retryDelayMs_));
            }
            continue;
        }
        throw DuskError("Dusk: WebDriver (" + baseUrl_ + ") se baat nahi ho payi — "
                        + method + " " + path + ": " + res.error(),
                        "connection error");
    }

    // jawab JSON hai?
    Json parsed;
    if (res.body().empty()) {
        parsed = Json::object();
    } else if (!Json::tryParse(res.body(), parsed)) {
        throw DuskError("Dusk: WebDriver ka jawab JSON nahi hai (" + method + " " + path
                        + ", HTTP " + std::to_string(res.status()) + "): "
                        + preview(res.body()));
    }
    lastResponse_ = parsed;

    // aam W3C shape: {"value": ...}
    if (parsed.isObject() && parsed.contains("value")) {
        const Json value = parsed["value"];

        // galti: {"value": {"error": "no such element", "message": "..."}}
        if (value.isObject() && value.contains("error") && value["error"].isString()) {
            const std::string code = value["error"].asString();
            std::string message = code;
            if (value.contains("message") && value["message"].isString()
                && !value["message"].asString().empty()) {
                message = value["message"].asString();
            }
            throw DuskError(message, code);
        }
        return value;
    }

    // "value" hi nahi hai — HTTP status se hi pata chalta hai
    if (res.status() >= 400) {
        throw DuskError("Dusk: WebDriver ne HTTP " + std::to_string(res.status())
                        + " diya (" + method + " " + path + "): " + preview(res.body()));
    }
    return parsed;
}

// ------------------------------------------------------------
//  session
// ------------------------------------------------------------

std::string WebDriver::startSession(const Json& capabilities)
{
    // Server {"capabilities": {...}} maangta hai. Caller seedha
    // {{"browserName","chrome"}} deta hai -> hum alwaysMatch me lapet dete hain.
    Json caps = Json::object();
    if (capabilities.isObject() && !capabilities.empty()) {
        if (capabilities.contains("alwaysMatch") || capabilities.contains("firstMatch")) {
            caps = capabilities;                       // caller ne poora khol ke diya
        } else {
            caps["alwaysMatch"] = capabilities;
        }
    } else if (capabilities.isArray()) {
        caps["firstMatch"] = capabilities;
    }

    Json body = Json::object();
    body["capabilities"] = caps;

    const Json value = requestJson("POST", "/session", body, true);

    std::string sid;
    if (value.isObject() && value.contains("sessionId") && value["sessionId"].isString()) {
        sid = value["sessionId"].asString();
    }
    if (sid.empty()) {
        throw DuskError("Dusk: WebDriver ne sessionId nahi diya: " + preview(value.dump()));
    }

    sessionId_ = sid;
    return sid;
}

void WebDriver::endSession()
{
    if (sessionId_.empty()) return;                    // pehle se koi session nahi

    const std::string id = sessionId_;
    sessionId_.clear();                                // fail ho jaye to bhi session gaya
    requestJson("DELETE", "/session/" + id, Json(), false);
}

Json WebDriver::status()
{
    return requestJson("GET", "/status", Json(), false);
}

Json WebDriver::call(const std::string& method, const std::string& path, const Json& body)
{
    const bool withBody = !body.isNull() || method != "GET";
    return requestJson(method, sessionPath(path), body, withBody);
}

// ------------------------------------------------------------
//  navigation
// ------------------------------------------------------------

void WebDriver::navigate(const std::string& url)
{
    Json body = Json::object();
    body["url"] = url;
    requestJson("POST", sessionPath("/url"), body, true);
}

std::string WebDriver::url() const
{
    const Json value = requestJson("GET", sessionPath("/url"), Json(), false);
    return value.isString() ? value.asString() : std::string();
}

std::string WebDriver::title() const
{
    const Json value = requestJson("GET", sessionPath("/title"), Json(), false);
    return value.isString() ? value.asString() : std::string();
}

void WebDriver::back()
{
    requestJson("POST", sessionPath("/back"), Json(), true);
}

void WebDriver::forward()
{
    requestJson("POST", sessionPath("/forward"), Json(), true);
}

void WebDriver::refresh()
{
    requestJson("POST", sessionPath("/refresh"), Json(), true);
}

std::string WebDriver::source() const
{
    const Json value = requestJson("GET", sessionPath("/source"), Json(), false);
    return value.isString() ? value.asString() : std::string();
}

std::string WebDriver::screenshotBase64() const
{
    const Json value = requestJson("GET", sessionPath("/screenshot"), Json(), false);
    return value.isString() ? value.asString() : std::string();
}

void WebDriver::saveScreenshot(const std::string& path) const
{
    const std::string encoded = screenshotBase64();
    std::string bytes;
    try {
        bytes = Base64::decode(encoded);
    } catch (const std::exception& e) {
        throw DuskError(std::string("Dusk: screenshot ka base64 kharab hai — ") + e.what());
    }
    try {
        FileSystem::writeAll(path, bytes);
    } catch (const std::exception& e) {
        throw DuskError(std::string("Dusk: screenshot save nahi hui (") + path + ") — " + e.what());
    }
}

// ------------------------------------------------------------
//  elements
// ------------------------------------------------------------

std::vector<std::string> WebDriver::elementIds(const Selector& selector)
{
    // any() me kai alternative hote hain: jo pehla match de, wahi final
    const std::vector<Selector::Alternative>& alts = selector.alternatives();
    for (const Selector::Alternative& alt : alts) {
        Json body = Json::object();
        body["using"] = alt.using_;
        body["value"] = alt.value;

        const Json value = requestJson("POST", sessionPath("/elements"), body, true);

        std::vector<std::string> ids;
        if (value.isArray()) {
            const std::vector<Json> list = value.getArray();
            for (const Json& item : list) {
                const std::string id = elementIdFrom(item);
                if (!id.empty()) ids.push_back(id);
            }
        }
        if (!ids.empty()) return ids;
    }
    return std::vector<std::string>();
}

std::string WebDriver::elementId(const Selector& selector) const
{
    const std::vector<Selector::Alternative>& alts = selector.alternatives();
    std::string lastMessage;                           // debug ke liye server ka aakhri message
    for (const Selector::Alternative& alt : alts) {
        Json body = Json::object();
        body["using"] = alt.using_;
        body["value"] = alt.value;

        try {
            const Json value = requestJson("POST", sessionPath("/element"), body, true);
            const std::string id = elementIdFrom(value);
            if (!id.empty()) return id;
        } catch (const DuskError& e) {
            // is alternative par nahi mila -> agla try karo
            if (e.errorCode() == "no such element") {
                lastMessage = e.what();
                continue;
            }
            throw;                                     // baaki galtiyan aage bhej do
        }
    }
    std::string message = "Dusk: koi element nahi mila — " + selector.toString();
    if (!lastMessage.empty()) message += " (" + lastMessage + ")";
    throw DuskError(message, "no such element");
}

Element WebDriver::element(const Selector& selector)
{
    return Element(this, elementId(selector));
}

Element WebDriver::elementById(const std::string& elementId)
{
    return Element(this, elementId);
}

std::vector<Element> WebDriver::elements(const Selector& selector)
{
    std::vector<Element> out;
    const std::vector<std::string> ids = elementIds(selector);
    out.reserve(ids.size());
    for (const std::string& id : ids) out.push_back(Element(this, id));
    return out;
}

bool WebDriver::exists(const Selector& selector)
{
    try {
        elementId(selector);
        return true;
    } catch (const DuskError& e) {
        if (e.errorCode() == "no such element") return false;
        throw;
    }
}

// ------------------------------------------------------------
//  script
// ------------------------------------------------------------

Json WebDriver::execute(const std::string& script, const std::vector<Json>& args)
{
    Json body = Json::object();
    body["script"] = script;
    body["args"] = Json(args);
    return requestJson("POST", sessionPath("/execute/sync"), body, true);
}

Json WebDriver::execute(const std::string& script, const Json& argsArray)
{
    std::vector<Json> args;
    if (argsArray.isArray()) args = argsArray.getArray();
    return execute(script, args);
}

// ------------------------------------------------------------
//  cookies
// ------------------------------------------------------------

std::vector<Json> WebDriver::cookies()
{
    const Json value = requestJson("GET", sessionPath("/cookie"), Json(), false);
    if (value.isArray()) return value.getArray();
    return std::vector<Json>();
}

void WebDriver::setCookie(const Json& cookie)
{
    Json body = Json::object();
    body["cookie"] = cookie;
    requestJson("POST", sessionPath("/cookie"), body, true);
}

void WebDriver::deleteCookies()
{
    requestJson("DELETE", sessionPath("/cookie"), Json(), false);
}

// ------------------------------------------------------------
//  windows
// ------------------------------------------------------------

std::string WebDriver::windowHandle()
{
    const Json value = requestJson("GET", sessionPath("/window"), Json(), false);
    return value.isString() ? value.asString() : std::string();
}

std::vector<std::string> WebDriver::windowHandles()
{
    const Json value = requestJson("GET", sessionPath("/window/handles"), Json(), false);
    std::vector<std::string> out;
    if (value.isArray()) {
        const std::vector<Json> list = value.getArray();
        for (const Json& item : list) {
            if (item.isString()) out.push_back(item.asString());
        }
    }
    return out;
}

void WebDriver::switchToWindow(const std::string& handle)
{
    Json body = Json::object();
    body["handle"] = handle;
    requestJson("POST", sessionPath("/window"), body, true);
}

void WebDriver::closeWindow()
{
    requestJson("DELETE", sessionPath("/window"), Json(), false);
}

// ------------------------------------------------------------
//  timeouts
// ------------------------------------------------------------

void WebDriver::setImplicitWait(int ms)
{
    Json body = Json::object();
    body["implicit"] = ms;
    requestJson("POST", sessionPath("/timeouts"), body, true);
}

void WebDriver::setPageLoadTimeout(int ms)
{
    Json body = Json::object();
    body["pageLoad"] = ms;
    requestJson("POST", sessionPath("/timeouts"), body, true);
}

// ------------------------------------------------------------
//  W3C actions — pointer move (hover inhi par bana hai)
// ------------------------------------------------------------

void WebDriver::pointerMove(int x, int y)
{
    Json move = Json::object();
    move["type"] = "pointerMove";
    move["duration"] = 0;
    move["x"] = x;
    move["y"] = y;

    Json params = Json::object();
    params["pointerType"] = "mouse";

    Json source = Json::object();
    source["type"] = "pointer";
    source["id"] = "mouse";
    source["parameters"] = params;
    source["actions"] = Json::array({move});

    Json body = Json::object();
    body["actions"] = Json::array({source});
    requestJson("POST", sessionPath("/actions"), body, true);
}

void WebDriver::pointerMoveTo(const std::string& elementId)
{
    // origin = element ka W3C reference, x/y 0 = element ka beech
    Json origin = Json::object();
    origin[kElementKey] = elementId;

    Json move = Json::object();
    move["type"] = "pointerMove";
    move["duration"] = 0;
    move["origin"] = origin;
    move["x"] = 0;
    move["y"] = 0;

    Json params = Json::object();
    params["pointerType"] = "mouse";

    Json source = Json::object();
    source["type"] = "pointer";
    source["id"] = "mouse";
    source["parameters"] = params;
    source["actions"] = Json::array({move});

    Json body = Json::object();
    body["actions"] = Json::array({source});
    requestJson("POST", sessionPath("/actions"), body, true);
}

void WebDriver::actionsRelease()
{
    // W3C "Release Actions" = DELETE /session/{id}/actions
    requestJson("DELETE", sessionPath("/actions"), Json(), false);
}

} // namespace Dusk
} // namespace nova
