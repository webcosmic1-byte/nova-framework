#pragma once

#include <map>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::I18n — translation catalogs (Section C)
//
//  Usage:
//      nova::I18n::load("en", nova::Json::parse(R"({"auth":{"login":{"title":"Sign in"}}})"));
//      nova::I18n::loadFile("hi", "lang/hi.json");         // ek Json file per locale
//      nova::I18n::setLocale("hi");
//      nova::I18n::translate("auth.login.title");          // -> "साइन इन करें"
//      nova::I18n::translate("cart.items", {{"count", 3}}); // "3 items"
//      nova::translate("auth.login.title");                // __("key") jaisa shorthand
//
//  Catalog: nested JSON object, key dot notation se (`auth.login.title`).
//  Value ek string ho, ya plural object:
//      "items": {"zero": "no items", "one": "1 item", "other": ":count items"}
//  ya inline form:
//      "items": "{no items|1 item|:count items}"    // 0 -> 1st, 1 -> 2nd, warna 3rd
//      "files": "{file|files}"                       // 1 -> 1st, warna 2nd
//
//  Placeholder: `:name` (aur `{name}`) replacements se bharte hain.
//  Fallback order: current locale -> default locale -> key khud.
// ============================================================
class I18n {
public:
    // ---- catalog load ----
    // Ek locale ka poora catalog set/replace karta hai.
    static void load(const std::string& locale, const Json& catalog);
    // Json file se load (JsonFile::read). Missing file -> false (throw nahi).
    static bool loadFile(const std::string& locale, const std::string& path);
    // Directory me har `*.json` ek locale (naam = file ka stem).
    static std::size_t loadDirectory(const std::string& directory);
    static bool hasLocale(const std::string& locale);
    static void removeLocale(const std::string& locale);
    static void clear();                                  // sab catalogs + default

    // ---- locale ----
    static void setLocale(const std::string& locale);
    static std::string locale();
    static void setDefaultLocale(const std::string& locale);   // fallback locale
    static std::string defaultLocale();
    static std::vector<std::string> availableLocales();        // sorted

    // ---- translate ----
    // replacements: object {"name": "Ram", "count": 3}
    static std::string translate(const std::string& key, const Json& replacements = Json::object());
    // explicit count (pluralisation ke liye) — replacements me "count" daal deta hai
    static std::string translate(const std::string& key, int count,
                                 const Json& replacements = Json::object());
    // kisi bhi locale me (current locale chhode bina)
    static std::string translateIn(const std::string& locale, const std::string& key,
                                   const Json& replacements = Json::object());
    // key kisi bhi catalog me hai?
    static bool has(const std::string& key);
    // key resolve hoti hai ya nahi (fallback chain ke saath); text out me
    static bool lookup(const std::string& key, std::string& out);

    // ---- Accept-Language ----
    // "fr-CH, fr;q=0.9, en;q=0.8, *;q=0.5" -> available locale (exact, phir primary
    // subtag "fr"); kuch match na ho to fallback (default "en").
    static std::string detectLocale(const std::string& acceptLanguage,
                                    const std::string& fallback = "en");

    // ---- shorthand: __("key") ----
    static std::string t(const std::string& key, const Json& replacements = Json::object());
};

// __("key") style free function (double underscore identifier reserved hai, isliye naam `translate`).
std::string translate(const std::string& key, const Json& replacements = Json::object());
std::string translate(const std::string& key, int count, const Json& replacements = Json::object());

} // namespace nova
