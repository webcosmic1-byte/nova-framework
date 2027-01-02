#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Dusk {

// ============================================================
//  nova::Dusk::Selector — "element kahan hai" ka locator
//
//  W3C WebDriver sirf do tarah ke locator samajhta hai: "css selector"
//  aur "xpath". Selector un dono ke upar chhote-chhote helper banata hai,
//  taaki test me "//a[normalize-space(.)='Login']" likhne ki zaroorat na pade:
//
//      Selector::css("#login")                  // css selector: #login
//      Selector::id("login")                    // css selector: #login
//      Selector::name("email")                  // css selector: [name="email"]
//      Selector::className("btn-primary")       // css selector: .btn-primary
//      Selector::tag("form")                    // css selector: form
//      Selector::data("test", "submit")         // css selector: [data-test="submit"]
//      Selector::xpath("//button[@type='submit']")
//      Selector::linkText("Login")              // <a> jiska text "Login" ho
//      Selector::text("Submit")                 // koi bhi element jisme ye text ho
//      Selector::any({Selector::id("login"), Selector::text("Login")})
//
//  `any()` ek special case hai: WebDriver ek request me "in me se koi ek"
//  nahi maang sakta, isliye usme kai alternative rehte hain aur client unhe
//  ek-ek karke try karta hai — jo pehla mil jaye wahi jeet gaya.
//  alternatives() se caller (WebDriver) wahi list padhta hai.
// ============================================================
class Selector {
public:
    // ek (using, value) jodi — W3C ke exact shabd
    struct Alternative {
        std::string using_;
        std::string value;
    };

    Selector();                                     // khali selector

    // ---- factories ----
    static Selector css(const std::string& selector);
    static Selector xpath(const std::string& expression);
    static Selector id(const std::string& id);                     // css "#id"
    static Selector name(const std::string& name);                 // css [name="..."]
    static Selector className(const std::string& name);            // css ".cls"
    static Selector tag(const std::string& name);                  // css "tag"
    static Selector linkText(const std::string& text);             // xpath: <a> jiska text yahi ho
    static Selector data(const std::string& attr, const std::string& value);  // css [data-attr="value"]
    static Selector text(const std::string& text);                 // xpath: contains(., "...")
    static Selector any(const std::vector<Selector>& alternatives); // in order try karo

    // ---- W3C pair ----
    std::string using_() const;                     // "css selector" | "xpath"
    std::string value() const;
    Json toJson() const;                            // {"using": ..., "value": ...}
    std::string toString() const;                   // error message ke liye

    // ---- alternatives (any() ke liye; aam case me ek hi) ----
    const std::vector<Alternative>& alternatives() const { return alternatives_; }
    std::size_t size() const { return alternatives_.size(); }
    bool empty() const { return alternatives_.empty(); }

    // ---- helpers (CSS/XPath me text ko safe daalne ke liye) ----
    // CSS ident ke liye escape: "#a.b" ko "#a\.b" bana deta hai
    static std::string cssEscape(const std::string& text);
    // XPath string literal: text me ' ho to " use hoga, dono ho to concat()
    static std::string xpathLiteral(const std::string& text);

private:
    explicit Selector(std::vector<Alternative> alternatives);

    std::vector<Alternative> alternatives_;
};

} // namespace Dusk
} // namespace nova
