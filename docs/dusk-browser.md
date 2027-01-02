# nova::Dusk — Browser (high-level Dusk-style API)

Headers:

```cpp
#include <nova/Dusk/Browser.hpp>          // Browser + BrowserOptions
#include <nova/Dusk/Page.hpp>              // Page (page objects)
#include <nova/Dusk/AssertionFailed.hpp>   // AssertionFailed (DuskError ka subclass)
```

`nova::Dusk::Browser` ek **fluent, Laravel-Dusk jaisa** browser testing layer hai.
Andar ek W3C WebDriver client (`nova::Dusk::WebDriver`) baitha hai, aur bahar
sirf aasan kaam: navigate karo → interact karo → wait karo → assert karo, sab
ek hi chain me.

```cpp
using namespace nova::Dusk;

WebDriver driver("http://127.0.0.1:9515");       // chromedriver
Browser browser = Browser::open(driver);          // headless chrome, 1280x800

browser.setBaseUrl("http://127.0.0.1:8000")
       .visit("/login")
       .type(Selector::id("email"), "a@b.test")
       .click(Selector::css("button[type=submit]"))
       .waitFor(Selector::id("dashboard"))
       .assertPathIs("/dashboard")
       .assertSee("Welcome back");
```

Is layer me kya-kya hai:

| Hissa | Kya karta hai |
|---|---|
| `Browser::open()` | WebDriver session kholta hai W3C `capabilities.alwaysMatch` ke saath |
| navigation | `visit`, `url`, `title`, `back`, `forward`, `refresh`, `close`/`quit` |
| interaction | `click`, `type`, `append`, `clear`, `press`, `submit`, `select`, `attach`, `check`, `uncheck`, `hover`, `scrollTo`, `keys`, `script` |
| reading | `text`, `value`, `attribute`, `source`, `title`, `element`, `elements`, `exists`, `count` |
| waiting | `waitFor`, `waitForText`, `waitForLink`, `waitUntilMissing`, `waitUntilGone`, `waitUntil`, `pause` |
| assertions | 26 assertions (neeche poori table) — fail par screenshot + source |
| screenshots | `screenshot(name)`, `saveScreenshotTo(path)` |
| Live helpers | `assertLiveComponent`, `assertLiveSnapshotValid`, `liveCall`, `liveSet`, `liveText`, `liveSnapshot` |
| page objects | `Page` + `Browser::visit(Page&)` / `Browser::assert(Page&)` |

---

## 1. Pehle setup: chromedriver chalao

`Browser` khud browser nahi kholta — wo ek **WebDriver server** (chromedriver)
se baat karta hai. Isliye test se pehle driver chalu hona chahiye:

```bash
# Chrome ke saath chromedriver aata hai; version chrome se match karna chahiye
chromedriver --port=9515

# Firefox ke liye
geckodriver --port=4444
```

Windows par `chromedriver.exe --port=9515` (PowerShell me wahi command).

Driver ko doosre port/host par chalana ho to URL badal do:

```cpp
WebDriver driver("http://127.0.0.1:9515");   // default bhi yahi hai
driver.setHttpTimeout(15000);                 // WebDriver HTTP call ka timeout (ms)
```

Agar driver nahi chal raha to pehli hi call par `DuskError` aata hai
(`errorCode() == "connection"`).

### Offline test (fake driver)

Asli browser ke bina bhi sab kuch test ho sakta hai — `nova::Http::Server` par
ek nakli WebDriver chala do aur jo requests `Browser` bhejta hai unhe assert
karo. Isi tarah `tests/Dusk/DuskBrowserTest.cpp` chalta hai (koi network nahi,
sirf 127.0.0.1). Neeche section 8 me poora example hai.

---

## 2. Browser kholna: `BrowserOptions`

```cpp
BrowserOptions options;
options.browser = "chrome";        // "chrome" ya "firefox"
options.headless = true;           // --headless=new
options.width = 1280;              // --window-size=W,H
options.height = 800;
options.args.push_back("--disable-gpu");   // extra browser flags
options.implicitWaitMs = 0;        // WebDriver ka implicit wait (0 = off)
options.httpTimeoutMs = 10000;     // WebDriver HTTP timeout
options.screenshotDir = "storage/dusk-failures";
options.screenshotOnFailure = true;

WebDriver driver("http://127.0.0.1:9515");
Browser browser = Browser::open(driver, options);
```

