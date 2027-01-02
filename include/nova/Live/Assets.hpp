#pragma once

#include <cstddef>
#include <string>

// ============================================================
//  nova::Live::Assets — browser runtime (resources/live.js) ko
//  C++ se serve karne ke liye chhote helpers
//
//  Usage:
//      #include <nova/Live/Assets.hpp>
//
//      // 1. page ke <head>/<body> me seedha inline script
//      html += nova::Live::scriptTag();          // "<script>...poora runtime...</script>"
//
//      // 2. ya alag URL se serve karo (route: "/live/live.js" -> script())
//      nova::Live::setScriptUrl("/assets/live.js");
//      html += nova::Live::scriptSrcTag();       // <script src="/assets/live.js"></script>
//      html += nova::Live::script();             // poora JS text (std::string)
//      nova::Live::scriptUrl();                  // configured URL ya "/live/live.js"
//      nova::Live::scriptSize();                 // kitne bytes
//
//  JS text src/Live/Assets.cpp me raw string chunks me embedded hai aur
//  resources/live.js ke byte-identical hai (LiveAssetsTest assert karta hai).
//  Runtime ES2020 hai — koi build step nahi, koi external library nahi.
// ============================================================

namespace nova {
namespace Live {

// poora browser runtime ka JS text (cached; ek hi string wapas milti hai)
std::string script();

// script() ka size (bytes me) — test/debug ke liye
std::size_t scriptSize();

// "<script>" + script() + "</script>"
std::string scriptTag();

// configure kiya hua URL, ya default "/live/live.js"
std::string scriptUrl();

// scriptUrl() set karo (khali string = default par wapas)
void setScriptUrl(const std::string& url);

// <script src="<scriptUrl()>"></script>
std::string scriptSrcTag();

} // namespace Live
} // namespace nova
