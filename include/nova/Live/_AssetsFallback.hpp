#pragma once

// ============================================================
//  nova::Live — _AssetsFallback.hpp
//
//  YE FILE SIRF EK FALLBACK HAI.
//
//  Asli runtime script client agent ki include/nova/Live/Assets.hpp se aati
//  hai (nova::Live::script() / nova::Live::scriptTag()). Wo file mojood ho
//  to __has_include usko chun leta hai aur ye file include hi nahi hoti.
//  Jab sirf directives module akela build ho (is module ka test), tab
//  @liveScripts ko kuch to emit karna padta hai — isliye ye chhota
//  placeholder. Isme koi asli reactivity nahi hai, sirf ek stub hai.
// ============================================================

#include <string>

namespace nova {
namespace Live {

// Placeholder runtime: sirf itna taaki page par <script> toota na ho.
inline std::string script()
{
    return "/* nova::Live runtime (placeholder — include/nova/Live/Assets.hpp "
           "se asli client script aata hai) */\n"
           "(function(){if(typeof window==='undefined')return;"
           "window.Live=window.Live||{};"
           "window.Live.version=window.Live.version||'placeholder';"
           "})();\n";
}

inline std::string scriptTag()
{
    return "<script>" + script() + "</script>";
}

} // namespace Live
} // namespace nova
