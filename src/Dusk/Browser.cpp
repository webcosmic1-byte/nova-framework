// ============================================================
//  src/Dusk/Browser.cpp — nova::Dusk::Browser (fluent Dusk-style API)
//
//  Yahan sirf high-level kaam hai: navigate, interact, wait, assert.
//  Asli WebDriver protocol baat WebDriver class karti hai (agent-1 ka file),
//  aur failure par screenshot + source yahi file save karti hai.
// ============================================================

#include <nova/Dusk/Browser.hpp>

#include <nova/Encoding/Base64.hpp>
#include <nova/File/Directory.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <map>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace nova {
namespace Dusk {

namespace {

// ---- chhote string helpers ----

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string& text, const std::string& suffix)
{
    return text.size() >= suffix.size()
           && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// "%20" / "+" wale query values ko asli text me badlo
std::string percentDecode(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '+') {
            out.push_back(' ');
        } else if (c == '%' && i + 2 < text.size()) {
            const std::string hex = text.substr(i + 1, 2);
            int value = 0;
            bool ok = true;
            for (std::size_t k = 0; k < hex.size(); ++k) {
                const char h = hex[k];
                value *= 16;
                if (h >= '0' && h <= '9') value += h - '0';
                else if (h >= 'a' && h <= 'f') value += 10 + (h - 'a');
                else if (h >= 'A' && h <= 'F') value += 10 + (h - 'A');
                else ok = false;
            }
            if (ok) {
                out.push_back(static_cast<char>(value));
                i += 2;
            } else {
                out.push_back(c);
            }
        } else {
            out.push_back(c);
        }
    }
    return out;
}

// "http://host:8000/login?x=1#top" -> "/login"
std::string pathOf(const std::string& url)
{
    std::string rest = url;
    const std::size_t scheme = rest.find("://");
    if (scheme != std::string::npos) {
        const std::size_t slash = rest.find('/', scheme + 3);
        rest = (slash == std::string::npos) ? std::string("/") : rest.substr(slash);
    }
    const std::size_t hash = rest.find('#');
    if (hash != std::string::npos) rest = rest.substr(0, hash);
    const std::size_t question = rest.find('?');
    if (question != std::string::npos) rest = rest.substr(0, question);
    if (rest.empty()) return "/";
    if (rest[0] != '/') rest.insert(rest.begin(), '/');
    return rest;
}

// URL ka query part -> key/value map (decoded)
std::map<std::string, std::string> parseQuery(const std::string& url)
{
    std::map<std::string, std::string> out;
    const std::size_t question = url.find('?');
    if (question == std::string::npos) return out;
    std::string query = url.substr(question + 1);
    const std::size_t hash = query.find('#');
    if (hash != std::string::npos) query = query.substr(0, hash);

    std::size_t pos = 0;
    while (pos <= query.size()) {
        std::size_t amp = query.find('&', pos);
        if (amp == std::string::npos) amp = query.size();
        const std::string pair = query.substr(pos, amp - pos);
        if (!pair.empty()) {
            const std::size_t equal = pair.find('=');
            if (equal == std::string::npos) {
                out[percentDecode(pair)] = std::string();
            } else {
                out[percentDecode(pair.substr(0, equal))] = percentDecode(pair.substr(equal + 1));
            }
        }
        if (amp >= query.size()) break;
        pos = amp + 1;
    }
    return out;
}

// "btn btn-primary" me "btn" hai?
bool hasClassToken(const std::string& classes, const std::string& token)
{
    std::size_t pos = 0;
    while (pos <= classes.size()) {
        std::size_t end = classes.find_first_of(" \t\n\r", pos);
        if (end == std::string::npos) end = classes.size();
        if (classes.compare(pos, end - pos, token) == 0 && (end - pos) == token.size()) return true;
        if (end >= classes.size()) break;
        pos = end + 1;
    }
    return false;
}

