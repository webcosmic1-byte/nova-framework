#pragma once

// ============================================================
//  nova::Live::Lazy — lazy components (pehle placeholder, phir asli HTML)
//
//  Component ke render() me:
//      if (isLazyRequest()) return nova::Live::renderLazy(*this);
//      return asliHtml();
//
//  Ya seedha: pehle request par renderLazy(*this) lautao. Wo markup
//  client ko batata hai "isko wire:init par load karo":
//
//      <div wire:id="c-1a2b" wire:name="posts" wire:snapshot="{...}"
//           wire:init="__liveLoad">
//        <div class="live-placeholder">Load ho raha hai...</div>
//      </div>
//
//  Transport/client ka kaam:
//    1) wire:init dikhe -> turant (ya data-lazy-delay ms baad) ek wire
//       request bhejo: calls = [{"method":"__liveLoad","params":[]}]
//    2) response ke effects.html se placeholder replace kar do
//       (wire:id wahi rehta hai, isliye DOM patch seedha lag jaata hai)
//
//  Component me action register karne ke liye ek line:
//      nova::Live::registerLazyLoadAction(*this);   // "__liveLoad" action
// ============================================================

#include <nova/Live/CoreCompat.hpp>

#include <string>

namespace nova {
namespace Live {

// ============================================================
//  LazyOptions — placeholder aur delay
// ============================================================
struct LazyOptions {
    std::string placeholderHtml = "<div class=\"live-placeholder\">Load ho raha hai...</div>";
    int delayMs = 0;             // 0 = turant (wire:init par hi)
    std::string loadingText = "Load ho raha hai...";   // default placeholder ke liye
};

// ============================================================
//  renderLazy — placeholder markup (wire:init="__liveLoad" ke saath)
// ============================================================
std::string renderLazy(Component& component, const LazyOptions& options = LazyOptions());

// __liveLoad action se lautne wala asli HTML
std::string lazyLoadedHtml(Component& component);

// component me "__liveLoad" action register karta hai (mount() me ek line).
// Action ka return: asli HTML string.
void registerLazyLoadAction(Component& component);

// markup me "__liveLoad" hai? (transport/client ke liye chhota check)
bool isLazyMarkup(const std::string& html);

} // namespace Live
} // namespace nova
