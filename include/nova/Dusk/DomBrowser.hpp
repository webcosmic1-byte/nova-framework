#pragma once

#include <nova/Dusk/Error.hpp>
#include <nova/Dusk/Selector.hpp>
#include <nova/Format/HtmlParser.hpp>

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace nova {
namespace Dusk {

// ============================================================
//  nova::Dusk::DomBrowser — "browser" bina browser ke
//
//  Ye Dusk ka no-browser (DOM) mode hai: koi Chrome, koi ChromeDriver,
//  koi WebDriver server nahi. HTML string ko nova::Format::HtmlParser se
//  parse karke ek in-memory DOM banate hain aur usi par Dusk jaise
//  assertions chalate hain — isliye CI me (jahan Chrome install nahi
//  hota) browser test offline chal jaate hain.
//
//  Usage:
//      nova::Dusk::DomBrowser dom;
//      dom.registerPage("/", R"(<a href="/form">Form</a>)");
//      dom.registerPage("/form", R"(<form action="/done"><input name="q"><button>Go</button></form>)");
//      dom.registerPage("/done", R"(<h1>Ho gaya</h1>)");
//
//      dom.visit("/")
//         .assertSee("Form")
//         .click(nova::Dusk::Selector::css("a"))
//         .assertPathIs("/form")
//         .fill(nova::Dusk::Selector::css("input[name=q]"), "nova")
//         .submit(nova::Dusk::Selector::css("form"))
//         .assertPathIs("/done")
//         .assertSeeText("Ho gaya");
//
//  Limitations (jaan bujh kar):
//    - JavaScript nahi chalta (script tag ignore, DOM change nahi hota)
//    - Asli network navigation nahi — sirf registerPage() me diye URL
//    - Cookies / session / headers nahi
//    - CSS ka chhota subset (neeche docs/dusk-dom.md me poora table)
// ============================================================

// ---- debug ke liye DOM ka summary (assertion fail hone par kaam aata hai) ----
struct DomSnapshot {
    std::string url;
    std::string title;
    std::string path;
    std::size_t nodes = 0;      // document root ke alawa total elements
    std::size_t links = 0;      // <a href> ki ginti
    std::size_t forms = 0;      // <form> ki ginti
    std::size_t inputs = 0;     // input + textarea + select ki ginti
    std::vector<std::string> ids;            // sab id attributes
    std::vector<std::string> hrefs;          // sab link targets
    std::vector<std::string> inputValues;    // "name=value" (live DOM se)

    std::string describe() const;   // multi-line text — log/error me chipkao
};

class DomBrowser {
public:
    DomBrowser();

    // ---- loading ----
    // load(): HTML string ko DOM bana ke set karo (url sirf record ke liye)
    DomBrowser& load(const std::string& html, const std::string& url = "/");
    // loadFile(): disk se HTML padho. url khaali ho to "/" maan lete hain
    DomBrowser& loadFile(const std::string& path, const std::string& url = "/");

    // ---- page registry (navigation isi se chalti hai) ----
    // registerPage(): ek URL ka HTML yaad rakho; visit() isi ko load karta hai
    DomBrowser& registerPage(const std::string& url, const std::string& html);
    // visit(): registered page load karo aur URL set karo. Unknown URL -> DuskError
    DomBrowser& visit(const std::string& url);
    // visitHtml(): naya HTML, par URL waisa hi (ya "/" agar khaali ho)
    DomBrowser& visitHtml(const std::string& html);

    // ---- queries ----
    bool exists(const Selector& selector) const;
    std::size_t count(const Selector& selector) const;
    // text(): pehle match ka text (trim kiya hua). Match na ho -> DuskError
    std::string text(const Selector& selector) const;
    std::vector<std::string> texts(const Selector& selector) const;
    std::string attribute(const Selector& selector, const std::string& name,
                          const std::string& fallback = "") const;
    // value(): input ka value / textarea ka text / select ka selected option
    std::string value(const Selector& selector) const;
    bool isVisible(const Selector& selector) const;
    bool isChecked(const Selector& selector) const;
    bool isSelected(const Selector& selector, const std::string& value) const;

    // ---- document ----
    std::string html() const;                 // live DOM ka serialized HTML
    const std::string& source() const;        // jo HTML load hua tha (raw)
    std::string title() const;                // <title> ka text (trim)
    const std::string& url() const;           // poora URL (query ke saath)
    std::string path() const;                 // URL ka path (query ke bina)
    std::string queryString() const;          // "?a=1&b=2" ka "a=1&b=2" wala hissa
    std::string query(const std::string& key, const std::string& fallback = "") const;

    // ---- interaction (in-memory DOM par) ----
    DomBrowser& fill(const Selector& selector, const std::string& value);
    DomBrowser& check(const Selector& selector);
    DomBrowser& uncheck(const Selector& selector);
    DomBrowser& select(const Selector& selector, const std::string& value);
    DomBrowser& click(const Selector& selector);
    DomBrowser& submit(const Selector& selector);

    // ---- assertions (fail par DuskError, pass par *this -> chainable) ----
    DomBrowser& assertSee(const std::string& text);
    DomBrowser& assertDontSee(const std::string& text);
    DomBrowser& assertSeeText(const std::string& text);
    DomBrowser& assertDontSeeText(const std::string& text);
    DomBrowser& assertSeeInOrder(const std::vector<std::string>& texts);
    DomBrowser& assertTitle(const std::string& title);
    DomBrowser& assertTitleContains(const std::string& part);
    DomBrowser& assertPathIs(const std::string& path);
    DomBrowser& assertPathBeginsWith(const std::string& prefix);
    // value khaali = sirf key ka hona chahiye; value di ho to wo bhi match ho
    DomBrowser& assertQueryStringHas(const std::string& key, const std::string& value = "");
    DomBrowser& assertVisible(const Selector& selector);
    DomBrowser& assertMissing(const Selector& selector);
    DomBrowser& assertPresent(const Selector& selector);
    DomBrowser& assertChecked(const Selector& selector);
    DomBrowser& assertNotChecked(const Selector& selector);
    DomBrowser& assertSelected(const Selector& selector, const std::string& value);
    DomBrowser& assertInputValue(const Selector& selector, const std::string& value);
    DomBrowser& assertAttribute(const Selector& selector, const std::string& name,
                                const std::string& value);
    DomBrowser& assertHasClass(const Selector& selector, const std::string& className);
    DomBrowser& assertSourceHas(const std::string& text);
    DomBrowser& assertSourceMissing(const std::string& text);
    DomBrowser& assertCount(const Selector& selector, std::size_t expected);

    // ---- debugging ----
    DomSnapshot snapshot() const;
    std::string describe() const;

private:
    HtmlNode doc_;                              // parsed DOM (mutable)
    std::string source_;                        // original HTML
    std::string url_;                           // current URL (query ke saath)
    std::map<std::string, std::string> pages_;  // url -> HTML
};

} // namespace Dusk
} // namespace nova
