#pragma once

// ============================================================
//  <nova/Config/Features.hpp> — chhote (embedded/minimal) build ke feature flags
//
//  Ye header jaan-boojh kar bilkul halka hai: sirf <string>, <string_view> aur
//  <vector> (teeno standard, koi nova header nahi). Isliye ise kisi bhi module
//  me, kisi bhi .cpp me bina kuch bhaari pull kiye include kar sakte ho.
//
//  Har flag ek compile-time macro hai jo default 1 hota hai, aur `#ifndef` se
//  guarded hai — user build me -DNOVA_FEATURE_AI=0 (ya CMake me
//  target_compile_definitions) de kar band kar sakta hai:
//
//      #include <nova/Config/Features.hpp>
//
//      if constexpr (nova::featureEnabled("ai")) { /* ... */ }
//      NOVA_FEATURE_HTTP3              // raw macro (namespace ke bahar)
//      for (const std::string& f : nova::features()) { /* "core", "tls", ... */ }
//
//  Yaad rakho: ye flags SIRF compile-time pehchan hain. Kitna code sach me
//  compile hota hai wo CMake ke NOVA_ENABLE_* options tay karte hain (dekho
//  docs/embedded.md). Flag 0 karne se koi code apne aap hat nahi jaata.
// ============================================================

#ifndef NOVA_FEATURE_CORE
#define NOVA_FEATURE_CORE 1        // kabhi band nahi hota
#endif

#ifndef NOVA_FEATURE_HTTP3
#define NOVA_FEATURE_HTTP3 1       // HTTP/3 over QUIC
#endif

#ifndef NOVA_FEATURE_TLS
#define NOVA_FEATURE_TLS 1         // HTTPS (OpenSSL)
#endif

#ifndef NOVA_FEATURE_AI
#define NOVA_FEATURE_AI 1          // AI (prompts, OnnxModel wrapper, ...)
#endif

#ifndef NOVA_FEATURE_GAME
#define NOVA_FEATURE_GAME 1        // Game module (ECS, GameLoop, TickScheduler, ...)
#endif

#ifndef NOVA_FEATURE_DATABASE
#define NOVA_FEATURE_DATABASE 1    // SQLite driver + query builder + ORM
#endif

#ifndef NOVA_FEATURE_HTTP
#define NOVA_FEATURE_HTTP 1        // HTTP server/client, router
#endif

#ifndef NOVA_FEATURE_GRPC
#define NOVA_FEATURE_GRPC 1        // gRPC-style services
#endif

#ifndef NOVA_FEATURE_GRAPHQL
#define NOVA_FEATURE_GRAPHQL 1     // GraphQL
#endif

#ifndef NOVA_FEATURE_VIEW
#define NOVA_FEATURE_VIEW 1        // @cpp template view engine
#endif

#ifndef NOVA_FEATURE_LIVE
#define NOVA_FEATURE_LIVE 1        // nova::Live (Livewire-jaisa)
#endif

#ifndef NOVA_FEATURE_DUSK
#define NOVA_FEATURE_DUSK 1        // Dusk browser/DOM testing
#endif

#ifndef NOVA_FEATURE_FFMPEG
#define NOVA_FEATURE_FFMPEG 1      // ffmpeg wrapper
#endif

#ifndef NOVA_FEATURE_CRYPTO
#define NOVA_FEATURE_CRYPTO 1      // hashing/AES/passwords
#endif

#ifndef NOVA_FEATURE_CACHE
#define NOVA_FEATURE_CACHE 1       // file/array cache
#endif

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// Ek flag ka naam + uski halat (table order = docs ka order).
struct FeatureFlag {
    std::string_view name;
    bool enabled;
};

// Poori table. `core` hamesha on rehta hai.
inline constexpr FeatureFlag kFeatureFlags[] = {
    {"core", true},
    {"http", NOVA_FEATURE_HTTP != 0},
    {"http3", NOVA_FEATURE_HTTP3 != 0},
    {"tls", NOVA_FEATURE_TLS != 0},
    {"ai", NOVA_FEATURE_AI != 0},
    {"game", NOVA_FEATURE_GAME != 0},
    {"database", NOVA_FEATURE_DATABASE != 0},
    {"grpc", NOVA_FEATURE_GRPC != 0},
    {"graphql", NOVA_FEATURE_GRAPHQL != 0},
    {"view", NOVA_FEATURE_VIEW != 0},
    {"live", NOVA_FEATURE_LIVE != 0},
    {"dusk", NOVA_FEATURE_DUSK != 0},
    {"ffmpeg", NOVA_FEATURE_FFMPEG != 0},
    {"crypto", NOVA_FEATURE_CRYPTO != 0},
    {"cache", NOVA_FEATURE_CACHE != 0},
};

// Table me kitne flags hain.
inline constexpr std::size_t featureCount()
{
    return sizeof(kFeatureFlags) / sizeof(kFeatureFlags[0]);
}

// Naam se poocho: "ai", "tls", ... — anjaan naam par false.
inline constexpr bool featureEnabled(std::string_view name)
{
    for (std::size_t i = 0; i < featureCount(); ++i) {
        if (kFeatureFlags[i].name == name) { return kFeatureFlags[i].enabled; }
    }
    return false;
}

// Index se flag (0 .. featureCount()-1); bahar ho to { "", false }.
inline constexpr FeatureFlag featureAt(std::size_t index)
{
    if (index >= featureCount()) { return FeatureFlag{"", false}; }
    return kFeatureFlags[index];
}

// Jo flags ON hain unke naam (table order me) — logs/diagnostics ke liye.
inline std::vector<std::string> features()
{
    std::vector<std::string> out;
    out.reserve(featureCount());
    for (std::size_t i = 0; i < featureCount(); ++i) {
        if (kFeatureFlags[i].enabled) { out.emplace_back(kFeatureFlags[i].name); }
    }
    return out;
}

// Jo flags OFF hain unke naam — "kya kya nahi hai" ek line me.
inline std::vector<std::string> disabledFeatures()
{
    std::vector<std::string> out;
    for (std::size_t i = 0; i < featureCount(); ++i) {
        if (!kFeatureFlags[i].enabled) { out.emplace_back(kFeatureFlags[i].name); }
    }
    return out;
}

} // namespace nova
