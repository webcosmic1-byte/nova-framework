# nova::Dusk — DOM mode (bina browser ke)

`nova::Dusk::DomBrowser` Dusk ka **no-browser mode** hai. Ye asli WebDriver/Chrome
use nahi karta — ek HTML string ko `nova::Format::HtmlParser` se parse karke
in-memory DOM banata hai aur usi par Dusk jaise assertions chalata hai.

Matlab: jo test asli browser (`nova::Dusk::Browser`) ke liye likha gaya hai, wahi
test bina Chrome, bina ChromeDriver, bina network — CI me offline chal jaata hai.
Selector, interaction aur assertion ke naam asli Browser se bilkul wahi hain.

```cpp
#include <nova/Dusk/DomBrowser.hpp>

using nova::Dusk::DomBrowser;
using nova::Dusk::Selector;

DomBrowser dom;
dom.registerPage("/", R"(<a href="/form" id="go">Form kholo</a>)");
dom.registerPage("/form", R"(<form action="/done">
      <input name="q"><button type="submit">Bhejo</button></form>)");
dom.registerPage("/done", R"(<h1>Ho gaya</h1>)");

dom.visit("/")
   .assertSee("Form kholo")
   .click(Selector::css("#go"))
   .assertPathIs("/form")
   .fill(Selector::css("input[name=q]"), "nova")
   .submit(Selector::css("form"))
   .assertPathIs("/done")
   .assertQueryStringHas("q", "nova")
   .assertSeeText("Ho gaya");
```

Assertion fail hone par `nova::Dusk::DuskError` throw hota hai — message me
assertion ka naam, kya mismatch hua, aur current URL hota hai:

```
assertSee fail: "Nahi hai" html me nahi mila (url: /form)
```

---

## Kab use karein, kab na karein

**Haan, jab:**

- CI me Chrome/ChromeDriver install nahi hai (ya install karna bhaari hai).
- Aap sirf HTML markup, form flow aur server ke response ka **content** test karna chahte hain.
- Test fast aur deterministic chahiye (koi browser boot, koi flaky wait nahi).
- Aap page ka ek saved HTML snapshot (fixture) test karna chahte hain.

**Nahi, jab:**

- Test me JavaScript chalna chahiye (SPA, Live/directives, `fetch`, timers) — DOM mode JS
  nahi chalata.
- Asli navigation, cookies, session, headers, redirects ya CSRF cookie chahiye.
- Layout, CSS, scrolling, screenshots ya real user events (mouse, keyboard) chahiye.
- Aapko asli browser ka rendering dekhna hai — uske liye `nova::Dusk::Browser`.

---

## Loading aur navigation

| Method | Kaam |
|---|---|
| `load(html, url = "/")` | HTML string ko DOM bana ke set karo; `url` sirf record hota hai |
| `loadFile(path, url = "/")` | disk se HTML padho (fail par `DuskError`) |
| `registerPage(url, html)` | ek URL ka HTML registry me daalo (navigation isi se chalti hai) |
| `visit(url)` | registered page load karo aur URL set karo; unknown URL -> `DuskError` |
| `visitHtml(html)` | naya HTML, par current URL waisa hi rehta hai |

`visit()` ka lookup: pehle poora URL exact match, phir (agar registered page me
query nahi hai to) sirf path se match — isliye `registerPage("/done", ...)` ke baad
`/done?q=nova` par bhi wahi page milta hai.

## Queries

| Method | Kaam |
|---|---|
| `exists(Selector)` | koi match hai? |
| `count(Selector)` | kitne match |
| `text(Selector)` | pehle match ka text (trim); match na ho -> `DuskError` |
| `texts(Selector)` | sab matches ka text |
| `attribute(Selector, name, fallback = "")` | attribute ki value; attribute na ho to `fallback` |
| `value(Selector)` | `input` ka `value`, `textarea` ka text, `select` ka selected option |
| `isVisible(Selector)` | `hidden` / `display:none` / `visibility:hidden` / `type=hidden` nahi (aur koi ancestor bhi nahi) |
| `isChecked(Selector)` | `checked` attribute hai? |
| `isSelected(Selector, value)` | us value wala `<option>` selected hai? |
| `html()` | **live DOM** ka serialized HTML (fill/check ke baad badalta hai) |
| `source()` | jo HTML load hua tha, waisa hi (raw) |
| `title()` | `<title>` ka text (trim) |
| `url()` | poora URL (query ke saath) |
| `path()` | URL ka path, query ke bina |
| `queryString()` | `?a=1&b=2` ka `a=1&b=2` wala hissa |
| `query(key, fallback = "")` | query string se ek key (decoded) |

`text()`, `value()`, `attribute()`, `isVisible()`, `isChecked()`, `isSelected()` —
element na mile to `DuskError("element nahi mila: ...")`. `exists()` / `count()`
kabhi throw nahi karte.

## Interaction (in-memory DOM par)

