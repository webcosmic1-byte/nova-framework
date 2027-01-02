// ============================================================
//  examples/dusk_browser.cpp — nova::Dusk::Browser ka end-to-end demo
//
//  Chalane se pehle:
//    1. chromedriver chalu ho (chrome ke saath aata hai):
//         chromedriver --port=9515
//    2. aapki app kisi URL par chal rahi ho (neeche `baseUrl` badlo)
//
//  Build: cmake -DNOVA_BUILD_EXAMPLES=ON ... && ./example_dusk_browser
//
//  Ye script: headless chrome kholta hai, /login page object visit karta hai,
//  email/password type karta hai, submit click karta hai, aur phir
//  assertPathIs + assertSee se check karta hai ki dashboard aa gaya.
// ============================================================

#include <nova/Dusk/AssertionFailed.hpp>
#include <nova/Dusk/Browser.hpp>
#include <nova/Dusk/Page.hpp>
#include <nova/Dusk/Selector.hpp>
#include <nova/Dusk/WebDriver.hpp>

#include <cstdio>
#include <string>

using nova::Dusk::AssertionFailed;
using nova::Dusk::Browser;
using nova::Dusk::BrowserOptions;
using nova::Dusk::DuskError;
using nova::Dusk::Page;
using nova::Dusk::Selector;
using nova::Dusk::WebDriver;

namespace {

// ---- page object: login page ----
class LoginPage : public Page {
public:
    std::string url() const override { return "/login"; }

    void assert(Browser& browser) override
    {
        browser.assertTitleContains("Login")
            .assertVisible(Selector::id("email"))
            .assertVisible(Selector::id("password"))
            .assertEnabled(Selector::css("button[type=submit]"));
    }
};

} // namespace

int main()
{
    const std::string baseUrl = "http://127.0.0.1:8000";   // <-- apni app ka URL
    const std::string driverUrl = "http://127.0.0.1:9515";  // chromedriver ka address

    WebDriver driver(driverUrl);

    BrowserOptions options;
    options.browser = "chrome";
    options.headless = true;                       // --headless=new
    options.width = 1280;
    options.height = 800;
    options.args.push_back("--disable-gpu");       // extra chrome flag
    options.screenshotDir = "storage/dusk-failures";
    options.screenshotOnFailure = true;

    Browser browser = Browser::open(driver, options);   // session khula
    browser.setBaseUrl(baseUrl);

    try {
        // 1. page object visit + uske assertions
        LoginPage login;
        browser.visit(login).assert(login);

        // 2. form bharo aur submit karo (sab chain me)
        browser.type(Selector::id("email"), "a@b.test")
            .type(Selector::id("password"), "secret")
            .check(Selector::id("remember"))
            .click(Selector::css("button[type=submit]"));

        // 3. dashboard aane ka intezaar
        browser.waitFor(Selector::id("dashboard"), 5000);

        // 4. assertions
        browser.assertPathIs("/dashboard")
            .assertPathBeginsWith("/dash")
            .assertSee("Welcome back")
            .assertSeeText("Welcome back")
            .assertDontSee("Invalid credentials")
            .assertVisible(Selector::id("dashboard"))
            .assertMissing(Selector::css(".alert-error"))
            .assertInputValue(Selector::id("email"), "a@b.test");

        // 5. script + Live helpers (agar page par Live component ho)
        const int items = browser.script("return document.querySelectorAll('li').length;").toInt();
        std::printf("OK: %s — %s (%d list items)\n", browser.url().c_str(),
                    browser.title().c_str(), items);

        // 6. apne aap ka screenshot (failure wala nahi)
        const std::string shot = browser.screenshot("dashboard");
        std::printf("screenshot: %s\n", shot.c_str());
    } catch (const AssertionFailed& error) {
        // assertion fail -> screenshot + page source pehle hi save ho chuke hain
        std::printf("FAIL: %s\n", error.what());
        std::printf("  screenshot: %s\n", error.screenshotPath().c_str());
        std::printf("  source:     %s\n", error.sourcePath().c_str());
        browser.quit();
        return 1;
    } catch (const DuskError& error) {
        // wait ka timeout ya WebDriver ki koi error
        std::printf("ERROR: %s\n", error.what());
        browser.quit();
        return 1;
    }

    browser.quit();   // session band (destructor bhi yahi karta hai)
    return 0;
}
