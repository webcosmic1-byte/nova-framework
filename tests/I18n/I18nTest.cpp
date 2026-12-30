// ============================================================
//  nova::I18n self-check (Section C)
// ============================================================

#include <nova/I18n.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <fstream>
#include <string>
#include <vector>

using namespace nova;

namespace {

Json enCatalog()
{
    return Json::parse(R"({
        "auth": {
            "login": { "title": "Sign in", "button": "Log in" },
            "logout": "Sign out"
        },
        "cart": {
            "items": { "zero": "Your cart is empty", "one": "1 item", "other": ":count items" },
            "files": "{file|files}",
            "steps": "{no steps|one step|:count steps}"
        },
        "greet": "Hello, :name!",
        "flat.key": "flat value",
        "welcome": "Welcome {name}"
    })");
}

Json hiCatalog()
{
    return Json::parse(R"({
        "auth": { "login": { "title": "साइन इन करें" } },
        "greet": "नमस्ते, :name!",
        "cart": { "items": { "zero": "कार्ट खाली है", "one": "1 वस्तु", "other": ":count वस्तुएँ" } }
    })");
}

} // namespace

NOVA_TEST_MAIN("nova::I18n")

    // ---- load + simple translate ----
    {
        I18n::clear();
        I18n::load("en", enCatalog());
        I18n::load("hi", hiCatalog());
        I18n::setLocale("en");
        NOVA_CHECK_STR_EQ(I18n::locale(), "en");
        NOVA_CHECK_STR_EQ(I18n::translate("auth.login.title"), "Sign in");
        NOVA_CHECK_STR_EQ(I18n::translate("auth.login.button"), "Log in");
        NOVA_CHECK_STR_EQ(I18n::translate("auth.logout"), "Sign out");
        NOVA_CHECK_TRUE(I18n::hasLocale("en"));
        NOVA_CHECK_TRUE(I18n::hasLocale("hi"));
        NOVA_CHECK_FALSE(I18n::hasLocale("fr"));
        NOVA_CHECK_TRUE(I18n::has("auth.login.title"));
        NOVA_CHECK_FALSE(I18n::has("auth.login.nope"));
    }

    // ---- nested vs flat key ----
    {
        NOVA_CHECK_STR_EQ(I18n::translate("flat.key"), "flat value");
        NOVA_CHECK_STR_EQ(I18n::translate("auth.login.title"), "Sign in");
    }

    // ---- placeholders :name and {name} ----
    {
        NOVA_CHECK_STR_EQ(I18n::translate("greet", Json::object({{"name", "Ram"}})), "Hello, Ram!");
        NOVA_CHECK_STR_EQ(I18n::translate("welcome", Json::object({{"name", "Sita"}})), "Welcome Sita");
        // missing replacement -> placeholder waisa hi rehta hai
        NOVA_CHECK_STR_EQ(I18n::translate("greet"), "Hello, :name!");
        // number replacement
        NOVA_CHECK_STR_EQ(I18n::translate("welcome", Json::object({{"name", 42}})), "Welcome 42");
    }

    // ---- plural object (zero / one / other) ----
    {
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", Json::object({{"count", 0}})), "Your cart is empty");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", Json::object({{"count", 1}})), "1 item");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", Json::object({{"count", 5}})), "5 items");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", Json::object({{"count", 2}})), "2 items");
        // explicit count overload
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", 7), "7 items");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", 1), "1 item");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", 0), "Your cart is empty");
        // count ke bina -> "other"/pehla form
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items"), ":count items");   // count nahi -> other form
    }

    // ---- inline `{a|b}` forms ----
    {
        NOVA_CHECK_STR_EQ(I18n::translate("cart.files", Json::object({{"count", 1}})), "file");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.files", Json::object({{"count", 3}})), "files");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.steps", Json::object({{"count", 0}})), "no steps");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.steps", Json::object({{"count", 1}})), "one step");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.steps", Json::object({{"count", 9}})), "9 steps");
    }

    // ---- locale switch ----
    {
        I18n::setLocale("hi");
        NOVA_CHECK_STR_EQ(I18n::locale(), "hi");
        NOVA_CHECK_STR_EQ(I18n::translate("auth.login.title"), "साइन इन करें");
        NOVA_CHECK_STR_EQ(I18n::translate("greet", Json::object({{"name", "Ram"}})), "नमस्ते, Ram!");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", 0), "कार्ट खाली है");
        NOVA_CHECK_STR_EQ(I18n::translate("cart.items", 3), "3 वस्तुएँ");
    }

    // ---- fallback chain: current -> default -> key ----
    {
        I18n::setDefaultLocale("en");
        NOVA_CHECK_STR_EQ(I18n::defaultLocale(), "en");
        // hi me auth.login.button nahi hai -> en se aata hai
        NOVA_CHECK_STR_EQ(I18n::translate("auth.login.button"), "Log in");
        // kahin nahi hai -> key khud
        NOVA_CHECK_STR_EQ(I18n::translate("nope.not.here"), "nope.not.here");
        // default locale badal do (hi), en current
        I18n::setDefaultLocale("hi");
        I18n::setLocale("en");
        NOVA_CHECK_STR_EQ(I18n::translate("auth.login.button"), "Log in");   // en me hai
        // fr catalog nahi hai -> fallback en
        I18n::setLocale("fr");
        NOVA_CHECK_STR_EQ(I18n::translate("auth.login.title"), "साइन इन करें");   // fr -> default (hi)
        NOVA_CHECK_STR_EQ(I18n::translate("greet"), "नमस्ते, :name!");
        I18n::setLocale("en");
        I18n::setDefaultLocale("en");
    }

    // ---- translateIn (current locale chhode bina) ----
    {
        I18n::setLocale("en");
        NOVA_CHECK_STR_EQ(I18n::translateIn("hi", "auth.login.title"), "साइन इन करें");
        NOVA_CHECK_STR_EQ(I18n::translateIn("en", "auth.login.title"), "Sign in");
        NOVA_CHECK_STR_EQ(I18n::translateIn("hi", "unknown.key"), "unknown.key");
        NOVA_CHECK_STR_EQ(I18n::locale(), "en");
        NOVA_CHECK_STR_EQ(translate("auth.login.title"), "Sign in");        // __("key") style shorthand
        NOVA_CHECK_STR_EQ(I18n::t("auth.logout"), "Sign out");
    }

    // ---- availableLocales (sorted) ----
    {
        I18n::load("de", Json::parse(R"({"auth":{"login":{"title":"Anmelden"}}})"));
        const std::vector<std::string> list = I18n::availableLocales();
        NOVA_CHECK_EQ(list.size(), 3u);
        NOVA_CHECK_STR_EQ(list[0], "de");
        NOVA_CHECK_STR_EQ(list[1], "en");
        NOVA_CHECK_STR_EQ(list[2], "hi");
        NOVA_CHECK_STR_EQ(I18n::translateIn("de", "auth.login.title"), "Anmelden");
        I18n::removeLocale("de");
        NOVA_CHECK_EQ(I18n::availableLocales().size(), 2u);
    }

    // ---- locale tag normalisation ("HI_in" -> "hi-in") ----
    {
        I18n::load("PT_br", Json::parse(R"({"hi":"olá"})"));
        NOVA_CHECK_TRUE(I18n::hasLocale("pt-br"));
        I18n::setLocale("PT_BR");
        NOVA_CHECK_STR_EQ(I18n::locale(), "pt-br");
        NOVA_CHECK_STR_EQ(I18n::translate("hi"), "olá");
        I18n::removeLocale("pt_br");
        I18n::setLocale("en");
    }

    // ---- detectLocale (Accept-Language) ----
    {
        I18n::clear();
        I18n::load("en", Json::parse(R"({"a":"b"})"));
        I18n::load("hi", Json::parse(R"({"a":"b"})"));
        I18n::load("fr", Json::parse(R"({"a":"b"})"));
        I18n::load("zh-cn", Json::parse(R"({"a":"b"})"));

        NOVA_CHECK_STR_EQ(I18n::detectLocale("hi"), "hi");
        NOVA_CHECK_STR_EQ(I18n::detectLocale("HI-IN"), "hi");              // primary subtag match
        NOVA_CHECK_STR_EQ(I18n::detectLocale("fr-CH, fr;q=0.9, en;q=0.8"), "fr");
        NOVA_CHECK_STR_EQ(I18n::detectLocale("de;q=0.9, hi;q=0.5"), "hi");  // de available nahi
        NOVA_CHECK_STR_EQ(I18n::detectLocale("de, hi;q=0.1, fr;q=0.2"), "fr");   // q ke hisaab se
        NOVA_CHECK_STR_EQ(I18n::detectLocale("zh-CN,zh;q=0.9"), "zh-cn");
        NOVA_CHECK_STR_EQ(I18n::detectLocale("de-DE, *;q=0.5"), "en");      // wildcard -> fallback
        NOVA_CHECK_STR_EQ(I18n::detectLocale(""), "en");                   // khali header
        NOVA_CHECK_STR_EQ(I18n::detectLocale("hi;q=0"), "en");             // q=0 = reject
        NOVA_CHECK_STR_EQ(I18n::detectLocale("de, es"), "en");             // koi match nahi
        NOVA_CHECK_STR_EQ(I18n::detectLocale("de, es", "hi"), "hi");        // custom fallback
        // detect -> setLocale flow
        I18n::setLocale(I18n::detectLocale("hi-IN,hi;q=0.9,en;q=0.8"));
        NOVA_CHECK_STR_EQ(I18n::locale(), "hi");
    }

    // ---- loadFile (Json file per locale) ----
    {
        I18n::clear();
        const std::string path = TempFile::uniquePath("nova-i18n");
        {
            std::ofstream out(path, std::ios::binary);
            out << R"({"auth":{"login":{"title":"Connexion"}}})";
        }
        NOVA_CHECK_TRUE(I18n::loadFile("fr", path));
        NOVA_CHECK_STR_EQ(I18n::translateIn("fr", "auth.login.title"), "Connexion");
        NOVA_CHECK_FALSE(I18n::loadFile("xx", path + ".does-not-exist"));
        NOVA_CHECK_FALSE(I18n::hasLocale("xx"));
    }

    // ---- lookup ----
    {
        I18n::clear();
        I18n::load("en", enCatalog());
        I18n::setLocale("en");
        std::string out;
        NOVA_CHECK_TRUE(I18n::lookup("auth.logout", out));
        NOVA_CHECK_STR_EQ(out, "Sign out");
        NOVA_CHECK_FALSE(I18n::lookup("missing.key", out));
    }

    // ---- clear() ----
    {
        I18n::clear();
        NOVA_CHECK_EQ(I18n::availableLocales().size(), 0u);
        NOVA_CHECK_STR_EQ(I18n::locale(), "en");
        NOVA_CHECK_STR_EQ(I18n::defaultLocale(), "en");
        NOVA_CHECK_STR_EQ(I18n::translate("auth.login.title"), "auth.login.title");
    }

NOVA_TEST_END()
