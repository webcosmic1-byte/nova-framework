#pragma once

#include <string>

// `assert(Browser&)` member <cassert> ke macro se takrata hai — header ke
// andar macro hata kar, ant me wapas laga dete hain.
#pragma push_macro("assert")
#undef assert

namespace nova {
namespace Dusk {

class Browser;

// ============================================================
//  nova::Dusk::Page — page object (Laravel Dusk ke Page jaisa)
//
//  Ek page apne URL aur apne assertions ko ek class me band kar deta hai;
//  test me phir sirf `browser.visit(loginPage).assert(loginPage)` likhna
//  padta hai.
//
//  Usage:
//      class LoginPage : public nova::Dusk::Page {
//      public:
//          std::string url() const override { return "/login"; }
//          void assert(nova::Dusk::Browser& b) override {
//              b.assertTitleContains("Login").assertVisible(nova::Dusk::Selector::id("email"));
//          }
//      };
//
//      LoginPage login;
//      browser.visit(login).assert(login);
//
//  `url()` relative ho to baseUrl ke saath resolve hota hai (Browser::visit
//  dekho). `assert()` default me kuch nahi karta — override karna optional hai.
// ============================================================
class Page {
public:
    virtual ~Page();

    // page ka path ya poora URL ("/login" ya "http://127.0.0.1:8000/login")
    virtual std::string url() const = 0;

    // page par kya-kya hona chahiye — override karke assertions likho
    virtual void assert(Browser& browser);

    // page kholo (browser.visit(url())) aur phir assert(browser) chala do
    Page& with(Browser& browser);
};

} // namespace Dusk
} // namespace nova

#pragma pop_macro("assert")
