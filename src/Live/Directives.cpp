// ============================================================
//  nova::Live — template directives ka implementation
//
//  Template.cpp sirf include/nova/Live/Directives.hpp dekhta hai (halka
//  header). Component core aur runtime script isi file me include hote hain.
// ============================================================

#include <nova/Live/Directives.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>
#include <nova/View/Template.hpp>

// ---- component core ----
// Asli core (include/nova/Live/Component.hpp + include/nova/Live.hpp) agar
// mojood hai to wahi use hota hai; warna chhota fallback
// (include/nova/Live/_CoreFallback.hpp) — taaki directives akela build ho sake.
#if defined(__has_include)
#  if __has_include(<nova/Live/Component.hpp>)
#    define NOVA_LIVE_DIRECTIVES_HAVE_CORE 1
#    include <nova/Live/Component.hpp>
#  endif
#  if __has_include(<nova/Live.hpp>)
#    include <nova/Live.hpp>
#  endif
#endif
#ifndef NOVA_LIVE_DIRECTIVES_HAVE_CORE
#include <nova/Live/_CoreFallback.hpp>
#endif

// ---- client runtime script ----
// Asli: include/nova/Live/Assets.hpp (nova::Live::script() / scriptTag()).
#if defined(__has_include)
#  if __has_include(<nova/Live/Assets.hpp>)
#    define NOVA_LIVE_DIRECTIVES_HAVE_ASSETS 1
#    include <nova/Live/Assets.hpp>
#  endif
#endif
#ifndef NOVA_LIVE_DIRECTIVES_HAVE_ASSETS
#include <nova/Live/_AssetsFallback.hpp>
#endif

namespace nova {
namespace Live {
namespace directives {

namespace {

// ------------------------------------------------------------
//  Config state
// ------------------------------------------------------------

Options& optionsRef()
{
    static Options opts;
    return opts;
}

LiveRegistry*& registryRef()
{
    static LiveRegistry* reg = nullptr;
    return reg;
}

// ------------------------------------------------------------
//  Page collector
//
//  Ek page render ke dauraan jitne @script / @assets blocks mile, wo yahan
//  jama hote hain aur page render ke aakhir me ek hi baar emit hote hain.
//  Dedupe: naam diya ho to naam se, warna code ke hash se.
// ------------------------------------------------------------

struct Block {
    std::string key;
    std::string code;
};

struct PageState {
    int depth = 0;                    // kitne top-level render abhi khule hain
    std::vector<Block> scripts;
    std::vector<Block> assets;
    std::vector<std::string> componentNames;   // scoped current component
};

PageState& page()
{
    static thread_local PageState state;
    return state;
}

bool alreadyHave(const std::vector<Block>& list, const std::string& key)
{
    for (const Block& block : list) {
        if (block.key == key) return true;
    }
    return false;
}

std::string trimCopy(const std::string& text)
{
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && (text[start] == ' ' || text[start] == '\t' ||
                           text[start] == '\n' || text[start] == '\r')) {
        ++start;
    }
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t' ||
                           text[end - 1] == '\n' || text[end - 1] == '\r')) {
        --end;
    }
    return text.substr(start, end - start);
}

// block ka dedupe key: naam > current component ka naam > code ka hash
std::string blockKey(const std::string& name, const std::string& code)
{
    if (!name.empty()) return "name:" + name;
    const std::string current = page().componentNames.empty() ? std::string()
                                                             : page().componentNames.back();
    if (!current.empty()) return "component:" + current;
    return "code:" + std::to_string(std::hash<std::string>{}(trimCopy(code)));
}

// @live ki recursion hadd — ek component khud ko render kare to infinite loop
const int kMaxComponentDepth = 32;
int& componentDepth()
{
    static thread_local int depth = 0;
    return depth;
}

// JS single-quoted string ke andar safe text
std::string jsQuote(const std::string& text)
{
    std::string out = "'";
    for (char c : text) {
        if (c == '\'' || c == '\\') out += '\\';
        out += c;
    }
    out += "'";
    return out;
}

} // namespace

// ------------------------------------------------------------
//  Config
// ------------------------------------------------------------

void setOptions(const Options& opts)
{
    optionsRef() = opts;
}

const Options& options()
{
    return optionsRef();
}

void setRegistry(LiveRegistry* registry)
{
    registryRef() = registry;
}

LiveRegistry* registry()
{
    return registryRef();
}

// ------------------------------------------------------------
//  Page lifecycle
// ------------------------------------------------------------

void beginPageRender()
{
    PageState& state = page();
    if (state.depth == 0) {
        state.scripts.clear();
        state.assets.clear();
        state.componentNames.clear();
    }
    ++state.depth;
}

void endPageRender(std::string& out)
{
    PageState& state = page();
    if (state.depth > 0) --state.depth;
    if (state.depth > 0) return;      // nested render — asli page abhi chal raha hai

    // @assets pehle (wo <link>/<script src> jaise asset tags hote hain),
    // phir @script blocks (per-component JS).
    for (const Block& asset : state.assets) {
        out += "\n";
        out += asset.code;
    }
    for (const Block& scriptBlock : state.scripts) {
        out += "\n<script data-live-script>";
        out += scriptBlock.code;
        out += "</script>";
    }
    state.scripts.clear();
    state.assets.clear();
    state.componentNames.clear();
}