// file naam ke liye safe label ("assertSee: text" -> "assertSee-text")
std::string sanitizeLabel(const std::string& label)
{
    std::string out;
    for (std::size_t i = 0; i < label.size() && out.size() < 40; ++i) {
        const char c = label[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                        || c == '-' || c == '_' || c == '.';
        out.push_back(ok ? c : '-');
    }
    if (out.empty()) out = "failure";
    return out;
}

// W3C element reference (execute ke args me element bhejne ke liye)
Json elementRefJson(const std::string& elementId)
{
    return Json::object({{"element-6066-11e4-a52e-4f735466cecf", Json(elementId)}});
}

// parent folder nikaalo ("a/b/c.png" -> "a/b")
std::string dirOf(const std::string& path)
{
    const std::size_t slash = path.find_last_of("/\\");
    if (slash == std::string::npos) return std::string();
    return path.substr(0, slash);
}

} // namespace

// ============================================================
//  banawat
// ============================================================

Browser::Browser(WebDriver driver, std::string baseUrl)
    : driver_(std::make_shared<WebDriver>(std::move(driver))), baseUrl_(std::move(baseUrl)) {}

Browser::Browser(std::shared_ptr<WebDriver> driver, std::string baseUrl)
    : driver_(std::move(driver)), baseUrl_(std::move(baseUrl)) {}

Browser Browser::attach(WebDriver& driver, std::string baseUrl)
{
    // malik caller hai — isliye deleter kuch nahi karta
    std::shared_ptr<WebDriver> shared(&driver, [](WebDriver*) {});
    return Browser(shared, std::move(baseUrl));
}

Json Browser::capabilitiesFor(const BrowserOptions& options)
{
    Json args = Json::array();
    if (options.headless) args.pushBack(Json("--headless=new"));
    args.pushBack(Json("--window-size=" + std::to_string(options.width) + ","
                       + std::to_string(options.height)));
    args.pushBack(Json("--no-sandbox"));
    args.pushBack(Json("--disable-dev-shm-usage"));
    for (std::size_t i = 0; i < options.args.size(); ++i) args.pushBack(Json(options.args[i]));

    // firefox ko moz:firefoxOptions chahiye, chrome/baaki ko goog:chromeOptions
    const std::string vendorKey = options.browser == "firefox" ? "moz:firefoxOptions"
                                                              : "goog:chromeOptions";
    Json vendor = Json::object();
    vendor["args"] = args;

    Json alwaysMatch = Json::object();
    alwaysMatch["browserName"] = Json(options.browser);
    alwaysMatch[vendorKey] = vendor;

    Json capabilities = Json::object();
    capabilities["alwaysMatch"] = alwaysMatch;
    capabilities["firstMatch"] = Json::array({Json::object()});

    Json body = Json::object();
    body["capabilities"] = capabilities;
    return body;
}

Browser Browser::open(WebDriver& driver, const BrowserOptions& options)
{
    std::shared_ptr<WebDriver> shared(&driver, [](WebDriver*) {});
    Browser browser(shared, std::string());
    browser.options_ = options;

    driver.setHttpTimeout(options.httpTimeoutMs);
    // capabilitiesFor() poora W3C session body {"capabilities":{...}} deta hai,
    // par WebDriver::startSession() khud hi {"capabilities": ...} lapet deta hai —
    // isliye usko andar wala object hi bhejte hain (warna double wrap ho jayega).
    driver.startSession(capabilitiesFor(options)["capabilities"]);
    driver.setImplicitWait(options.implicitWaitMs);
    return browser;
}

Browser::~Browser()
{
    if (closed_ || !driver_) return;
    try {
        if (driver_->hasSession()) driver_->endSession();
    } catch (...) {
        // destructor se exception bahar nahi jaani chahiye
    }
}

Browser::Browser(Browser&& other) noexcept
    : driver_(std::move(other.driver_)),
      baseUrl_(std::move(other.baseUrl_)),
      options_(std::move(other.options_)),
      closed_(other.closed_),
      artifactSeq_(other.artifactSeq_)
{
    other.closed_ = true;
}

Browser& Browser::operator=(Browser&& other) noexcept
{
    if (this == &other) return *this;
    driver_ = std::move(other.driver_);
    baseUrl_ = std::move(other.baseUrl_);
    options_ = std::move(other.options_);
    closed_ = other.closed_;
    artifactSeq_ = other.artifactSeq_;
    other.closed_ = true;
    return *this;
}

// ============================================================
//  config / driver
// ============================================================

Browser& Browser::setOptions(const BrowserOptions& options)
{
    options_ = options;
    return *this;
}

Browser& Browser::setBaseUrl(const std::string& baseUrl)
{
    baseUrl_ = baseUrl;
    return *this;
}

