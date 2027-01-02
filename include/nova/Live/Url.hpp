#pragma once

// ============================================================
//  nova::Live::Url — query string / URL sync
//
//  Component ki kuch properties ko URL ke query string se jodna:
//
//      void mount() override {
//          nova::Live::UrlBindings::bind(*this, "search", "q");   // ?q=hello -> search
//          nova::Live::UrlBindings::bind(*this, "sort", "sort", true);  // default bhi URL me
//          nova::Live::UrlBindings::bindPage(*this, pagination, "page"); // ?page=2 -> setPage(2)
//      }
//
//      // HTTP handler me, mount se pehle:
//      nova::Live::applyQueryString(component, request);
//
//      // link banate waqt:
//      std::string qs = nova::Live::queryString(component);   // "?q=hello&page=2"
//
//  Binding ka table extras ke paas hai (component id se keyed) — core me
//  urlSync() jaisa koi method na ho to bhi ye chalta hai.
// ============================================================

#include <nova/Http/Request.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Live/CoreCompat.hpp>
#include <nova/Live/Pagination.hpp>

#include <string>
#include <vector>

namespace nova {
namespace Live {

class UrlBindings {
public:
    enum class HistoryMode { Push, Replace };

    // property ko query string ke alias se jodo. defaultValue = jo value
    // bind ke waqt property me hai (addProperty ka default).
    // keepDefault true -> default value bhi query string me aati hai.
    static void bind(Component& component, const std::string& property,
                     const std::string& alias = "", bool keepDefault = false);

    // pagination ka page bhi URL me (?page=2). WithPagination component ka
    // member hai, isliye pointer bhi utni hi der zinda rehta hai.
    static void bindPage(Component& component, WithPagination& pagination,
                         const std::string& alias = "page");

    static void setHistoryMode(Component& component, HistoryMode mode);
    static HistoryMode historyMode(const Component& component);
    static const char* historyModeName(HistoryMode mode);   // "push" / "replace"

    static std::vector<std::string> boundProperties(const Component& component);
    static void clear(const Component& component);

    // {"mode":"replace","query":"?q=hello"} — client ko bhejne ke liye
    static Json meta(const Component& component);
};

// ?q=hello&page=2 -> properties + pagination page set karta hai
void applyQueryString(Component& component, const nova::Http::Request& request);

// maujooda values se query string ("?a=1&b=2"; kuch nahi -> "")
std::string queryString(const Component& component);

// "push" ya "replace" (client history API ke liye)
std::string historyMode(const Component& component);

} // namespace Live
} // namespace nova
