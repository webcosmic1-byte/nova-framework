# Dusk — WebDriver protocol client

Header: `#include <nova/Dusk.hpp>` (ya alag-alag: `nova/Dusk/WebDriver.hpp`,
`nova/Dusk/Selector.hpp`, `nova/Dusk/Element.hpp`, `nova/Dusk/Error.hpp`)

`nova::Dusk` browser testing ka layer hai — Laravel Dusk / Symfony Panther jaisa.
Ye page **protocol layer** hai: asli browser (Chrome/Firefox) ko **W3C WebDriver**
protocol par baat karta hai. Isi ke upar high-level `Browser` API (fluent methods,
waits, assertions, page objects) aur bina-browser wala DOM mode bante hain.

Poora network kaam `nova::Http::Client` se hota hai — koi naya socket code nahi,
isliye timeout/redirect/proxy usi ke rules par chalte hain.

```cpp
#include <nova/Dusk.hpp>

nova::Dusk::WebDriver driver("http://127.0.0.1:9515");       // chromedriver
driver.startSession({{"browserName", "chrome"}});
driver.navigate("https://example.com");
driver.element(nova::Dusk::Selector::css("#q")).type("nova").submit();
driver.endSession();
```

## ChromeDriver kaise chalao

WebDriver client khud browser nahi kholta — pehle **driver binary** chalani padti hai,
jo 9515 (Chrome) jaise port par HTTP sunta hai:

```bash
# Chrome
chromedriver --port=9515
# Firefox (default port 4444 hota hai)
geckodriver --port=9515
```

Phir `WebDriver driver("http://127.0.0.1:9515");` — bas.

- ChromeDriver/geckodriver **PATH** me honi chahiye (ya poora path do).
- Browser khud driver kholta hai; `startSession()` naya browser window banata hai.
- `startSession()` ke baad hi baaki commands chalte hain (warna `DuskError`
  "koi active session nahi" aata hai). `status()` session ke bina bhi chalta hai.

## WebDriver API

`class WebDriver` — ek WebDriver server se baat karne wala client.

| Method | Kya karta hai (W3C endpoint) |
|---|---|
| `WebDriver(baseUrl = "http://127.0.0.1:9515")` | client banao |
| `setBaseUrl(url)` / `baseUrl()` | server ka pata badlo / padho |
| `setHttpTimeout(ms)` | per HTTP request timeout (default 30000 ms) |
| `startSession(capabilities = Json())` | `POST /session` — session kholo, id store + return |
| `endSession()` | `DELETE /session/{id}` — session band (dobara call = no-op) |
| `hasSession()` / `sessionId()` | session hai kya / uska id |
| `status()` | `GET /status` — server ki jaankari (`ready`, `message`, `build`) |
| `call(method, path, body = Json())` | koi bhi command; `path` `/session/{id}` ke relative |
| `navigate(url)` | `POST /session/{id}/url` |
| `url()` / `title()` | `GET .../url` / `GET .../title` |
| `back()` / `forward()` / `refresh()` | `POST .../back` / `.../forward` / `.../refresh` |
| `source()` | `GET .../source` — poora page HTML |
| `screenshotBase64()` | `GET .../screenshot` — base64 PNG string |
| `saveScreenshot(path)` | screenshot decode karke file me likho |
| `elementIds(selector)` | `POST .../elements` — saare matching element ids |
| `elementId(selector)` | `POST .../element` — pehla id; na mile to `no such element` |
| `element(selector)` | pehla match `Element` ke roop me |
| `elementById(elementId)` | already-known element id se `Element` |
| `elements(selector)` | saare match `std::vector<Element>` |
| `exists(selector)` | element hai? (true/false, throw nahi) |
| `execute(script, args = {})` | `POST .../execute/sync` — `arguments[0..n]` |
| `cookies()` | `GET .../cookie` — `std::vector<Json>` |
| `setCookie(cookie)` | `POST .../cookie` — `{{"name","a"},{"value","1"}}` |
| `deleteCookies()` | `DELETE .../cookie` |
| `windowHandle()` / `windowHandles()` | current handle / saare handles |
| `switchToWindow(handle)` | `POST .../window` |
| `closeWindow()` | `DELETE .../window` |
| `setImplicitWait(ms)` | `POST .../timeouts {implicit: ms}` |
| `setPageLoadTimeout(ms)` | `POST .../timeouts {pageLoad: ms}` |
| `pointerMove(x, y)` | W3C actions: pointer `(x, y)` par |
| `pointerMoveTo(elementId)` | W3C actions: pointer element ke beech me |
| `actionsRelease()` | `DELETE .../actions` (Release Actions) |
| `setRetry(attempts, delayMs)` | connection-level galti par retry (chainable) |
| `lastResponse()` | aakhri response ka poora JSON (debug/tests) |