Browser& Browser::retry(int attempts, int delayMs)
{
    wd().setRetry(attempts, delayMs);
    return *this;
}

WebDriver& Browser::wd()
{
    if (!driver_) throw DuskError("nova::Dusk: Browser ke paas koi WebDriver nahi hai", "no-driver");
    return *driver_;
}

WebDriver& Browser::driver() { return wd(); }

const WebDriver& Browser::driver() const
{
    return const_cast<Browser*>(this)->wd();
}

bool Browser::hasSession() const
{
    return driver_ && driver_->hasSession();
}

bool Browser::isOpen() const { return !closed_ && hasSession(); }

std::string Browser::resolveUrl(const std::string& url) const
{
    if (url.empty()) return baseUrl_;
    if (startsWith(url, "http://") || startsWith(url, "https://") || startsWith(url, "data:")
        || startsWith(url, "about:")) {
        return url;
    }
    if (baseUrl_.empty()) return url;

    std::string base = baseUrl_;
    while (!base.empty() && base[base.size() - 1] == '/') base.erase(base.size() - 1);
    std::string tail = url;
    while (!tail.empty() && tail[0] == '/') tail.erase(tail.begin());
    if (tail.empty()) return base + "/";
    return base + "/" + tail;
}

// ============================================================
//  artifacts (failure screenshot + source)
// ============================================================

bool Browser::ensureDir(const std::string& dir) const
{
    if (dir.empty()) return true;
    Directory directory(dir);
    if (directory.exists()) return true;
    return directory.createAll();
}

std::string Browser::artifactStem(const std::string& label)
{
    const int n = ++artifactSeq_;
    const std::string dir = options_.screenshotDir.empty() ? std::string(".") : options_.screenshotDir;
    return dir + "/" + sanitizeLabel(label) + "-" + std::to_string(n);
}

void Browser::captureArtifacts(const std::string& label, std::string& outScreenshot,
                               std::string& outSource)
{
    outScreenshot.clear();
    outSource.clear();
    if (!options_.screenshotOnFailure) return;
    if (!driver_) return;

    ensureDir(options_.screenshotDir);
    const std::string stem = artifactStem(label);

    // (a) screenshot — driver se base64 aata hai, WebDriver khud file likh deta hai
    try {
        const std::string png = stem + ".png";
        driver_->saveScreenshot(png);
        std::ifstream check(png, std::ios::binary);
        if (check.good()) outScreenshot = png;
    } catch (...) {
        // screenshot na bane to bhi assertion ka message jaana chahiye
    }

    // (b) page source — HTML file me
    try {
        const std::string html = source();
        const std::string file = stem + ".html";
        std::ofstream out(file, std::ios::binary);
        if (out) {
            out << html;
            out.flush();
            if (out.good()) outSource = file;
        }
    } catch (...) {
        // source na mile to bhi koi baat nahi
    }
}

[[noreturn]] void Browser::failNow(const std::string& label, const std::string& message)
{
    std::string png;
    std::string html;
    captureArtifacts(label, png, html);

    std::string text = "nova::Dusk assertion failed: " + message;
    if (!png.empty()) text += "\n  screenshot: " + png;
    if (!html.empty()) text += "\n  source:     " + html;
    if (png.empty() && html.empty() && options_.screenshotOnFailure) {
        text += "\n  (screenshot/source save nahi ho paya)";
    }
    throw AssertionFailed(text, png, html);
}

[[noreturn]] void Browser::timeoutNow(const std::string& label, const std::string& message)
{
    std::string png;
    std::string html;
    captureArtifacts(label, png, html);

    std::string text = "nova::Dusk timeout: " + message;
    if (!png.empty()) text += "\n  screenshot: " + png;
    if (!html.empty()) text += "\n  source:     " + html;
    throw DuskError(text, "timeout");
}

// ============================================================
//  navigation
// ============================================================

Browser& Browser::visit(const std::string& url)
{
    wd().navigate(resolveUrl(url));
    return *this;
}

Browser& Browser::visit(Page& page)
{
    return visit(page.url());
}

Browser& Browser::assert(Page& page)
{
    visit(page);
    page.assert(*this);
    return *this;
}

std::string Browser::url() const { return const_cast<Browser*>(this)->wd().url(); }

std::string Browser::title() const { return const_cast<Browser*>(this)->wd().title(); }

