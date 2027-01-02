// ============================================================
//  nova::Dusk::DomBrowser self-check (no-browser DOM mode)
//
//  Ek chhota multi-page site memory me register karte hain aur usi par
//  selector engine, queries, interaction aur saare assertions check karte hain.
//  Koi network, koi file system (sirf ek missing-file error test), koi Chrome.
// ============================================================

#include <nova/Dusk/DomBrowser.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

using nova::Dusk::DomBrowser;
using nova::Dusk::DomSnapshot;
using nova::Dusk::DuskError;
using nova::Dusk::Selector;

namespace {

// ---- site ke pages ----

const char* const kHomeHtml = R"HTML(<!DOCTYPE html>
<html>
<head><title>Nova Dusk Home</title></head>
<body>
  <div id="main" class="page main">
    <h1 class="title">Nova Dusk</h1>
    <p class="lead">No-browser DOM mode</p>
    <a href="/form" id="go-form" class="btn primary">Form kholo</a>
    <a href="/list">List dekho</a>
    <a href="#top">Anchor</a>
    <ul id="menu" class="menu">
      <li class="item first">Ek</li>
      <li class="item">Do</li>
      <li class="item last">Teen</li>
    </ul>
    <p id="hidden-note" hidden>Ye hidden hai</p>
    <p id="none-note" style="display: none">Display none wala</p>
    <input type="hidden" name="csrf" value="tok123">
    <input type="checkbox" name="agree" id="agree" checked>
    <input type="checkbox" name="spam" id="spam">
    <select name="city" id="city">
      <option value="delhi">Delhi</option>
      <option value="mumbai" selected>Mumbai</option>
      <option value="pune">Pune</option>
    </select>
  </div>
</body>
</html>)HTML";

const char* const kFormHtml = R"HTML(<!DOCTYPE html>
<html>
<head><title>Nova Dusk Form</title></head>
<body>
  <h1>Form</h1>
  <form id="signup" action="/done" method="get">
    <input type="text" name="name" value="">
    <input type="email" name="email">
    <textarea name="bio"></textarea>
    <input type="checkbox" name="news" value="yes">
    <input type="radio" name="plan" value="free" checked>
    <input type="radio" name="plan" value="pro">
    <select name="city">
      <option value="delhi">Delhi</option>
      <option value="mumbai" selected>Mumbai</option>
    </select>
    <input type="hidden" name="csrf" value="tok">
    <button type="submit">Bhejo</button>
  </form>
  <a href="/about" class="back">Wapas</a>
</body>
</html>)HTML";

const char* const kListHtml = R"HTML(<!DOCTYPE html>
<html>
<head><title>Nova Dusk List</title></head>
<body>
  <ul id="items" class="list">
    <li class="row"><span class="k">alpha</span><span class="v">1</span></li>
    <li class="row"><span class="k">beta</span><span class="v">2</span></li>
    <li class="row"><span class="k">gamma</span><span class="v">3</span></li>
  </ul>
  <table id="tbl"><tbody><tr><td data-role="cell">x</td></tr></tbody></table>
</body>
</html>)HTML";

const char* const kAboutHtml = R"HTML(<!DOCTYPE html>
<html>
<head><title>About Nova Dusk</title></head>
<body><p>About page</p><a href="/form">Form</a></body>
</html>)HTML";

const char* const kDoneHtml = R"HTML(<!DOCTYPE html>
<html>
<head><title>Ho gaya</title></head>
<body><h1>Ho gaya</h1><p class="ok">Form submit ho gaya</p><a href="/">Home</a></body>
</html>)HTML";

// poora site memory me register karke home par khada karo
DomBrowser makeSite()
{
    DomBrowser dom;
    dom.registerPage("/", kHomeHtml);
    dom.registerPage("/form", kFormHtml);
    dom.registerPage("/list", kListHtml);
    dom.registerPage("/about", kAboutHtml);
    dom.registerPage("/done", kDoneHtml);
    dom.visit("/");
    return dom;
}

// lambda ko chalake DuskError ka message nikaalo (throw nahi hua to khaali)
template <typename Fn>
std::string errorOf(Fn fn)
{
    try {
        fn();
    } catch (const DuskError& e) {
        return std::string(e.what());
    } catch (const std::exception& e) {
        return std::string("std::exception: ") + e.what();
    }
    return "";
}

bool hasText(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

} // namespace