| Field | Default | Kya karta hai |
|---|---|---|
| `browser` | `"chrome"` | `capabilities.alwaysMatch.browserName` |
| `headless` | `true` | `--headless=new` arg jodta hai (false = asli window) |
| `width` / `height` | `1280` / `800` | `--window-size=W,H` |
| `args` | `{}` | aapke extra browser flags (args ke aakhir me jude) |
| `implicitWaitMs` | `0` | `setImplicitWait(ms)` — WebDriver ka apna implicit wait |
| `httpTimeoutMs` | `10000` | `setHttpTimeout(ms)` |
| `screenshotDir` | `"storage/dusk-failures"` | failure par screenshot + source yahan jaate hain |
| `screenshotOnFailure` | `true` | `false` = failure par koi file nahi banti |

Jo W3C body jaati hai (`Browser::capabilitiesFor(options)` se dekh sakte ho):

```json
{
  "capabilities": {
    "alwaysMatch": {
      "browserName": "chrome",
      "goog:chromeOptions": {
        "args": ["--headless=new", "--window-size=1280,800",
                 "--no-sandbox", "--disable-dev-shm-usage"]
      }
    },
    "firstMatch": [{}]
  }
}
```

`browser = "firefox"` par `goog:chromeOptions` ki jagah `moz:firefoxOptions`
jaata hai (args wahi rehte hain, sirf `headless` false par `--headless=new` nahi).

### Session ka malik kaun

| Banawat | Session ka malik | Session kab band hoti hai |
|---|---|---|
| `Browser::open(driver, options)` | Browser (driver ko reference rakhta hai) | `quit()` / destructor |
| `Browser::attach(driver, baseUrl)` | caller | `quit()` / destructor |
| `Browser b(std::move(driver), baseUrl)` | Browser (driver move ho gaya) | `quit()` / destructor |

Teeno me destructor session band kar deta hai (agar khuli ho) — RAII-ish.
`quit()` / `close()` do baar chalane par doosri baar kuch nahi bhejta.

```cpp
browser.quit();               // endSession
browser.isOpen();             // false
browser.hasSession();         // false
```

---

## 3. Navigation

| Method | Kya karta hai |
|---|---|
| `visit(url)` | URL kholo; `/login` jaisa relative URL `baseUrl` se jud jaata hai |
| `visit(Page&)` | `page.url()` par jao |
| `url()` | abhi ka poora URL |
| `title()` | page ka title |
| `back()` / `forward()` / `refresh()` | browser history / reload |
| `close()` / `quit()` | session band (endSession) |
| `setBaseUrl(url)` / `baseUrl()` | base URL set/padho |
| `driver()` | andar ka `WebDriver&` |
| `retry(attempts, delayMs)` | WebDriver ke andar retry |

```cpp
browser.setBaseUrl("http://127.0.0.1:8000");
browser.visit("/login");                     // -> http://127.0.0.1:8000/login
browser.visit("http://other.test/page");     // absolute URL waisa hi
```

`baseUrl` ke aakhir ka `/` aur URL ke shuru ka `/` duplicate nahi hote
(`http://app.test/` + `/login` = `http://app.test/login`).

---

## 4. Interaction (sab `Browser&` wapas dete hain)

| Method | Kya karta hai |
|---|---|
| `click(sel)` | element click |
| `type(sel, text)` | **clear + type** |
| `append(sel, text)` | bina clear type (existing text ke aage) |
| `clear(sel)` | field khali |
| `press(sel)` | `click` ka alias (button dabana) |
| `submit(sel)` | form submit |
| `select(sel, value)` | `<select>` me value/text chuno |
| `attach(sel, path)` | `<input type=file>` par file path |
| `check(sel)` | checkbox: agar pehle se checked hai to click nahi karta |
| `uncheck(sel)` | checkbox: checked ho to hi click karta hai |
| `hover(sel)` | mouse move + release |
| `scrollTo(sel)` | element ko view me lao |
| `keys(text)` | jo element focused hai usme type (best-effort JS) |
| `script(js, args = {})` | JS chalao, result `Json` me |
| `element(sel)` / `elements(sel)` | `Element` / `std::vector<Element>` (low-level handle) |
| `exists(sel)` / `count(sel)` | element hai? / kitne? |