Browser& Browser::back()
{
    wd().back();
    return *this;
}

Browser& Browser::forward()
{
    wd().forward();
    return *this;
}

Browser& Browser::refresh()
{
    wd().refresh();
    return *this;
}

Browser& Browser::close()
{
    if (driver_ && driver_->hasSession()) driver_->endSession();
    closed_ = true;
    return *this;
}

Browser& Browser::quit() { return close(); }

// ============================================================
//  interaction
// ============================================================

Element Browser::elementOrFail(const Selector& selector, const std::string& label)
{
    try {
        return wd().element(selector);
    } catch (const DuskError& error) {
        failNow(label, label + ": element nahi mila — " + selector.toString() + " (" + error.what()
                          + ")");
    }
    return Element();   // yahan tak kabhi nahi pahunchte (failNow throw karta hai)
}

// element ka value() — fail hone par screenshot ke saath AssertionFailed
std::string Browser::valueOf(const Selector& selector, const std::string& label)
{
    return elementOrFail(selector, label).value();
}

Browser& Browser::click(const Selector& selector)
{
    elementOrFail(selector, "click").click();
    return *this;
}

Browser& Browser::type(const Selector& selector, const std::string& text)
{
    Element element = elementOrFail(selector, "type");
    element.clear();
    element.type(text);
    return *this;
}

Browser& Browser::append(const Selector& selector, const std::string& text)
{
    elementOrFail(selector, "append").type(text);
    return *this;
}

Browser& Browser::clear(const Selector& selector)
{
    elementOrFail(selector, "clear").clear();
    return *this;
}

Browser& Browser::press(const Selector& selector)
{
    elementOrFail(selector, "press").click();
    return *this;
}

Browser& Browser::submit(const Selector& selector)
{
    elementOrFail(selector, "submit").submit();
    return *this;
}

Browser& Browser::select(const Selector& selector, const std::string& value)
{
    // Part 1 ka Element::select() andar ke <option> ko dhoondhta hai
    // (POST /element/{eid}/element) — par Browser ka contract ek hi
    // execute/sync call hai jo option ko value ya visible text se chunta hai.
    // Isliye seedha JS se select karte hain (element ref args[0] me jaata hai).
    Element element = elementOrFail(selector, "select");
    const std::string js =
        "var el = arguments[0];"
        "var want = String(arguments[1]);"
        "if (!el || !el.options) { return null; }"
        "for (var i = 0; i < el.options.length; i++) {"
        "  var option = el.options[i];"
        "  if (option.value === want || (option.text || '').trim() === want) {"
        "    el.selectedIndex = i;"
        "    el.dispatchEvent(new Event('input', {bubbles: true}));"
        "    el.dispatchEvent(new Event('change', {bubbles: true}));"
        "    return option.value;"
        "  }"
        "}"
        "return null;";
    wd().execute(js, Json::array({elementRefJson(element.id()), Json(value)}));
    return *this;
}

Browser& Browser::attach(const Selector& selector, const std::string& filePath)
{
    elementOrFail(selector, "attach").attach(filePath);
    return *this;
}

Browser& Browser::check(const Selector& selector)
{
    Element element = elementOrFail(selector, "check");
    if (!element.isSelected()) element.click();
    return *this;
}

Browser& Browser::uncheck(const Selector& selector)
{
    Element element = elementOrFail(selector, "uncheck");
    if (element.isSelected()) element.click();
    return *this;
}

Browser& Browser::hover(const Selector& selector)
{
    // Part 1 ka Element::hover() sirf pointer move (POST /actions) karta hai;
    // Browser ka contract hover ke baad actions release (DELETE /actions) bhi
    // maangta hai, isliye wo yahan call site par hi kar dete hain.
    elementOrFail(selector, "hover").hover();
    wd().actionsRelease();
    return *this;
}

Browser& Browser::scrollTo(const Selector& selector)
{
    elementOrFail(selector, "scrollTo").scrollIntoView();
    return *this;
}

Browser& Browser::keys(const std::string& text)
{
    const std::string js =
        "var el = document.activeElement || document.body;"
        "if (!el) { return null; }"
        "if (typeof el.value === 'string') { el.value = el.value + arguments[0]; }"
        "else { el.textContent = (el.textContent || '') + arguments[0]; }"
        "el.dispatchEvent(new Event('input', {bubbles: true}));"
        "el.dispatchEvent(new Event('keyup', {bubbles: true}));"
        "return el.value;";
    wd().execute(js, Json::array({Json(text)}));
    return *this;
}