NOVA_TEST_MAIN("nova::Dusk::DomBrowser")

    // ============================================================
    //  1. loading / document basics
    // ============================================================
    {
        DomBrowser dom = makeSite();

        NOVA_CHECK_STR_EQ(dom.url(), "/");
        NOVA_CHECK_STR_EQ(dom.path(), "/");
        NOVA_CHECK_STR_EQ(dom.queryString(), "");
        NOVA_CHECK_STR_EQ(dom.title(), "Nova Dusk Home");
        NOVA_CHECK(hasText(dom.source(), "<h1 class=\"title\">Nova Dusk</h1>"));
        NOVA_CHECK(hasText(dom.html(), "id=\"main\""));
        NOVA_CHECK(hasText(dom.html(), "<title>Nova Dusk Home</title>"));
        NOVA_CHECK(hasText(dom.describe(), "url: /"));
        NOVA_CHECK(hasText(dom.describe(), "Nova Dusk Home"));
        NOVA_CHECK(hasText(dom.describe(), "nodes:"));

        const DomSnapshot snapshot = dom.snapshot();
        NOVA_CHECK_STR_EQ(snapshot.url, "/");
        NOVA_CHECK_STR_EQ(snapshot.path, "/");
        NOVA_CHECK_STR_EQ(snapshot.title, "Nova Dusk Home");
        NOVA_CHECK_EQ(snapshot.links, static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(snapshot.forms, static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(snapshot.inputs, static_cast<std::size_t>(4));   // 2 checkbox + 1 hidden + 1 select
        NOVA_CHECK(snapshot.nodes > 10);
        NOVA_CHECK(!snapshot.ids.empty());

        // load() se seedha HTML (bina registry) — url default "/"
        DomBrowser direct;
        direct.load("<html><head><title>T</title></head><body><p id='a'>Hi</p></body></html>");
        NOVA_CHECK_STR_EQ(direct.title(), "T");
        NOVA_CHECK_STR_EQ(direct.path(), "/");
        NOVA_CHECK_STR_EQ(direct.text(Selector::id("a")), "Hi");
    }

    // ============================================================
    //  2. selector engine — tag / id / class / attribute / combinator
    // ============================================================
    {
        const DomBrowser dom = makeSite();

        NOVA_CHECK_EQ(dom.count(Selector::css("li")), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(dom.count(Selector::css("#menu li")), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(dom.count(Selector::css("#menu > li")), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(dom.count(Selector::css("div#main")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("div#main.page.main")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("div#main.page.nope")), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(dom.count(Selector::css("body div h1.title")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("body > h1")), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(dom.count(Selector::css(".btn.primary")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("p")), static_cast<std::size_t>(3));

        // attribute selectors
        NOVA_CHECK_EQ(dom.count(Selector::css("a[href]")), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(dom.count(Selector::css("a[href=\"/form\"]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("a[href=/form]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("a[href^=\"/f\"]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("a[href$=\"list\"]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("a[href*=\"for\"]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("input[type=checkbox]")), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(dom.count(Selector::css("input[type=checkbox][checked]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("[hidden]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("p[hidden]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("[nope]")), static_cast<std::size_t>(0));

        // pseudo classes
        NOVA_CHECK_EQ(dom.count(Selector::css("li:first-child")), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(dom.text(Selector::css("li:first-child")), "Ek");
        NOVA_CHECK_EQ(dom.count(Selector::css("li:last-child")), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(dom.text(Selector::css("li:last-child")), "Teen");
        NOVA_CHECK_EQ(dom.count(Selector::css("li:nth-child(2)")), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(dom.text(Selector::css("li:nth-child(2)")), "Do");
        NOVA_CHECK_EQ(dom.count(Selector::css("li:nth-child(odd)")), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(dom.count(Selector::css("li:nth-child(even)")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("li:nth-child(n+2)")), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(dom.count(Selector::css("li:nth-child(2n)")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("#menu > li:last-child")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::css("h1:only-child")), static_cast<std::size_t>(0));

        // comma list (ek node ek hi baar)
        NOVA_CHECK_EQ(dom.count(Selector::css("a, li")), static_cast<std::size_t>(6));
        NOVA_CHECK_EQ(dom.count(Selector::css("h1, h1, h1")), static_cast<std::size_t>(1));

        // Selector ke doosre factory
        NOVA_CHECK_EQ(dom.count(Selector::id("menu")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::className("btn")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::tag("li")), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(dom.count(Selector::name("agree")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(dom.count(Selector::name("nope")), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(dom.count(Selector::css("li.row")), static_cast<std::size_t>(0));

        // list page: nested descendants + data attribute
        DomBrowser list = makeSite();
        list.visit("/list");
        NOVA_CHECK_EQ(list.count(Selector::css("#items li.row span.k")), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(list.count(Selector::css("li.row > span.v")), static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(list.texts(Selector::css("span.k"))[1], "beta");
        NOVA_CHECK_EQ(list.count(Selector::css("td[data-role=cell]")), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(list.count(Selector::css("table td")), static_cast<std::size_t>(1));
    }

    // ============================================================
    //  3. queries
    // ============================================================
    {
        DomBrowser dom = makeSite();

        NOVA_CHECK(dom.exists(Selector::css("#menu li")));
        NOVA_CHECK(!dom.exists(Selector::css("#menu li.nope")));
        NOVA_CHECK_EQ(dom.count(Selector::css("li")), static_cast<std::size_t>(3));

        NOVA_CHECK_STR_EQ(dom.text(Selector::css("#menu li")), "Ek");
        NOVA_CHECK_STR_EQ(dom.text(Selector::css("h1")), "Nova Dusk");

        const std::vector<std::string> items = dom.texts(Selector::css("#menu li"));
        NOVA_CHECK_EQ(items.size(), static_cast<std::size_t>(3));
        if (items.size() == 3) {
            NOVA_CHECK_STR_EQ(items[0], "Ek");
            NOVA_CHECK_STR_EQ(items[1], "Do");
            NOVA_CHECK_STR_EQ(items[2], "Teen");
        }
        NOVA_CHECK_EQ(dom.texts(Selector::css(".nope")).size(), static_cast<std::size_t>(0));

        NOVA_CHECK_STR_EQ(dom.attribute(Selector::css("#go-form"), "href"), "/form");
        NOVA_CHECK_STR_EQ(dom.attribute(Selector::css("#go-form"), "id"), "go-form");
        NOVA_CHECK_STR_EQ(dom.attribute(Selector::css("#go-form"), "data-x"), "");
        NOVA_CHECK_STR_EQ(dom.attribute(Selector::css("#go-form"), "data-x", "fallback"), "fallback");

        // value(): input ka value attribute, select ka selected option
        NOVA_CHECK_STR_EQ(dom.value(Selector::css("input[name=csrf]")), "tok123");
        NOVA_CHECK_STR_EQ(dom.value(Selector::css("#city")), "mumbai");
        NOVA_CHECK_STR_EQ(dom.value(Selector::css("#agree")), "");

        // visibility
        NOVA_CHECK(dom.isVisible(Selector::css("#go-form")));
        NOVA_CHECK(!dom.isVisible(Selector::css("#hidden-note")));     // hidden attribute
        NOVA_CHECK(!dom.isVisible(Selector::css("#none-note")));       // style display:none
        NOVA_CHECK(!dom.isVisible(Selector::css("input[type=hidden]")));   // type=hidden
        NOVA_CHECK(dom.isVisible(Selector::css("#city")));

        // checked / selected
        NOVA_CHECK(dom.isChecked(Selector::css("#agree")));
        NOVA_CHECK(!dom.isChecked(Selector::css("#spam")));
        NOVA_CHECK(dom.isSelected(Selector::css("#city"), "mumbai"));
        NOVA_CHECK(!dom.isSelected(Selector::css("#city"), "delhi"));
        NOVA_CHECK(!dom.isSelected(Selector::css("#city"), "nope"));
    }

    // ============================================================
    //  4. xpath -> saaf error
    // ============================================================
    {
        const DomBrowser dom = makeSite();
        const std::string msg = errorOf([&]() { dom.count(Selector::xpath("//a[@href]")); });
        NOVA_CHECK(hasText(msg, "xpath nahi chalta"));
        NOVA_CHECK(hasText(msg, "//a[@href]"));
    }

    // ============================================================
    //  5. interaction — fill / check / select / click / submit
    // ============================================================
    {
        DomBrowser dom = makeSite();

        // ---- link click -> navigation ----
        NOVA_CHECK_STR_EQ(dom.path(), "/");
        dom.click(Selector::css("#go-form"));
        NOVA_CHECK_STR_EQ(dom.path(), "/form");
        NOVA_CHECK_STR_EQ(dom.title(), "Nova Dusk Form");

        // ---- fill: input + textarea ----
        dom.fill(Selector::css("input[name=name]"), "Nova Dusk")
           .fill(Selector::css("input[name=email]"), "test@example.com")
           .fill(Selector::css("textarea[name=bio]"), "DOM mode chal raha hai");
        NOVA_CHECK_STR_EQ(dom.value(Selector::css("input[name=name]")), "Nova Dusk");
        NOVA_CHECK_STR_EQ(dom.value(Selector::css("textarea[name=bio]")), "DOM mode chal raha hai");
        NOVA_CHECK(hasText(dom.html(), "value=\"Nova Dusk\""));   // live DOM me value aa gayi

        // ---- check / uncheck / radio group ----
        dom.check(Selector::css("input[name=news]"));
        NOVA_CHECK(dom.isChecked(Selector::css("input[name=news]")));
        dom.uncheck(Selector::css("input[name=news]"));
        NOVA_CHECK(!dom.isChecked(Selector::css("input[name=news]")));
        dom.check(Selector::css("input[name=news]"));            // wapas check (submit ke liye)

        dom.check(Selector::css("input[name=plan][value=pro]"));
        NOVA_CHECK(dom.isChecked(Selector::css("input[name=plan][value=pro]")));
        NOVA_CHECK(!dom.isChecked(Selector::css("input[name=plan][value=free]")));

        // ---- select ----
        dom.select(Selector::css("select[name=city]"), "delhi");
        NOVA_CHECK(dom.isSelected(Selector::css("select[name=city]"), "delhi"));
        NOVA_CHECK(!dom.isSelected(Selector::css("select[name=city]"), "mumbai"));
        NOVA_CHECK_STR_EQ(dom.value(Selector::css("select[name=city]")), "delhi");

        // ---- submit (form) -> action + query string ----
        dom.submit(Selector::css("#signup"));
        NOVA_CHECK_STR_EQ(dom.path(), "/done");
        NOVA_CHECK_STR_EQ(dom.title(), "Ho gaya");
        NOVA_CHECK_STR_EQ(dom.query("name"), "Nova Dusk");
        NOVA_CHECK_STR_EQ(dom.query("email"), "test@example.com");
        NOVA_CHECK_STR_EQ(dom.query("bio"), "DOM mode chal raha hai");
        NOVA_CHECK_STR_EQ(dom.query("news"), "yes");
        NOVA_CHECK_STR_EQ(dom.query("plan"), "pro");
        NOVA_CHECK_STR_EQ(dom.query("city"), "delhi");
        NOVA_CHECK_STR_EQ(dom.query("csrf"), "tok");
        NOVA_CHECK_STR_EQ(dom.query("nope", "fallback"), "fallback");
        dom.assertSeeText("Form submit ho gaya");

        // ---- button click bhi wahi form submit karta hai ----
        dom.visit("/form");
        dom.fill(Selector::css("input[name=name]"), "Doosra");
        dom.click(Selector::css("button[type=submit]"));
        NOVA_CHECK_STR_EQ(dom.path(), "/done");
        NOVA_CHECK_STR_EQ(dom.query("name"), "Doosra");
        NOVA_CHECK_STR_EQ(dom.query("bio"), "");

        // ---- checkbox click toggle karta hai ----
        dom.visit("/");
        NOVA_CHECK(dom.isChecked(Selector::css("#agree")));
        dom.click(Selector::css("#agree"));
        NOVA_CHECK(!dom.isChecked(Selector::css("#agree")));
        dom.click(Selector::css("#agree"));
        NOVA_CHECK(dom.isChecked(Selector::css("#agree")));

        // ---- "#top" jaisa anchor koi navigation nahi karta ----
        dom.click(Selector::css("a[href^='#']"));
        NOVA_CHECK_STR_EQ(dom.path(), "/");
        NOVA_CHECK_STR_EQ(dom.title(), "Nova Dusk Home");

        // ---- relative link (list page) ----
        dom.visit("/list");
        NOVA_CHECK_STR_EQ(dom.path(), "/list");

        // ---- visitHtml() url nahi badalta ----
        dom.visitHtml("<html><body><p id='x'>Naya</p></body></html>");
        NOVA_CHECK_STR_EQ(dom.path(), "/list");
        NOVA_CHECK_STR_EQ(dom.text(Selector::id("x")), "Naya");
    }

    // ============================================================
    //  6. assertions — pass
    // ============================================================
    {
        DomBrowser dom = makeSite();

        // chaining: har assertion DomBrowser& deta hai
        DomBrowser& same = dom.assertSee("Nova Dusk")
                              .assertDontSee("Definitely nahi hai")
                              .assertSeeText("No-browser DOM mode")
                              .assertDontSeeText("Ye hidden hai")
                              .assertDontSeeText("Display none wala")
                              .assertSeeInOrder({"Nova Dusk", "Form kholo", "Ek", "Teen"})
                              .assertTitle("Nova Dusk Home")
                              .assertTitleContains("Dusk")
                              .assertPathIs("/")
                              .assertPathBeginsWith("/")
                              .assertVisible(Selector::css("#go-form"))
                              .assertPresent(Selector::css("#menu li"))
                              .assertMissing(Selector::css("#menu li.nope"))
                              .assertChecked(Selector::css("#agree"))
                              .assertNotChecked(Selector::css("#spam"))
                              .assertSelected(Selector::css("#city"), "mumbai")
                              .assertInputValue(Selector::css("input[name=csrf]"), "tok123")
                              .assertAttribute(Selector::css("#go-form"), "href", "/form")
                              .assertHasClass(Selector::css("#go-form"), "primary")
                              .assertHasClass(Selector::css("#go-form"), "btn")
                              .assertSourceHas("<h1 class=\"title\">Nova Dusk</h1>")
                              .assertSourceMissing("<!-- TODO -->")
                              .assertCount(Selector::css("#menu li"), 3);
        NOVA_CHECK(&same == &dom);

        // assertSee text ko html me dhoondhta hai, assertSeeText visible text me
        dom.assertSee("<li class=\"item first\">Ek</li>");   // tag ke saath bhi match
        dom.assertSeeText("Ek Do Teen");

        // query string assertion
        dom.visit("/form");
        dom.fill(Selector::css("input[name=name]"), "Nova Dusk");
        dom.submit(Selector::css("#signup"));
        dom.assertQueryStringHas("name")                      // sirf key ka hona
           .assertQueryStringHas("name", "Nova Dusk")         // value ke saath
           .assertQueryStringHas("city", "mumbai")
           .assertPathIs("/done")
           .assertSeeText("Form submit ho gaya")
           .assertCount(Selector::css("p.ok"), 1);

        // assertSelected / assertChecked interaction ke baad
        dom.visit("/form");
        dom.check(Selector::css("input[name=news]"))
           .assertChecked(Selector::css("input[name=news]"))
           .uncheck(Selector::css("input[name=news]"))
           .assertNotChecked(Selector::css("input[name=news]"))
           .select(Selector::css("select[name=city]"), "mumbai")
           .assertSelected(Selector::css("select[name=city]"), "mumbai")
           .fill(Selector::css("input[name=email]"), "a@b.c")
           .assertInputValue(Selector::css("input[name=email]"), "a@b.c");
    }

    // ============================================================
    //  7. assertions — fail (DuskError + saaf message)
    // ============================================================
    {
        DomBrowser dom = makeSite();

        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSee("ye kahin nahi hai"); }), "assertSee"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSee("ye kahin nahi hai"); }), "ye kahin nahi hai"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSee("ye kahin nahi hai"); }), "url: /"));

        NOVA_CHECK(hasText(errorOf([&]() { dom.assertDontSee("Nova Dusk"); }), "assertDontSee"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSeeText("Ye hidden hai"); }), "assertSeeText"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertDontSeeText("No-browser DOM mode"); }),
                           "assertDontSeeText"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSeeInOrder({"Teen", "Ek"}); }),
                           "assertSeeInOrder"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertTitle("Kuch aur"); }), "assertTitle"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertTitleContains("Nahi hai"); }),
                           "assertTitleContains"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertPathIs("/nope"); }), "assertPathIs"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertPathBeginsWith("/nope"); }),
                           "assertPathBeginsWith"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertQueryStringHas("name"); }),
                           "assertQueryStringHas"));

        NOVA_CHECK(hasText(errorOf([&]() { dom.assertVisible(Selector::css("#hidden-note")); }),
                           "assertVisible"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertVisible(Selector::css("#nope")); }),
                           "assertVisible"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertMissing(Selector::css("#menu li")); }),
                           "assertMissing"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertPresent(Selector::css("#nope")); }),
                           "assertPresent"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertChecked(Selector::css("#spam")); }),
                           "assertChecked"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertNotChecked(Selector::css("#agree")); }),
                           "assertNotChecked"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSelected(Selector::css("#city"), "delhi"); }),
                           "assertSelected"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSelected(Selector::css("#city"), "nope"); }),
                           "assertSelected"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertInputValue(Selector::css("input[name=csrf]"), "galat"); }),
                           "assertInputValue"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertAttribute(Selector::css("#go-form"), "href", "/galat"); }),
                           "assertAttribute"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertAttribute(Selector::css("#go-form"), "data-x", "1"); }),
                           "assertAttribute"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertHasClass(Selector::css("#go-form"), "nope"); }),
                           "assertHasClass"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSourceHas("<!-- nahi -->"); }),
                           "assertSourceHas"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertSourceMissing("<h1 class=\"title\">"); }),
                           "assertSourceMissing"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.assertCount(Selector::css("#menu li"), 5); }),
                           "assertCount"));
    }

    // ============================================================
    //  8. error messages — navigation / interaction / selector galat
    // ============================================================
    {
        DomBrowser dom = makeSite();

        // unknown URL
        NOVA_CHECK(hasText(errorOf([&]() { dom.visit("/kahin-nahi"); }), "registered nahi"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.visit("/kahin-nahi"); }), "/kahin-nahi"));

        // link ka target registered nahi
        DomBrowser lonely;
        lonely.load("<a href=\"/ghost\" id=\"g\">Ghost</a>", "/here");
        NOVA_CHECK(hasText(errorOf([&]() { lonely.click(Selector::css("#g")); }), "registered nahi"));

        // form ka action registered nahi
        DomBrowser noAction;
        noAction.load("<form action=\"/missing\"><input name=\"a\"><button>Go</button></form>", "/x");
        NOVA_CHECK(hasText(errorOf([&]() { noAction.submit(Selector::css("form")); }),
                           "registered nahi"));

        // click jo kahin nahi le jaata
        NOVA_CHECK(hasText(errorOf([&]() { dom.click(Selector::css("h1")); }), "click"));

        // element hi nahi mila
        NOVA_CHECK(hasText(errorOf([&]() { dom.click(Selector::css("#nope")); }), "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.text(Selector::css("#nope")); }), "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.value(Selector::css("#nope")); }), "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.isVisible(Selector::css("#nope")); }), "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.isChecked(Selector::css("#nope")); }), "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.isSelected(Selector::css("#nope"), "x"); }),
                           "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.attribute(Selector::css("#nope"), "id"); }),
                           "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.fill(Selector::css("#nope"), "x"); }),
                           "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.check(Selector::css("#nope")); }), "element nahi mila"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.select(Selector::css("#nope"), "x"); }),
                           "element nahi mila"));

        // galat element par action
        NOVA_CHECK(hasText(errorOf([&]() { dom.fill(Selector::css("h1"), "x"); }), "fill"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.check(Selector::css("h1")); }), "check"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.check(Selector::css("#city")); }), "check"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.select(Selector::css("h1"), "x"); }), "select"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.select(Selector::css("#city"), "nope"); }), "select"));

        // form ke bahar submit
        DomBrowser stray;
        stray.load("<div><button>Bahar</button></div>", "/");
        NOVA_CHECK(hasText(errorOf([&]() { stray.submit(Selector::css("button")); }), "form"));

        // galat CSS selector
        NOVA_CHECK(hasText(errorOf([&]() { dom.count(Selector::css("li..row")); }), "css selector galat"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.count(Selector::css("li:first")); }), "pseudo-class"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.count(Selector::css("")); }), "khaali"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.count(Selector::css("a[")); }), "css selector galat"));
        NOVA_CHECK(hasText(errorOf([&]() { dom.count(Selector::css("a + b")); }), "support nahi"));

        // file jo hai hi nahi
        NOVA_CHECK(hasText(errorOf([&]() { dom.loadFile("/nova-dusk-dom-aisi-file-nahi-hai.html"); }),
                           "loadFile"));
    }

    // ============================================================
    //  9. loadFile() — asli file se padhna
    // ============================================================
    {
        // repo ke andar hi ek chhoti HTML file bana ke padhte hain (offline)
        const std::string path =
            nova::FileSystem::join(nova::FileSystem::tempPath(), "nova_dusk_dom_test_page.html");
        nova::FileSystem::writeAll(path,
                                   "<html><head><title>File Page</title></head>"
                                   "<body><p id=\"p\">File se aaya</p></body></html>");
        DomBrowser dom;
        dom.loadFile(path, "/file");
        NOVA_CHECK_STR_EQ(dom.title(), "File Page");
        NOVA_CHECK_STR_EQ(dom.path(), "/file");
        NOVA_CHECK_STR_EQ(dom.text(Selector::id("p")), "File se aaya");
        dom.assertSeeText("File se aaya");
        nova::FileSystem::remove(path);
    }

NOVA_TEST_END();