### `startSession` ki capabilities

W3C `{"capabilities": {"alwaysMatch": {...}}}` maangta hai, par aapko wo likhne ki
zaroorat nahi — seedha capabilities ka object do, client lapet deta hai:

```cpp
driver.startSession({{"browserName", "chrome"}});
// -> POST /session  {"capabilities":{"alwaysMatch":{"browserName":"chrome"}}}

driver.startSession();                     // -> {"capabilities":{}}
driver.startSession({{"alwaysMatch", {{"browserName", "firefox"}}}});   // jaisa hai waisa
driver.startSession(Json::array({ {{"browserName", "chrome"}} }));      // -> firstMatch
```

Server jo `sessionId` deta hai wahi `sessionId()` me store hota hai aur
`startSession()` se return hota hai.

### `call()` — jo wrapped nahi hai

```cpp
driver.call("POST", "/alert/accept");                  // POST /session/{id}/alert/accept
driver.call("GET", "/element/abc/rect");               // path /session/{id} ke relative
driver.call("POST", "/timeouts", {{"scripts", 30000}});
```

## Selector

`class Selector` — ek locator jo W3C ke `{using, value}` pair me badal jaata hai
(`toJson()`). W3C sirf do tarah ke locator samajhta hai: `css selector` aur `xpath` —
baaki sab helper unhi par bante hain.

| Factory | Banata hai |
|---|---|
| `Selector::css("#login")` | `css selector`: `#login` |
| `Selector::xpath("//button[@type='submit']")` | `xpath`: `//button[@type='submit']` |
| `Selector::id("login")` | `css selector`: `#login` (id css-escape hota hai) |
| `Selector::name("email")` | `css selector`: `[name="email"]` |
| `Selector::className("btn-primary")` | `css selector`: `.btn-primary` |
| `Selector::tag("form")` | `css selector`: `form` |
| `Selector::data("test", "submit")` | `css selector`: `[data-test="submit"]` |
| `Selector::linkText("Login")` | `xpath`: `//a[normalize-space(.)='Login']` |
| `Selector::text("Submit")` | `xpath`: `//*[contains(., 'Submit')]` |
| `Selector::any({a, b})` | in order try karo — jo pehla mile |

| Method | Kya deta hai |
|---|---|
| `using_()` | `"css selector"` ya `"xpath"` (pehla alternative) |
| `value()` | selector ki value |
| `toJson()` | `{"using": ..., "value": ...}` |
| `toString()` | error message ke liye, jaise `css selector: #login` |
| `alternatives()` | `any()` ke saare `(using, value)` — WebDriver inhe ek-ek try karta hai |
| `size()` / `empty()` | alternatives ki ginti |
| `cssEscape(text)` | CSS ident ke liye escape (`a.b` -> `a\.b`) |
| `xpathLiteral(text)` | XPath string literal (`'a'` / `"a"` / `concat(...)`) |

```cpp
// id me special char ho to bhi safe:
Selector::id("a.b").value();        // #a\.b
// link text me quote ho to:
Selector::linkText("it's").value(); // //a[normalize-space(.)="it's"]
// "in me se jo pehla mile":
Selector::any({Selector::id("login"), Selector::text("Login")});
```

`any()` WebDriver me ek hi request se nahi ho sakta (W3C me "ya" nahi hai), isliye
client har alternative ko alag se try karta hai — pehla match jeet jaata hai. Sirf
`no such element` par agla try hota hai, baaki galtiyan seedha aage jaati hain.

## Element

`class Element` — ek element id ka halka wrapper (`valid()`, `id()`). Actions
chainable hain: `el.clear().type("nova").submit();`