void abortPageRender()
{
    PageState& state = page();
    if (state.depth > 0) --state.depth;
    if (state.depth == 0) {
        state.scripts.clear();
        state.assets.clear();
        state.componentNames.clear();
    }
}

void resetPage()
{
    PageState& state = page();
    state.depth = 0;
    state.scripts.clear();
    state.assets.clear();
    state.componentNames.clear();
}

void addScriptBlock(const std::string& name, const std::string& code)
{
    if (trimCopy(code).empty()) return;
    const std::string key = blockKey(name, code);
    PageState& state = page();
    if (alreadyHave(state.scripts, key)) return;      // doosra instance -> chhodo
    Block block;
    block.key = key;
    block.code = code;
    state.scripts.push_back(std::move(block));
}

void addAssetBlock(const std::string& name, const std::string& code)
{
    if (trimCopy(code).empty()) return;
    const std::string key = blockKey(name, code);
    PageState& state = page();
    if (alreadyHave(state.assets, key)) return;
    Block block;
    block.key = key;
    block.code = code;
    state.assets.push_back(std::move(block));
}

std::size_t pendingScriptCount()
{
    return page().scripts.size();
}

std::size_t pendingAssetCount()
{
    return page().assets.size();
}

// ------------------------------------------------------------
//  Scoped current component name
// ------------------------------------------------------------

void pushComponentName(const std::string& name)
{
    page().componentNames.push_back(name);
}

void popComponentName()
{
    if (!page().componentNames.empty()) page().componentNames.pop_back();
}

std::string currentComponentName()
{
    return page().componentNames.empty() ? std::string() : page().componentNames.back();
}

// ------------------------------------------------------------
//  @live / @livewire
// ------------------------------------------------------------

std::string renderComponent(const std::string& name, const Json& props)
{
    if (trimCopy(name).empty()) {
        throw TemplateError("nova::Live: @live me component ka naam khali hai");
    }

    LiveRegistry* reg = registryRef();
    if (reg == nullptr || !reg->has(name)) {
        // Unknown component: default TemplateError (saaf message), ya
        // Options::throwOnMissing == false par ek HTML comment marker.
        if (optionsRef().throwOnMissing) {
            throw TemplateError("nova::Live: component \"" + name +
                                "\" registry me nahi mila (@live('" + name + "'))");
        }
        return "<!-- nova::Live: component \"" + name + "\" nahi mila -->";
    }

    if (componentDepth() >= kMaxComponentDepth) {
        throw TemplateError("nova::Live: @live recursion bahut gehra ho gaya (component \"" +
                            name + "\") — component khud ko render kar raha hai?");
    }

    std::shared_ptr<Component> component = reg->create(name);
    if (!component) {
        if (optionsRef().throwOnMissing) {
            throw TemplateError("nova::Live: component \"" + name +
                                "\" ka factory khali component lautaya");
        }
        return "<!-- nova::Live: component \"" + name + "\" nahi bana -->";
    }

    // core Component apna naam khud nahi jaanta — registry se aaya component
    // memo.name/snapshot ke liye isi naam se pehchana jaata hai.
    component->setName(name);

    // props: ['count' => 1, 'label' => 'hi'] -> object
    if (props.isObject()) {
        for (const auto& item : props.items()) {
            component->set(item.first, item.second);
        }
    } else if (props.isArray() && !props.empty()) {
        throw TemplateError("nova::Live: @live ka doosra argument keyed array hona chahiye: "
                            "@live('" + name + "', ['prop' => value])");
    }

    component->mount();

    // Is component ke andar wale @script blocks iske naam se dedupe honge.
    ++componentDepth();
    pushComponentName(name);
    std::string html;
    try {
        html = renderComponentHtml(*component);
    } catch (...) {
        popComponentName();
        --componentDepth();
        throw;
    }
    popComponentName();
    --componentDepth();
    return html;
}

// ------------------------------------------------------------
//  Static outputs
// ------------------------------------------------------------

std::string liveStyles()
{
    // Livewire jaisa hi chhota default: loading/dirty/offline markers chhupa do.
    return "<style data-live-styles>"
           "[wire\\:loading], [wire\\:loading\\.delay], [wire\\:loading\\.inline-block], "
           "[wire\\:loading\\.inline-flex], [wire\\:loading\\.block], [wire\\:loading\\.flex], "
           "[wire\\:loading\\.table], [wire\\:loading\\.grid], [wire\\:loading\\.inline-table] "
           "{ display: none; }\n"
           "[wire\\:offline] { display: none; }\n"
           "[wire\\:dirty]:not(textarea):not(input):not(select) { display: none; }\n"
           "input[wire\\:dirty]::-webkit-outer-spin-button, "
           "input[wire\\:dirty]::-webkit-inner-spin-button { display: none; }\n"
           "</style>";
}

std::string liveScripts()
{
    return scriptTag();
}

std::string jsThis()
{
    return "$wire";
}

std::string jsEntangle(const std::string& prop)
{
    return "$wire.entangle(" + jsQuote(prop) + ")";
}

} // namespace directives
} // namespace Live
} // namespace nova