Agar interaction me element nahi mila to `AssertionFailed` aata hai (screenshot
+ source ke saath) — matlab "button nahi mila" wala failure bhi debug karne
layak hota hai.

---

## 5. Padhna

| Method | Kya deta hai |
|---|---|
| `text(sel)` | element ka visible text |
| `value(sel)` | input/select ka value |
| `attribute(sel, name)` | attribute ki value |
| `source()` | poora page source (HTML) |
| `title()` | page title |

---

## 6. Waits

Sab waits **poll** karte hain (default har 100 ms) aur deadline par
`DuskError` throw karte hain — `errorCode() == "timeout"`. Timeout par bhi
failure artifacts (screenshot + source) save hote hain.

| Method | Kab tak rukta hai |
|---|---|
| `waitFor(sel, timeoutMs = 5000)` | element page par aa jaye |
| `waitForText(sel, text, timeoutMs = 5000)` | element ka text me `text` aa jaye |
| `waitForLink(text, timeoutMs = 5000)` | `text` wala link aa jaye |
| `waitUntilMissing(sel, timeoutMs = 5000)` | element page se hat jaye |
| `waitUntilGone(sel, timeoutMs = 5000)` | `waitUntilMissing` ka alias |
| `waitUntil(fn, timeoutMs = 5000, intervalMs = 100)` | `std::function<bool()>` true ho jaye |
| `pause(ms)` | bas itni der ruko |

```cpp
browser.waitFor(Selector::id("dashboard"), 5000);
browser.waitForText(Selector::css(".status"), "Saved", 3000);
browser.waitUntil([&browser] {
    return browser.count(Selector::css("li.row")) >= 3;
}, 5000, 50);
```

Andar `DuskError` aaye (jaise "no such element") to wait usko "abhi nahi aaya"
maan kar agli poll tak ruk jaata hai.

---

## 7. Assertions

Har assertion `Browser&` deta hai (chainable). Fail hone par **`AssertionFailed`**
throw hota hai jo `DuskError` ka subclass hai, aur us se pehle:

1. `options.screenshotDir` me screenshot (`<label>-<n>.png`) save hota hai,
2. wahi page source (`<label>-<n>.html`) save hota hai,
3. error message me dono path likhe hote hain.

```
nova::Dusk assertion failed: assertSee: page source me "Dashboard" nahi mila
  screenshot: storage/dusk-failures/assert-see-3.png
  source:     storage/dusk-failures/assert-see-3.html
```

`AssertionFailed` me ye bhi hai: `error.screenshotPath()`, `error.sourcePath()`.

| Assertion | Pass kab hota hai |
|---|---|
| `assertSee(text)` | page source me `text` hai |
| `assertDontSee(text)` | page source me `text` nahi hai |
| `assertSeeText(text)` | page ke visible text (`<body>`) me `text` hai |
| `assertDontSeeText(text)` | visible text me `text` nahi hai |
| `assertSeeInOrder({...})` | sab texts source me isi order me hain |
| `assertTitle(text)` | title bilkul wahi hai |
| `assertTitleContains(text)` | title me `text` hai |
| `assertUrlIs(url)` | poora URL match (relative diya to baseUrl se resolve) |
| `assertPathIs(path)` | URL ka path match (query ignore) |
| `assertPathBeginsWith(prefix)` | path `prefix` se shuru |
| `assertQueryStringHas(key, value = "")` | query me key hai (value di to value bhi match) |
| `assertVisible(sel)` | element hai aur displayed hai |
| `assertMissing(sel)` | element page par nahi hai |
| `assertPresent(sel)` | element page par hai |
| `assertChecked(sel)` | checkbox/radio selected hai |
| `assertNotChecked(sel)` | selected nahi hai |
| `assertSelected(sel, value)` | `<select>` ka value wahi hai |
| `assertInputValue(sel, value)` | input ka value wahi hai |
| `assertAttribute(sel, name, value)` | attribute ki value wahi hai |
| `assertHasClass(sel, cls)` | `class` me ye token hai |
| `assertEnabled(sel)` | element enabled hai |
| `assertDisabled(sel)` | element disabled hai |
| `assertSourceHas(text)` | source me `text` hai (`assertSee` jaisa) |
| `assertSourceMissing(text)` | source me `text` nahi hai |
| `assertDontSeeInSource(text)` | `assertSourceMissing` ka alias |
| `assertScript(js, expectedJson)` | script ka result `expectedJson` ke barabar hai |