| Method | Kaam |
|---|---|
| `fill(Selector, value)` | `input` ka `value` / `textarea` ka text set; `select` par diya to `select()` jaisa |
| `check(Selector)` | checkbox/radio par `checked` lagao (radio group me baaki hat jaate hain) |
| `uncheck(Selector)` | `checked` hatao |
| `select(Selector, value)` | `<option>` ka `value` (ya uska text) match karke `selected` set karo |
| `click(Selector)` | `a[href]` -> registered URL par `visit`; `button`/`input[submit]` -> form submit; `input[checkbox]` -> toggle; `input[radio]` -> check |
| `submit(Selector)` | form (ya uske andar ka element) ka action + query string bana ke `visit` |

Form submit ka query string form ke inputs se banta hai: `name` wale, `disabled`
nahi, aur `submit/button/reset/image/file` type chhod ke. Checkbox/radio sirf tab
jaate hain jab `checked` ho. `select` ka selected option, `textarea` ka text bhi
jaata hai. `action` khaali ho to current path par hi submit hota hai.

## Assertions (sab `DomBrowser&` dete hain -> chainable)

| Assertion | Fail kab |
|---|---|
| `assertSee(text)` | `html()` me text nahi mila (raw HTML substring) |
| `assertDontSee(text)` | `html()` me text mil gaya |
| `assertSeeText(text)` | **visible text** me nahi mila (whitespace collapse ke baad) |
| `assertDontSeeText(text)` | visible text me mil gaya |
| `assertSeeInOrder({...})` | texts isi order me nahi mile (visible text me) |
| `assertTitle(title)` | `<title>` (trim) barabar nahi |
| `assertTitleContains(part)` | title me part nahi |
| `assertPathIs(path)` | URL ka path barabar nahi |
| `assertPathBeginsWith(prefix)` | path us prefix se shuru nahi hota |
| `assertQueryStringHas(key, value = "")` | key nahi hai; ya `value` di ho aur wo match na ho |
| `assertVisible(Selector)` | element nahi mila ya visible nahi hai |
| `assertMissing(Selector)` | element mil gaya |
| `assertPresent(Selector)` | element nahi mila |
| `assertChecked(Selector)` / `assertNotChecked(Selector)` | `checked` attribute ka ulta |
| `assertSelected(Selector, value)` | wo option selected nahi (ya option hi nahi) |
| `assertInputValue(Selector, value)` | `value()` barabar nahi |
| `assertAttribute(Selector, name, value)` | attribute nahi hai ya value alag hai |
| `assertHasClass(Selector, cls)` | element par wo class nahi |
| `assertSourceHas(text)` / `assertSourceMissing(text)` | raw `source()` me text ka hona / na hona |
| `assertCount(Selector, n)` | match count `n` nahi |

**Note — `assertSee` vs `assertSeeText`:** `assertSee` live DOM ke HTML me
substring dhoondhta hai (tags bhi match hote hain), `assertSeeText` sirf wahi text
jo page par dikhta hai — `<script>`, `<style>`, `<head>` aur hidden elements ka text
usse bahar rehta hai. `assertSeeText` / `assertSeeInOrder` dono taraf whitespace
collapse karte hain, isliye pretty-printed HTML me bhi match saaf hota hai.

`assertQueryStringHas(key, "")` ka matlab hai "sirf key ka hona chahiye". Khaali
value wali key (`?a=`) assert karni ho to `dom.query("a") == ""` check karein.

## Supported CSS selector syntax

`Selector::css(...)`, `::id(...)`, `::name(...)`, `::className(...)`, `::tag(...)`,
`::linkText(...)` sab chalte hain (andarz `selector.using_()` se pata chalta hai).

| Syntax | Example |
|---|---|
| tag | `div`, `h1` |
| universal | `*` |
| id | `#main` |
| class | `.card`, `.btn.primary` |
| attribute ka hona | `[hidden]`, `a[href]` |
| attribute = value | `a[href="/form"]`, `input[type=checkbox]` |
| attribute ^= value | `a[href^="/f"]` (shuru me) |
| attribute $= value | `a[href$="list"]` (ant me) |
| attribute *= value | `a[href*="for"]` (beech me) |
| attribute ~= value | `p[class~="lead"]` (word) |
| descendant | `#menu li`, `body div h1.title` |
| child | `#menu > li` |
| comma list | `a, li` (ek node ek hi baar ginta jaata hai) |
| pseudo-class | `li:first-child`, `li:last-child`, `li:only-child`, `li:nth-child(2)`, `li:nth-child(odd)`, `li:nth-child(2n+1)`, `li:nth-child(n+2)` |

Attribute ke naam case-insensitive hain (HTML ki tarah), values case-sensitive.
Attribute value quotes ke saath ya bina quotes — dono chalte hain.

**Support nahi hai:**

- **xpath** — `Selector::xpath(...)` par saaf error: `DomBrowser me xpath nahi chalta
  (sirf CSS subset chalta hai): //a[@href]`
