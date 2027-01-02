// ============================================================
//  examples/dusk_dom.cpp — nova::Dusk::DomBrowser (no-browser DOM mode)
//
//  Ek chhota 3-page site memory me register karke: page kholo -> form bharo
//  -> submit karo -> link click karo -> assertions chalao.
//  Koi Chrome, koi ChromeDriver, koi network nahi — isliye CI me chalta hai.
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_dusk_dom
//      ./build/example_dusk_dom
// ============================================================

#include <nova/Dusk/DomBrowser.hpp>

#include <iostream>
#include <string>

using nova::Dusk::DomBrowser;
using nova::Dusk::DuskError;
using nova::Dusk::Selector;

namespace {

// ---- site ke pages (asli app me ye server se aate hain, yahan fixture hain) ----

const char* const kHome = R"HTML(<!DOCTYPE html>
<html>
<head><title>Nova Dusk Demo</title></head>
<body>
  <h1>Nova Dusk</h1>
  <p class="lead">Bina browser wala Dusk</p>
  <a href="/form" id="go-form" class="btn">Form kholo</a>
  <ul id="menu">
    <li class="item">Ek</li>
    <li class="item">Do</li>
  </ul>
</body>
</html>)HTML";

const char* const kForm = R"HTML(<!DOCTYPE html>
<html>
<head><title>Form</title></head>
<body>
  <h1>Form</h1>
  <form id="signup" action="/done" method="get">
    <input type="text" name="name">
    <input type="email" name="email">
    <input type="checkbox" name="news" value="yes">
    <select name="city">
      <option value="delhi">Delhi</option>
      <option value="mumbai">Mumbai</option>
    </select>
    <button type="submit">Bhejo</button>
  </form>
</body>
</html>)HTML";

const char* const kDone = R"HTML(<!DOCTYPE html>
<html>
<head><title>Ho gaya</title></head>
<body>
  <h1>Ho gaya</h1>
  <p class="ok">Form submit ho gaya</p>
  <a href="/" id="back">Wapas home</a>
</body>
</html>)HTML";

} // namespace

int main()
{
    DomBrowser dom;
    dom.registerPage("/", kHome)
       .registerPage("/form", kForm)
       .registerPage("/done", kDone);

    try {
        // ---- 1. home kholo ----
        dom.visit("/")
           .assertTitle("Nova Dusk Demo")
           .assertSeeText("Nova Dusk")
           .assertVisible(Selector::css("#go-form"))
           .assertCount(Selector::css("#menu li"), 2)
           .assertSeeInOrder({"Nova Dusk", "Form kholo", "Ek"});
        std::cout << "home: title = " << dom.title()
                  << ", links = " << dom.count(Selector::css("a")) << "\n";

        // ---- 2. link click -> form page ----
        dom.click(Selector::css("#go-form"))
           .assertPathIs("/form")
           .assertTitle("Form");
        std::cout << "form page par: " << dom.path() << "\n";

        // ---- 3. form bharo ----
        dom.fill(Selector::css("input[name=name]"), "Nova Dusk")
           .fill(Selector::css("input[name=email]"), "test@example.com")
           .check(Selector::css("input[name=news]"))
           .select(Selector::css("select[name=city]"), "mumbai");

        dom.assertInputValue(Selector::css("input[name=name]"), "Nova Dusk")
           .assertChecked(Selector::css("input[name=news]"))
           .assertSelected(Selector::css("select[name=city]"), "mumbai");
        std::cout << "live DOM me value: " << dom.attribute(Selector::css("input[name=name]"), "value")
                  << "\n";

        // ---- 4. submit -> /done?name=...&email=...&news=yes&city=mumbai ----
        dom.submit(Selector::css("#signup"))
           .assertPathIs("/done")
           .assertQueryStringHas("name", "Nova Dusk")
           .assertQueryStringHas("news", "yes")
           .assertQueryStringHas("city", "mumbai")
           .assertSeeText("Form submit ho gaya");
        std::cout << "submit ke baad url = " << dom.url() << "\n";

        // ---- 5. wapas home ----
        dom.click(Selector::css("#back")).assertPathIs("/").assertSee("Nova Dusk");

        // ---- 6. debug ke liye DOM ka summary ----
        std::cout << "\n" << dom.describe() << "\n";

        // ---- 7. fail kaise dikhta hai ----
        try {
            dom.assertSeeText("ye text page par nahi hai");
        } catch (const DuskError& e) {
            std::cout << "\nfail ka message: " << e.what() << "\n";
        }

        // ---- 8. xpath DOM mode me nahi chalta ----
        try {
            dom.count(Selector::xpath("//li"));
        } catch (const DuskError& e) {
            std::cout << "xpath: " << e.what() << "\n";
        }
    } catch (const DuskError& e) {
        std::cout << "assertion fail: " << e.what() << "\n";
        return 1;
    }

    std::cout << "\nDusk DOM mode: sab assertions pass\n";
    return 0;
}