`screenshotOnFailure = false` ho to koi file nahi banti aur message me path
bhi nahi aata.

### Screenshots

```cpp
browser.screenshot("dashboard");                  // screenshotDir/dashboard.png
browser.saveScreenshotTo("/tmp/poore/path.png");  // jahan chaho
```

`screenshot(name)` me `name` ko safe filename bana diya jaata hai (space/`:`
wagera `-` ban jaate hain) aur zaroorat ho to `.png` khud jud jaata hai.
`saveScreenshotTo()` parent folder na ho to bana deta hai.

---

## 8. Live-aware helpers (nova::Live)

`nova::Live` component page par aise aata hai:

```html
<div wire:id="c1" wire:name="counter" wire:snapshot="<base64 snapshot JSON>">Count: 0</div>
```

Browser in cheezon ko seedha check/chala sakta hai:

| Method | Kya karta hai |
|---|---|
| `assertLiveComponent(name)` | page par `wire:name="<name>"` wala element hai |
| `assertLiveSnapshotValid(name = "")` | `wire:snapshot` khali nahi, valid base64 hai aur usme JSON object hai (naam diya to us component ka) |
| `liveCall(component, method, args = {})` | `$wire.<method>(...args)` chalao (execute ke through), return value `Json` me |
| `liveSet(component, prop, value)` | `$wire.<prop> = value` + `$commit()` |
| `liveText(component)` | component ka visible text |
| `liveSnapshot(component)` | `wire:snapshot` ko base64 se decode karke `Json` |

```cpp
const Selector counter = Selector::css("[wire\\:name=\"counter\"]");

browser.assertLiveComponent("counter")
       .assertLiveSnapshotValid("counter")
       .liveSet(counter, "count", Json(5))
       .liveCall(counter, "increment", Json::array({Json(1)}));

std::printf("%s\n", browser.liveText(counter).c_str());
Json snap = browser.liveSnapshot(counter);     // {"data": {...}, "memo": {...}}
```

Andar jo JS chalta hai wo runtime ke `window.Live.wire(el)` (aur fallback
`window.$wire`) use karta hai — wahi API jo `docs/live-client.md` me hai. Runtime
na mile to JS `throw` karta hai aur wo `DuskError` ban jaata hai.

> Note: `liveCall`/`liveSet` element ko W3C element reference
> (`{"element-6066-11e4-a52e-4f735466cecf": "<id>"}`) ke roop me `execute` ke
> args me bhejte hain, isliye asli browser me `arguments[0]` seedha DOM element
> milta hai.

---

## 9. Page objects

```cpp
#include <nova/Dusk/Page.hpp>

class LoginPage : public nova::Dusk::Page {
public:
    std::string url() const override { return "/login"; }

    void assert(nova::Dusk::Browser& browser) override
    {
        browser.assertTitleContains("Login")
               .assertVisible(nova::Dusk::Selector::id("email"))
               .assertEnabled(nova::Dusk::Selector::css("button[type=submit]"));
    }

    // apne helpers bhi rakh sakte ho
    LoginPage& loginAs(nova::Dusk::Browser& browser, const std::string& email)
    {
        browser.type(nova::Dusk::Selector::id("email"), email)
               .type(nova::Dusk::Selector::id("password"), "secret")
               .click(nova::Dusk::Selector::css("button[type=submit]"));
        return *this;
    }
};
```

| Method | Kya karta hai |
|---|---|
| `page.url()` | page ka path ya poora URL (pure virtual — implement karna hai) |
| `page.assert(browser)` | page par kya-kya hona chahiye (default: kuch nahi) |
| `browser.visit(page)` | `page.url()` par jao |
| `browser.assert(page)` | visit + `page.assert(browser)` |
| `browser.assertPage(page)` | `assert(page)` ka doosra naam |
| `page.with(browser)` | wahi visit + assert, par `Page&` wapas |

`browser.assert(page)` aur `page.with(browser)` dono ek hi kaam karte hain —
jo pasand aaye.

---

## 10. Poora test example