- sibling combinator `+` aur `~`
- pseudo-class `:not()`, `:nth-of-type`, `:hover`, `:checked` (iske liye
  `assertChecked` / `isChecked` use karein), attribute case-insensitive flag `[a="b" i]`
- galat selector -> `DuskError("css selector galat: \"...\" — <kaaran>")`

## Debugging

```cpp
dom.describe();   // multi-line summary: url, path, title, nodes, ids, hrefs, inputs
auto snap = dom.snapshot();   // struct: url/path/title/nodes/links/forms/inputs/ids/hrefs/inputValues
```

`describe()` ka output:

```
DomSnapshot {
  url: /form
  path: /form
  title: Nova Dusk Form
  nodes: 21  links: 1  forms: 1  inputs: 7
  ids: #signup
  hrefs: /about
  inputs: name=Nova email= bio= news=yes plan=free city=mumbai csrf=tok
}
```

## Limits (jaan bujh kar)

- **JavaScript nahi chalta.** `<script>` parse hota hai par execute nahi; DOM khud
  se kabhi nahi badalta — sirf aapke `fill`/`check`/`select`/`click`/`submit` se badalta hai.
- **Asli navigation nahi.** Sirf `registerPage()` me diye URL par jaate hain; kahin
  aur jaana ho to `DuskError`. Koi network request nahi hoti.
- **Cookies, session, headers, redirects, CSRF token generation nahi.**
- **Form hamesha GET ki tarah submit hota hai** (query string banti hai). `method="post"`
  ignore hota hai — body, multipart upload, `file` input kuch nahi jaata.
- **CSS/rendering nahi.** Layout, box model, `display:block` se visibility, scrolling,
  `:hover`, media queries — kuch nahi. `isVisible()` sirf `hidden`,
  `display:none`, `visibility:hidden` aur `type=hidden` dekhta hai.
- **`<template>`, shadow DOM, iframes** support nahi.
- **Mixed text/child order:** parser ek node ka direct text ek jagah rakhta hai
  (children se pehle), isliye `"Hello <b>world</b>!"` jaisi mixed content ka text
  order thoda alag aayega.
- **`loadFile()` disk se padhta hai** — baaki sab kuch memory me hai.

## Test example

```cpp
#include <nova/Dusk/DomBrowser.hpp>
#include <nova/Test.hpp>

using namespace nova;
using namespace nova::Dusk;

NOVA_TEST_MAIN("mera dusk dom test")

    DomBrowser dom;
    dom.registerPage("/", R"(<title>Home</title><a href="/form" id="go">Form</a>)");
    dom.registerPage("/form", R"(<form action="/done" method="get">
          <input type="text" name="name">
          <input type="checkbox" name="news" value="yes">
          <button type="submit">Bhejo</button></form>)");
    dom.registerPage("/done", R"(<h1>Ho gaya</h1>)");

    dom.visit("/")
       .assertTitle("Home")
       .assertSeeText("Form")
       .click(Selector::css("#go"))
       .assertPathIs("/form")
       .fill(Selector::css("input[name=name]"), "Nova Dusk")
       .check(Selector::css("input[name=news]"))
       .assertChecked(Selector::css("input[name=news]"))
       .submit(Selector::css("form"))
       .assertPathIs("/done")
       .assertQueryStringHas("name", "Nova Dusk")
       .assertQueryStringHas("news", "yes")
       .assertSeeText("Ho gaya");

    // fail bhi check karo — DuskError aata hai
    bool threw = false;
    try {
        dom.assertSee("ye kahin nahi hai");
    } catch (const DuskError& e) {
        threw = std::string(e.what()).find("assertSee") != std::string::npos;
    }
    NOVA_CHECK(threw);

NOVA_TEST_END();
```

Poora, chalne wala example: `examples/dusk_dom.cpp`.
Saare 188 checks: `tests/Dusk/DuskDomTest.cpp` (`./build/DuskDomTest`).

## Asli Browser se rishta

`DomBrowser` ke assertion ke naam `nova::Dusk::Browser` (WebDriver) wale se bilkul
wahi hain aur matlab bhi wahi hai — sirf source badalta hai:

```cpp
#if defined(NOVA_DUSK_DOM_MODE)
    nova::Dusk::DomBrowser browser;
    browser.registerPage("/", html);   // CI: fixture HTML
    browser.visit("/");
#else
    nova::Dusk::Browser browser;
    browser.visit("http://localhost:8080/");
#endif
    browser.assertSeeText("Form")
           .fill(nova::Dusk::Selector::css("input[name=name]"), "Nova")
           .assertInputValue(nova::Dusk::Selector::css("input[name=name]"), "Nova");
```

Ya isi tarah `nova::Dusk::Browser` ka ek `DomBrowser`-backed variant banaya ja sakta
hai — dono ek hi assertion set share karte hain.