Json Browser::script(const std::string& js, const Json& args) { return wd().execute(js, args); }

Element Browser::element(const Selector& selector) { return wd().element(selector); }

std::vector<Element> Browser::elements(const Selector& selector)
{
    return wd().elements(selector);
}

bool Browser::exists(const Selector& selector)
{
    try {
        return wd().exists(selector);
    } catch (const DuskError&) {
        return false;
    }
}

std::size_t Browser::count(const Selector& selector)
{
    try {
        return wd().elementIds(selector).size();
    } catch (const DuskError&) {
        return 0;
    }
}

// ============================================================
//  reading
// ============================================================

std::string Browser::text(const Selector& selector)
{
    return elementOrFail(selector, "text").text();
}

std::string Browser::value(const Selector& selector)
{
    return elementOrFail(selector, "value").value();
}

std::string Browser::attribute(const Selector& selector, const std::string& name)
{
    return elementOrFail(selector, "attribute").attribute(name);
}

std::string Browser::source() { return wd().source(); }

std::string Browser::bodyText()
{
    try {
        return wd().element(Selector::tag("body")).text();
    } catch (const DuskError&) {
        return std::string();
    }
}

// ============================================================
//  waiting
// ============================================================

bool Browser::waitForCondition(const std::function<bool()>& predicate, int timeoutMs,
                               int intervalMs)
{
    const int limit = timeoutMs < 0 ? 0 : timeoutMs;
    const int step = intervalMs < 1 ? 1 : intervalMs;
    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(limit);

    for (;;) {
        bool ok = false;
        try {
            ok = predicate();
        } catch (const DuskError&) {
            ok = false;   // element abhi nahi mila — agli poll tak ruk jao
        }
        if (ok) return true;
        if (std::chrono::steady_clock::now() >= deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(step));
    }
}

Browser& Browser::waitFor(const Selector& selector, int timeoutMs)
{
    if (!waitForCondition([this, &selector] { return wd().exists(selector); }, timeoutMs, 100)) {
        timeoutNow("wait-for", "waitFor: " + selector.toString() + " " + std::to_string(timeoutMs)
                                  + " ms tak page par nahi aaya");
    }
    return *this;
}

Browser& Browser::waitForText(const Selector& selector, const std::string& text, int timeoutMs)
{
    if (!waitForCondition([this, &selector, &text] {
                              return wd().element(selector).text().find(text) != std::string::npos;
                          },
                          timeoutMs, 100)) {
        timeoutNow("wait-for-text",
                   "waitForText: " + selector.toString() + " ka text me \"" + text + "\" "
                       + std::to_string(timeoutMs) + " ms tak nahi aaya");
    }
    return *this;
}

Browser& Browser::waitForLink(const std::string& text, int timeoutMs)
{
    const Selector link = Selector::linkText(text);
    if (!waitForCondition([this, &link] { return wd().exists(link); }, timeoutMs, 100)) {
        timeoutNow("wait-for-link", "waitForLink: \"" + text + "\" wala link " + std::to_string(timeoutMs)
                                        + " ms tak nahi aaya");
    }
    return *this;
}

Browser& Browser::waitUntilMissing(const Selector& selector, int timeoutMs)
{
    if (!waitForCondition([this, &selector] { return !wd().exists(selector); }, timeoutMs, 100)) {
        timeoutNow("wait-until-missing", "waitUntilMissing: " + selector.toString() + " " 
                                             + std::to_string(timeoutMs) + " ms tak page par pada hua hai");
    }
    return *this;
}

Browser& Browser::waitUntilGone(const Selector& selector, int timeoutMs)
{
    return waitUntilMissing(selector, timeoutMs);
}

Browser& Browser::waitUntil(const std::function<bool()>& predicate, int timeoutMs, int intervalMs)
{
    if (!waitForCondition(predicate, timeoutMs, intervalMs)) {
        timeoutNow("wait-until", "waitUntil: " + std::to_string(timeoutMs)
                                     + " ms me condition true nahi hui");
    }
    return *this;
}

