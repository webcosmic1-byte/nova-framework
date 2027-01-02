#pragma once

// ============================================================
//  nova::Live — template directives (nova::Template ke liye)
//
//  Ye header sirf engine-side helpers declare karta hai; asli kaam
//  src/Live/Directives.cpp me hai aur wo component core ko include karta
//  hai (agar <nova/Live/Component.hpp> mojood na ho to
//  include/nova/Live/_CoreFallback.hpp par gir jata hai).
//
//  Directives jo Template me add hui hain:
//      @live('name', ['prop' => value])   @livewire(...)  (alias)
//      @this                              @entangle('prop')
//      @script ... @endscript             @assets ... @endassets
//      @teleport('sel') ... @endteleport  @persist('name') ... @endpersist
//      @island ... @endisland
//      @liveStyles                        @liveScripts
//
//  Docs: docs/live-directives.md
// ============================================================

#include <cstddef>
#include <string>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Live {

class LiveRegistry;      // core agent ki file se (include/nova/Live.hpp)

namespace directives {

// ------------------------------------------------------------
//  Config
// ------------------------------------------------------------

struct Options {
    // Unknown component name par kya kare?
    //   true  (default): TemplateError throw karo (saaf message ke saath)
    //   false: page par ek HTML comment marker chhodo:
    //          <!-- nova::Live: component "foo" nahi mila -->
    bool throwOnMissing = true;
};

void setOptions(const Options& options);
const Options& options();

// Kaun sa registry use hoga. App (ya test) apna registry yahan de deta hai.
// Default nullptr -> koi bhi @live "component nahi mila" deta hai.
void setRegistry(LiveRegistry* registry);
LiveRegistry* registry();

// ------------------------------------------------------------
//  Engine ke liye (nova::Template.cpp inhe call karta hai)
// ------------------------------------------------------------

// @live / @livewire — registry se component banao, props set karo, mount()
// bulao aur renderComponentHtml(component) ka HTML lauta do.
std::string renderComponent(const std::string& name, const Json& props);

// Ek page render ka daayra. Template::render() sabse bahar wale render par
// beginPageRender() -> (render) -> endPageRender(out) karta hai; nested
// render (include / layout / component ka apna template) inhe nahi chhoota.
void beginPageRender();
void endPageRender(std::string& out);   // collected @assets + @script blocks out me jod deta hai
void abortPageRender();                 // render fail hua -> collector saaf karo, kuch emit nahi
void resetPage();                       // tests ke liye: poora collector khali

// @script / @assets blocks collect karo. name khali ho to code ke hash se
// dedupe hota hai (do instance ki same script ek hi baar emit hogi).
void addScriptBlock(const std::string& name, const std::string& code);
void addAssetBlock(const std::string& name, const std::string& code);

// Kitne blocks emit hue (tests/debug ke liye)
std::size_t pendingScriptCount();
std::size_t pendingAssetCount();

// ------------------------------------------------------------
//  Scoped "abhi ye component render ho raha hai"
//  (@live ise push karta hai taaki component ke andar wale @script blocks
//   component ke naam se dedupe ho — jaise Livewire karta hai)
// ------------------------------------------------------------
void pushComponentName(const std::string& name);
void popComponentName();
std::string currentComponentName();

// ------------------------------------------------------------
//  Static outputs (directives inhe use karte hain, test bhi kar sakta hai)
// ------------------------------------------------------------

// @liveStyles -> chhota default <style> (loading/dirty classes)
std::string liveStyles();
// @liveScripts -> nova::Live::scriptTag()
std::string liveScripts();
// @this -> "$wire"
std::string jsThis();
// @entangle('prop') -> "$wire.entangle('prop')"
std::string jsEntangle(const std::string& prop);

} // namespace directives
} // namespace Live
} // namespace nova