| Method | Kya karta hai |
|---|---|
| `click()` | `POST .../element/{id}/click` |
| `clear()` | `POST .../element/{id}/clear` |
| `type(text)` | `POST .../element/{id}/value` — `{text: "...", value: [...]}` |
| `submit()` | `POST .../element/{id}/submit` |
| `select(valueOrText)` | `<select>`: pehle `option[value="..."]`, phir visible text |
| `attach(filePath)` | `<input type=file>`: path sendKeys |
| `hover()` | W3C actions: pointer element par |
| `scrollIntoView()` | `execute/sync` + `scrollIntoView({block:'center'})` |
| `text()` | `GET .../text` — rendered text |
| `attribute(name)` | `GET .../attribute/{name}` (attribute na ho -> `""`) |
| `property(name)` | `GET .../property/{name}` — DOM property (`value`, `checked`...) |
| `value()` | `property("value")`; khali ho to `attribute("value")` |
| `tagName()` | `GET .../name` |
| `isDisplayed()` | `GET .../displayed` |
| `isEnabled()` | `GET .../enabled` |
| `isSelected()` | `GET .../selected` |
| `elements(selector)` | `POST .../element/{id}/elements` — andar ke matches |
| `element(selector)` | `POST .../element/{id}/element` — pehla andar wala |
| `valid()` / `id()` | element zinda hai kya / uska WebDriver id |

```cpp
nova::Dusk::Element box = driver.element(Selector::css("input#q"));
box.clear().type("nova").submit();
std::cout << box.text() << " / " << box.attribute("href") << "\n";

// andar ke options (select ke liye):
for (const auto& opt : driver.element(Selector::tag("select")).elements(Selector::tag("option"))) {
    std::cout << opt.text() << "\n";
}
```

## Error handling

Har galti `nova::Dusk::DuskError` hai (wo `std::runtime_error` se bana hai), aur
WebDriver ka W3C error code `errorCode()` me rehta hai:

```cpp
try {
    driver.element(nova::Dusk::Selector::css("#login")).click();
} catch (const nova::Dusk::DuskError& e) {
    if (e.errorCode() == "no such element") { /* element hi nahi hai */ }
    else if (e.errorCode() == "stale element reference") { /* page badal gaya */ }
    else std::cout << e.what() << " (" << e.errorCode() << ")\n";
}
```

- Server `{"value": {"error": "no such element", "message": "..."}}` bhejta hai ->
  `DuskError(message, "no such element")`.
- `errorCode()` khali `""` hota hai jab galti WebDriver ki nahi: connection fail,
  JSON kharab, ya session hi nahi hai.
- Connection fail hone par bhi **DuskError** aata hai (`errorCode()` = `"connection error"`),
  Http layer ka koi exception nahi. `setRetry(attempts, delayMs)` se thodi der retry
  karwa sakte ho (jaise driver abhi uthta raha ho):

```cpp
driver.setRetry(3, 200);     // 3 try, har fail par 200 ms ruk kar
```

- `elementId()` kabhi nahi mila to `DuskError("Dusk: koi element nahi mila — <selector>", "no such element")`
  throw karta hai (code wahi jo WebDriver deta hai), taaki `exists()` aur
  `catch (DuskError&)` dono ek hi code par kaam karein.

## 15-line example

```cpp
#include <nova/Dusk.hpp>
#include <iostream>

int main() {
    nova::Dusk::WebDriver driver("http://127.0.0.1:9515");     // chromedriver --port=9515
    try {
        driver.startSession({{"browserName", "chrome"}});
        driver.navigate("https://example.com");
        std::cout << driver.title() << "\n";
        auto box = driver.element(nova::Dusk::Selector::css("input#q"));
        box.clear().type("nova dusk");
        box.submit();
        driver.saveScreenshot("shot.png");
        driver.endSession();
    } catch (const nova::Dusk::DuskError& e) {
        std::cout << "Dusk error: " << e.what() << " [" << e.errorCode() << "]\n";
        return 1;
    }
}
```

## Notes / limitations

- Ye layer **browser** nahi kholta — ChromeDriver/geckodriver pehle se chal raha hona
  chahiye. `examples/dusk_driver.cpp` isi shart par chalta hai.
- W3C element id key `element-6066-11e4-a52e-4f735466cecf` padhi jaati hai; purane
  server ka `ELEMENT` key bhi chal jaata hai.
- `type()` me `text` ke saath `value` (per-character array) bhi bheji jaati hai —
  W3C wale sirf `text` padhte hain, purane drivers `value` maangte hain.
- `hover()` actions ko release nahi karta (agla actions call khud state reset kar
  deta hai); chahiye to `driver.actionsRelease()` khud call karo.
- `any()` ek-ek alternative par alag HTTP request karta hai (W3C me OR locator nahi hai).
- Screenshot path current working directory ke relative hai (parent folder banega nahi).