Browser& Browser::pause(int ms)
{
    if (ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    return *this;
}

// ============================================================
//  assertions
// ============================================================

Browser& Browser::assertSee(const std::string& text)
{
    if (source().find(text) == std::string::npos) {
        failNow("assert-see", "assertSee: page source me \"" + text + "\" nahi mila");
    }
    return *this;
}

Browser& Browser::assertDontSee(const std::string& text)
{
    if (source().find(text) != std::string::npos) {
        failNow("assert-dont-see", "assertDontSee: page source me \"" + text + "\" mil gaya");
    }
    return *this;
}

Browser& Browser::assertSeeText(const std::string& text)
{
    if (bodyText().find(text) == std::string::npos) {
        failNow("assert-see-text", "assertSeeText: page ke visible text me \"" + text
                                       + "\" nahi mila");
    }
    return *this;
}

Browser& Browser::assertDontSeeText(const std::string& text)
{
    if (bodyText().find(text) != std::string::npos) {
        failNow("assert-dont-see-text", "assertDontSeeText: page ke visible text me \"" + text
                                            + "\" mil gaya");
    }
    return *this;
}

Browser& Browser::assertSeeInOrder(const std::vector<std::string>& texts)
{
    const std::string html = source();
    std::size_t from = 0;
    for (std::size_t i = 0; i < texts.size(); ++i) {
        const std::size_t at = html.find(texts[i], from);
        if (at == std::string::npos) {
            failNow("assert-see-in-order", "assertSeeInOrder: \"" + texts[i]
                                               + "\" (index " + std::to_string(i)
                                               + ") source me is order me nahi mila");
        }
        from = at + texts[i].size();
    }
    return *this;
}

Browser& Browser::assertTitle(const std::string& text)
{
    const std::string actual = title();
    if (actual != text) {
        failNow("assert-title", "assertTitle: title \"" + actual + "\" hai, \"" + text
                                    + "\" hona chahiye tha");
    }
    return *this;
}

Browser& Browser::assertTitleContains(const std::string& text)
{
    const std::string actual = title();
    if (actual.find(text) == std::string::npos) {
        failNow("assert-title-contains", "assertTitleContains: title \"" + actual + "\" me \""
                                             + text + "\" nahi hai");
    }
    return *this;
}

Browser& Browser::assertUrlIs(const std::string& url)
{
    const std::string actual = this->url();
    const std::string expected = resolveUrl(url);
    if (actual != expected) {
        failNow("assert-url-is", "assertUrlIs: URL \"" + actual + "\" hai, \"" + expected
                                     + "\" hona chahiye tha");
    }
    return *this;
}

Browser& Browser::assertPathIs(const std::string& path)
{
    const std::string actual = pathOf(this->url());
    const std::string expected = pathOf(path);
    if (actual != expected) {
        failNow("assert-path-is", "assertPathIs: path \"" + actual + "\" hai, \"" + expected
                                      + "\" hona chahiye tha");
    }
    return *this;
}

Browser& Browser::assertPathBeginsWith(const std::string& prefix)
{
    const std::string actual = pathOf(this->url());
    const std::string expected = pathOf(prefix);
    if (!startsWith(actual, expected)) {
        failNow("assert-path-begins-with", "assertPathBeginsWith: path \"" + actual + "\" \"" + expected
                                               + "\" se shuru nahi hota");
    }
    return *this;
}

Browser& Browser::assertQueryStringHas(const std::string& key, const std::string& value)
{
    const std::map<std::string, std::string> query = parseQuery(this->url());
    const std::map<std::string, std::string>::const_iterator it = query.find(key);
    if (it == query.end()) {
        failNow("assert-query-string-has", "assertQueryStringHas: URL me \"" + key
                                               + "\" query parameter nahi hai (" + this->url() + ")");
    }
    if (!value.empty() && it->second != value) {
        failNow("assert-query-string-has", "assertQueryStringHas: \"" + key + "\" ka value \""
                                               + it->second + "\" hai, \"" + value
                                               + "\" hona chahiye tha");
    }
    return *this;
}

Browser& Browser::assertVisible(const Selector& selector)
{
    Element element = elementOrFail(selector, "assert-visible");
    if (!element.isDisplayed()) {
        failNow("assert-visible", "assertVisible: " + selector.toString() + " dikh nahi raha");
    }
    return *this;
}

Browser& Browser::assertMissing(const Selector& selector)
{
    if (exists(selector)) {
        failNow("assert-missing", "assertMissing: " + selector.toString() + " page par maujood hai");
    }
    return *this;
}

Browser& Browser::assertPresent(const Selector& selector)
{
    if (!exists(selector)) {
        failNow("assert-present", "assertPresent: " + selector.toString() + " page par nahi mila");
    }
    return *this;
}

Browser& Browser::assertChecked(const Selector& selector)
{
    Element element = elementOrFail(selector, "assert-checked");
    if (!element.isSelected()) {
        failNow("assert-checked", "assertChecked: " + selector.toString() + " checked nahi hai");
    }
    return *this;
}

Browser& Browser::assertNotChecked(const Selector& selector)
{
    Element element = elementOrFail(selector, "assert-not-checked");
    if (element.isSelected()) {
        failNow("assert-not-checked", "assertNotChecked: " + selector.toString() + " checked hai");
    }
    return *this;
}

Browser& Browser::assertSelected(const Selector& selector, const std::string& value)
{
    const std::string actual = valueOf(selector, "assert-selected");
    if (actual != value) {
        failNow("assert-selected", "assertSelected: " + selector.toString() + " ka value \"" + actual
                                       + "\" hai, \"" + value + "\" hona chahiye tha");
    }
    return *this;
}

Browser& Browser::assertInputValue(const Selector& selector, const std::string& value)
{
    const std::string actual = valueOf(selector, "assert-input-value");
    if (actual != value) {
        failNow("assert-input-value", "assertInputValue: " + selector.toString() + " ka value \""
                                          + actual + "\" hai, \"" + value + "\" hona chahiye tha");
    }
    return *this;
}

Browser& Browser::assertAttribute(const Selector& selector, const std::string& name,
                                  const std::string& value)
{
    Element element = elementOrFail(selector, "assert-attribute");
    const std::string actual = element.attribute(name);
    if (actual != value) {
        failNow("assert-attribute", "assertAttribute: " + selector.toString() + " ka " + name
                                        + "=\"" + actual + "\" hai, \"" + value
                                        + "\" hona chahiye tha");
    }
    return *this;
}

Browser& Browser::assertHasClass(const Selector& selector, const std::string& cls)
{
    Element element = elementOrFail(selector, "assert-has-class");
    const std::string classes = element.attribute("class");
    if (!hasClassToken(classes, cls)) {
        failNow("assert-has-class", "assertHasClass: " + selector.toString() + " par \"" + cls
                                        + "\" class nahi hai (class=\"" + classes + "\")");
    }
    return *this;
}

Browser& Browser::assertEnabled(const Selector& selector)
{
    Element element = elementOrFail(selector, "assert-enabled");
    if (!element.isEnabled()) {
        failNow("assert-enabled", "assertEnabled: " + selector.toString() + " disabled hai");
    }
    return *this;
}

Browser& Browser::assertDisabled(const Selector& selector)
{
    Element element = elementOrFail(selector, "assert-disabled");
    if (element.isEnabled()) {
        failNow("assert-disabled", "assertDisabled: " + selector.toString() + " enabled hai");
    }
    return *this;
}

Browser& Browser::assertSourceHas(const std::string& text)
{
    if (source().find(text) == std::string::npos) {
        failNow("assert-source-has", "assertSourceHas: page source me \"" + text + "\" nahi mila");
    }
    return *this;
}

Browser& Browser::assertSourceMissing(const std::string& text)
{
    if (source().find(text) != std::string::npos) {
        failNow("assert-source-missing", "assertSourceMissing: page source me \"" + text
                                             + "\" mil gaya");
    }
    return *this;
}

Browser& Browser::assertScript(const std::string& js, const Json& expected)
{
    const Json actual = wd().execute(js);
    if (actual.dump() != expected.dump()) {
        failNow("assert-script", "assertScript: script ka result " + actual.dump() + " hai, "
                                     + expected.dump() + " hona chahiye tha");
    }
    return *this;
}

// ============================================================
//  screenshots
// ============================================================

std::string Browser::screenshot(const std::string& name)
{
    ensureDir(options_.screenshotDir);
    const std::string dir = options_.screenshotDir.empty() ? std::string(".") : options_.screenshotDir;
    std::string file = dir + "/" + sanitizeLabel(name);
    if (!endsWith(file, ".png")) file += ".png";
    wd().saveScreenshot(file);
    return file;
}

std::string Browser::saveScreenshotTo(const std::string& path)
{
    const std::string dir = dirOf(path);
    if (!dir.empty()) ensureDir(dir);
    wd().saveScreenshot(path);
    return path;
}

// ============================================================
//  Live-aware helpers
// ============================================================

namespace {

// component ka CSS selector: [wire:name="counter"] (colon escaped)
Selector liveNameSelector(const std::string& name)
{
    return Selector::css("[wire\\:name=\"" + name + "\"]");
}

} // namespace

Browser& Browser::assertLiveComponent(const std::string& name)
{
    const Selector selector = liveNameSelector(name);
    if (!exists(selector)) {
        failNow("assert-live-component",
                "assertLiveComponent: page par wire:name=\"" + name + "\" wala Live component nahi mila");
    }
    return *this;
}

Browser& Browser::assertLiveSnapshotValid(const std::string& name)
{
    const Selector selector = name.empty() ? Selector::css("[wire\\:snapshot]") : liveNameSelector(name);
    std::string raw;
    try {
        raw = wd().element(selector).attribute("wire:snapshot");
    } catch (const DuskError& error) {
        failNow("assert-live-snapshot", std::string("assertLiveSnapshotValid: ") + error.what());
    }
    if (raw.empty()) {
        failNow("assert-live-snapshot",
                "assertLiveSnapshotValid: " + selector.toString() + " par wire:snapshot attribute khali hai");
    }
    std::string decoded;
    if (!Base64::tryDecode(raw, decoded) || decoded.empty()) {
        failNow("assert-live-snapshot", "assertLiveSnapshotValid: wire:snapshot valid base64 nahi hai");
    }
    Json parsed;
    if (!Json::tryParse(decoded, parsed) || !parsed.isObject()) {
        failNow("assert-live-snapshot",
                "assertLiveSnapshotValid: wire:snapshot base64 me JSON object nahi nikla");
    }
    return *this;
}

Json Browser::liveCall(const Selector& component, const std::string& method, const Json& args)
{
    const std::string elementId = wd().elementId(component);
    const std::string quotedMethod = Json(method).dump();

    const std::string js =
        "var el = arguments[0], argv = arguments[1] || [];"
        "var w = (window.Live && window.Live.wire) ? window.Live.wire(el) : (window.$wire || null);"
        "if (!w) { throw new Error('nova::Dusk: Live runtime nahi mila (window.Live.wire / $wire)'); }"
        "var fn = w[" + quotedMethod + "];"
        "if (typeof fn !== 'function') {"
        "  throw new Error('nova::Dusk: Live method nahi mila: ' + " + quotedMethod + ");"
        "}"
        "var out = fn.apply(w, argv);"
        "return (out === undefined) ? null : out;";

    const Json argv = args.isArray() ? args : Json::array();
    return wd().execute(js, Json::array({elementRefJson(elementId), argv}));
}

Json Browser::liveSet(const Selector& component, const std::string& prop, const Json& value)
{
    const std::string elementId = wd().elementId(component);
    const std::string quotedProp = Json(prop).dump();

    const std::string js =
        "var el = arguments[0], v = arguments[1];"
        "var w = (window.Live && window.Live.wire) ? window.Live.wire(el) : (window.$wire || null);"
        "if (!w) { throw new Error('nova::Dusk: Live runtime nahi mila (window.Live.wire / $wire)'); }"
        "w[" + quotedProp + "] = v;"
        "if (typeof w.$commit === 'function') { w.$commit(); }"
        "return w[" + quotedProp + "];";

    return wd().execute(js, Json::array({elementRefJson(elementId), value}));
}

std::string Browser::liveText(const Selector& component) { return text(component); }

Json Browser::liveSnapshot(const Selector& component)
{
    const std::string raw = attribute(component, "wire:snapshot");
    if (raw.empty()) {
        throw DuskError("nova::Dusk: " + component.toString() + " par wire:snapshot attribute nahi hai",
                        "no snapshot");
    }
    std::string decoded;
    if (!Base64::tryDecode(raw, decoded)) {
        throw DuskError("nova::Dusk: wire:snapshot valid base64 nahi hai", "bad snapshot");
    }
    return Json::parse(decoded);
}

} // namespace Dusk
} // namespace nova