```cpp
// tests/Dusk/DuskLoginTest.cpp
#include <nova/Dusk/Browser.hpp>
#include <nova/Dusk/Page.hpp>
#include <nova/Dusk/Selector.hpp>
#include <nova/Test.hpp>

using namespace nova::Dusk;

namespace {

class LoginPage : public Page {
public:
    std::string url() const override { return "/login"; }
    void assert(Browser& b) override
    {
        b.assertTitleContains("Login").assertVisible(Selector::id("email"));
    }
};

} // namespace

NOVA_TEST_MAIN("login flow")
{
    WebDriver driver("http://127.0.0.1:9515");

    BrowserOptions options;
    options.headless = true;
    options.screenshotDir = "storage/dusk-failures";

    Browser browser = Browser::open(driver, options);
    browser.setBaseUrl("http://127.0.0.1:8000");

    LoginPage login;
    browser.assert(login);                       // visit + page assertions

    browser.type(Selector::id("email"), "a@b.test")
           .type(Selector::id("password"), "secret")
           .click(Selector::css("button[type=submit]"))
           .waitFor(Selector::id("dashboard"), 5000);

    NOVA_CHECK_NO_THROW(browser.assertPathIs("/dashboard"));
    NOVA_CHECK_NO_THROW(browser.assertSee("Welcome back"));
    NOVA_CHECK_NO_THROW(browser.assertSeeText("Welcome back"));
    NOVA_CHECK_NO_THROW(browser.assertMissing(Selector::css(".alert-error")));

    // failure par screenshot + source
    NOVA_CHECK_THROWS(browser.assertSee("YeNahiHai"));

    browser.quit();
}
NOVA_TEST_END();
```

### Bina browser (offline) test

Asli browser ke bina bhi `Browser` ka poora behaviour test ho jaata hai — ek
nakli WebDriver server `nova::Http::Server` par chala do aur jo requests
`Browser` bhejta hai unhe assert karo:

```cpp
FakeDriver fake;                              // 127.0.0.1:0 par W3C WebDriver nakal
WebDriver driver(fake.baseUrl());

BrowserOptions options;
options.screenshotDir = "nova-dusk-browser-artifacts";
Browser browser = Browser::open(driver, options);
browser.setBaseUrl("http://app.test");

browser.visit("/dashboard");
// Browser ne jo bheja wo assert karo
Json payload;
Json::tryParse(fake.lastBody("POST", "/session/fake-session/url"), payload);
NOVA_CHECK_STR_EQ(payload["url"].asString(), std::string("http://app.test/dashboard"));

// failure par screenshot + source save hote hain
NOVA_CHECK_THROWS(browser.assertSee("YeNahiHai"));
NOVA_CHECK_TRUE(fileExists("nova-dusk-browser-artifacts/assert-see-1.png"));
```

Poora chalne wala version `tests/Dusk/DuskBrowserTest.cpp` me hai (206 checks,
koi network nahi, sirf loopback).

---

## 11. Error handling — do tarah ki galtiyan

| Exception | Kab | `errorCode()` |
|---|---|---|
| `AssertionFailed` (DuskError ka subclass) | assertion fail / element na mile | `"assertion-failed"` |
| `DuskError` | wait ka timeout | `"timeout"` |
| `DuskError` | WebDriver ne error diya (jaise `no such element`) | WebDriver ka code |
| `DuskError` | WebDriver se baat hi nahi ho payi | `"connection"` |

```cpp
try {
    browser.assertSee("Dashboard");
} catch (const AssertionFailed& error) {
    std::printf("%s\n%s\n", error.what(), error.screenshotPath().c_str());
} catch (const DuskError& error) {
    std::printf("dusk error (%s): %s\n", error.errorCode().c_str(), error.what());
}
```

`AssertionFailed` `DuskError` se hi bana hai, isliye `catch (const DuskError&)`
sab pakad leta hai.

---

## 12. Example program

`examples/dusk_browser.cpp` — headless chrome kholta hai, `/login` page object
visit karta hai, email/password type karta hai, submit click karta hai, aur
`waitFor` + `assertPathIs` + `assertSee` se dashboard check karta hai.

```bash
cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
cmake --build build --target example_dusk_browser -j4
chromedriver --port=9515 &        # alag terminal me
./build/example_dusk_browser
```
