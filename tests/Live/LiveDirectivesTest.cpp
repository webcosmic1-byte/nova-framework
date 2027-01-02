// ============================================================
//  nova::Live template directives — self-check
//
//  Ye test sirf directives ka behaviour dekhta hai (template engine +
//  directives). Component core asli ho ya fallback (_CoreFallback.hpp),
//  dono ke saath chalta hai — isliye __has_include se wahi headers
//  include kiye jate hain jo Directives.cpp use karta hai.
// ============================================================

#include <nova/Live/Directives.hpp>
#include <nova/Test.hpp>
#include <nova/View/Template.hpp>

#include <memory>
#include <string>
#include <vector>

#if defined(__has_include)
#  if __has_include(<nova/Live/Component.hpp>)
#    define NOVA_TEST_LIVE_HAVE_CORE 1
#    include <nova/Live/Component.hpp>
#  endif
#  if __has_include(<nova/Live.hpp>)
#    include <nova/Live.hpp>
#  endif
#endif
#ifndef NOVA_TEST_LIVE_HAVE_CORE
#include <nova/Live/_CoreFallback.hpp>
#endif

using namespace nova;

namespace {

// ------------------------------------------------------------
//  chhote test components
// ------------------------------------------------------------

// Counter: count prop, ek button, aur apna @script block.
class CounterComponent : public Live::Component {
public:
    // asli core me property pehle declare karni padti hai (addProperty);
    // @live ke props inhi declared properties par set hote hain.
    CounterComponent()
    {
        addProperty("count", Json());
        addProperty("label", Json());
    }

    void mount() override { ++mountCalls; }

    std::string render() override
    {
        Template tpl;
        Json data = Json::object();
        data["count"] = get("count");
        data["label"] = get("label");
        return tpl.render(
            "<button wire:click=\"inc\" onclick=\"@this.increment()\">{{ $label }}: {{ $count }}</button>"
            "@script('counter')window.__counter = window.__counter || 0;@endscript",
            data);
    }

    int mountCalls = 0;
};

// Card: doosre component (@live) ko andar render karta hai -> nested @live.
class CardComponent : public Live::Component {
public:
    CardComponent() { addProperty("title", Json()); }

    std::string render() override
    {
        Template tpl;
        Json data = Json::object();
        data["title"] = get("title");
        return tpl.render("<section><h2>{{ $title }}</h2>@live('counter', ['count' => 7, 'label' => 'in'])</section>",
                          data);
    }
};

// SelfComponent: khud ko render karta hai -> recursion guard check.
class SelfComponent : public Live::Component {
public:
    std::string render() override
    {
        Template tpl;
        return tpl.render("@live('self')", Json::object());
    }
};

// ------------------------------------------------------------
//  helpers
// ------------------------------------------------------------

bool contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

std::size_t countOf(const std::string& haystack, const std::string& needle)
{
    std::size_t count = 0;
    std::size_t pos = 0;
    while ((pos = haystack.find(needle, pos)) != std::string::npos) {
        ++count;
        pos += needle.size();
    }
    return count;
}

// har test ke shuru me: registry pointer, options aur page collector reset.
// registry ko copy/reset nahi karte — asli core ka LiveRegistry copy-able
// na ho sakta hai — bas jo factory chahiye wo add kar dete hain.
void setup(Live::LiveRegistry& registry)
{
    if (!registry.has("counter")) {
        registry.add("counter", []() { return std::make_shared<CounterComponent>(); });
    }
    if (!registry.has("card")) {
        registry.add("card", []() { return std::make_shared<CardComponent>(); });
    }
    if (!registry.has("self")) {
        registry.add("self", []() { return std::make_shared<SelfComponent>(); });
    }
    Live::directives::setRegistry(&registry);
    Live::directives::setOptions(Live::directives::Options());
    Live::directives::resetPage();
}

} // namespace

NOVA_TEST_MAIN("nova::Live template directives")
{
    Live::LiveRegistry registry;

    Template tpl;

    // ---------- 1. @live ek component render karta hai ----------
    setup(registry);
    {
        const std::string html = tpl.render("@live('counter', ['count' => 3, 'label' => 'Hi'])");
        NOVA_CHECK_TRUE(contains(html, "<div wire:id=\""));
        NOVA_CHECK_TRUE(contains(html, "wire:snapshot=\""));
        NOVA_CHECK_TRUE(contains(html, "wire:name=\"counter\""));
        NOVA_CHECK_TRUE(contains(html, "Hi: 3"));
        // @script body page ke aakhir me <script data-live-script> me aaya
        NOVA_CHECK_TRUE(contains(html, "<script data-live-script>"));
        NOVA_CHECK_TRUE(contains(html, "window.__counter"));
        // @this -> $wire, wire:click attribute jaisa hai waisa hi raha
        NOVA_CHECK_TRUE(contains(html, "wire:click=\"inc\""));
        NOVA_CHECK_TRUE(contains(html, "onclick=\"$wire.increment()\""));
    }

    // ---------- 2. @live bina props ----------
    setup(registry);
    {
        const std::string html = tpl.render("@live('counter')");
        NOVA_CHECK_TRUE(contains(html, "wire:name=\"counter\""));
        NOVA_CHECK_TRUE(contains(html, ": "));      // label/count khali (null -> "")
    }

    // ---------- 3. @livewire alias ----------
    setup(registry);
    {
        const std::string html = tpl.render("@livewire('counter', ['count' => 9, 'label' => 'W'])");
        NOVA_CHECK_TRUE(contains(html, "wire:name=\"counter\""));
        NOVA_CHECK_TRUE(contains(html, "W: 9"));
    }

    // ---------- 4. unknown component: default = TemplateError ----------
    setup(registry);
    {
        NOVA_CHECK_THROWS(tpl.render("@live('nope')"));
        bool threw = false;
        try {
            tpl.render("@live('nope')");
        } catch (const TemplateError& error) {
            threw = true;
            NOVA_CHECK_TRUE(contains(error.what(), "nope"));
            NOVA_CHECK_TRUE(contains(error.what(), "registry"));
        }
        NOVA_CHECK_TRUE(threw);
    }

    // ---------- 5. unknown component: option off -> HTML comment marker ----------
    setup(registry);
    {
        Live::directives::Options opts;
        opts.throwOnMissing = false;
        Live::directives::setOptions(opts);
        const std::string html = tpl.render("@live('nope')");
        NOVA_CHECK_TRUE(contains(html, "<!-- nova::Live:"));
        NOVA_CHECK_TRUE(contains(html, "nope"));
    }

    // ---------- 6. registry hi nahi diya -> error (throw mode) ----------
    setup(registry);
    {
        Live::directives::setRegistry(nullptr);
        NOVA_CHECK_THROWS(tpl.render("@live('counter')"));
    }

    // ---------- 7. props: nested array / bool / number / string ----------
    setup(registry);
    {
        // props ka Json evaluate hota hai (expression engine se) -> snapshot me
        // base64 hoke jata hai, isliye yahan sirf ye check ki render chala
        const std::string html =
            tpl.render("@live('counter', ['count' => 1 + 1, 'label' => upper('x')])");
        NOVA_CHECK_TRUE(contains(html, "wire:name=\"counter\""));
        const std::string nested =
            tpl.render("@live('counter', ['count' => ['a' => [1, 2, 3]], 'label' => 'n'])");
        NOVA_CHECK_TRUE(contains(nested, "wire:name=\"counter\""));
    }

    // ---------- 8. galat props (positional array) -> saaf error ----------
    setup(registry);
    {
        NOVA_CHECK_THROWS(tpl.render("@live('counter', [1, 2, 3])"));
    }

    // ---------- 9. @live naam variable se bhi ----------
    setup(registry);
    {
        Json data = Json::object();
        data["which"] = "counter";
        data["n"] = 42;
        const std::string html = tpl.render("@live($which, ['count' => $n, 'label' => 'V'])", data);
        NOVA_CHECK_TRUE(contains(html, "wire:name=\"counter\""));
        NOVA_CHECK_TRUE(contains(html, "V: 42"));
    }

    // ---------- 10. nested @live (component ke andar component) ----------
    setup(registry);
    {
        const std::string html = tpl.render("@live('card', ['title' => 'Box'])");
        NOVA_CHECK_TRUE(contains(html, "wire:name=\"card\""));
        NOVA_CHECK_TRUE(contains(html, "<h2>Box</h2>"));
        NOVA_CHECK_TRUE(contains(html, "wire:name=\"counter\""));
        NOVA_CHECK_TRUE(contains(html, "in: 7"));
        // andar wala @script bhi page ke collector me aaya
        NOVA_CHECK_TRUE(contains(html, "window.__counter"));
    }

    // ---------- 11. @script dedupe: do instance -> ek hi <script> ----------
    setup(registry);
    {
        const std::string html =
            tpl.render("@live('counter', ['count' => 1, 'label' => 'a'])"
                      "@live('counter', ['count' => 2, 'label' => 'b'])");
        NOVA_CHECK_EQ(static_cast<long long>(countOf(html, "wire:name=\"counter\"")), 2LL);
        NOVA_CHECK_EQ(static_cast<long long>(countOf(html, "<script data-live-script>")), 1LL);
    }

    // ---------- 12. @script bina naam: same code -> ek hi baar ----------
    setup(registry);
    {
        const std::string html = tpl.render(
            "@script window.__once = 1; @endscript @script window.__once = 1; @endscript");
        NOVA_CHECK_EQ(static_cast<long long>(countOf(html, "data-live-script")), 1LL);
    }

    // ---------- 13. @script naam se dedupe (code alag ho tab bhi) ----------
    setup(registry);
    {
        const std::string html = tpl.render(
            "@script('s1')window.__a = 1;@endscript @script('s1')window.__b = 2;@endscript");
        NOVA_CHECK_EQ(static_cast<long long>(countOf(html, "data-live-script")), 1LL);
        NOVA_CHECK_TRUE(contains(html, "window.__a"));
        NOVA_CHECK_FALSE(contains(html, "window.__b"));
    }

    // ---------- 14. @script page ke aakhir me aata hai ----------
    setup(registry);
    {
        const std::string html = tpl.render("<p>pehle</p>@script window.__x = 1; @endscript<p>baad</p>");
        const std::size_t scriptPos = html.find("data-live-script");
        const std::size_t lastP = html.rfind("baad");
        NOVA_CHECK_TRUE(scriptPos != std::string::npos);
        NOVA_CHECK_TRUE(lastP != std::string::npos);
        NOVA_CHECK_TRUE(scriptPos > lastP);
    }

    // ---------- 15. @script band nahi hua -> TemplateError ----------
    setup(registry);
    {
        NOVA_CHECK_THROWS(tpl.render("@script window.__x = 1;"));
    }

    // ---------- 16. @assets: ek hi baar, raw HTML ----------
    setup(registry);
    {
        const std::string html = tpl.render(
            "@assets<link rel=\"stylesheet\" href=\"/a.css\">@endassets"
            "@assets<link rel=\"stylesheet\" href=\"/a.css\">@endassets");
        NOVA_CHECK_EQ(static_cast<long long>(countOf(html, "/a.css")), 1LL);
        NOVA_CHECK_TRUE(contains(html, "<link rel=\"stylesheet\" href=\"/a.css\">"));
    }

    // ---------- 17. @assets aur @script dono: assets pehle ----------
    setup(registry);
    {
        const std::string html = tpl.render(
            "@script window.__y = 1; @endscript@assets<link href=\"/b.css\">@endassets");
        const std::size_t assetPos = html.find("/b.css");
        const std::size_t scriptPos = html.find("data-live-script");
        NOVA_CHECK_TRUE(assetPos != std::string::npos);
        NOVA_CHECK_TRUE(scriptPos != std::string::npos);
        NOVA_CHECK_TRUE(assetPos < scriptPos);
    }

    // ---------- 18. @assets band nahi hua -> TemplateError ----------
    setup(registry);
    {
        NOVA_CHECK_THROWS(tpl.render("@assets<link href=\"/x.css\">"));
    }

    // ---------- 19. @this / @entangle ----------
    setup(registry);
    {
        NOVA_CHECK_STR_EQ(tpl.render("@this"), "$wire");
        NOVA_CHECK_STR_EQ(tpl.render("@entangle('query')"), "$wire.entangle('query')");
        NOVA_CHECK_STR_EQ(tpl.render("<input x-model=\"@entangle('search')\">"),
                          "<input x-model=\"$wire.entangle('search')\">");
        NOVA_CHECK_STR_EQ(tpl.render("@this.increment()"), "$wire.increment()");
        // property ka naam variable se
        Json data = Json::object();
        data["prop"] = "count";
        NOVA_CHECK_STR_EQ(tpl.render("@entangle($prop)", data), "$wire.entangle('count')");
        // khali arg -> error
        NOVA_CHECK_THROWS(tpl.render("@entangle()"));
    }

    // ---------- 20. @teleport ----------
    setup(registry);
    {
        NOVA_CHECK_STR_EQ(tpl.render("@teleport('#modal')<p>hi</p>@endteleport"),
                          "<div wire:teleport=\"#modal\"><p>hi</p></div>");
        // andar template chalta hai
        Json data = Json::object();
        data["who"] = "nova";
        NOVA_CHECK_STR_EQ(tpl.render("@teleport('body')<b>{{ $who }}</b>@endteleport", data),
                          "<div wire:teleport=\"body\"><b>nova</b></div>");
        // selector HTML-escape hota hai
        NOVA_CHECK_STR_EQ(tpl.render("@teleport('a\"b')x@endteleport"),
                          "<div wire:teleport=\"a&quot;b\">x</div>");
        NOVA_CHECK_THROWS(tpl.render("@teleport('#m')x"));
        NOVA_CHECK_THROWS(tpl.render("@teleport()x@endteleport"));
    }

    // ---------- 21. @persist ----------
    setup(registry);
    {
        NOVA_CHECK_STR_EQ(tpl.render("@persist('player')<audio></audio>@endpersist"),
                          "<div wire:persist=\"player\"><audio></audio></div>");
        NOVA_CHECK_THROWS(tpl.render("@persist('p')x"));
        NOVA_CHECK_THROWS(tpl.render("@persist()x@endpersist"));
    }

    // ---------- 22. @island ----------
    setup(registry);
    {
        NOVA_CHECK_STR_EQ(tpl.render("@island<p>stat</p>@endisland"),
                          "<div wire:island><p>stat</p></div>");
        NOVA_CHECK_THROWS(tpl.render("@island<p>x</p>"));
        NOVA_CHECK_STR_EQ(tpl.render("@island@island<p>n</p>@endisland@endisland"),
                          "<div wire:island><div wire:island><p>n</p></div></div>");
    }

    // ---------- 23. @liveStyles ----------
    setup(registry);
    {
        const std::string css = tpl.render("@liveStyles");
        NOVA_CHECK_TRUE(contains(css, "<style"));
        NOVA_CHECK_TRUE(contains(css, "[wire\\:loading]"));
        NOVA_CHECK_TRUE(contains(css, "display: none"));
        NOVA_CHECK_TRUE(contains(css, "</style>"));
    }

    // ---------- 24. @liveScripts (scriptTag) ----------
    setup(registry);
    {
        const std::string js = tpl.render("@liveScripts");
        NOVA_CHECK_TRUE(contains(js, "<script"));
        NOVA_CHECK_TRUE(contains(js, "</script>"));
        NOVA_CHECK_FALSE(contains(js, "@liveScripts"));
    }

    // ---------- 25. wire:* attributes engine se jaisa hai waisa nikalte hain ----------
    setup(registry);
    {
        const std::string source =
            "<div wire:id=\"a\" wire:key=\"k1\" wire:poll.5s=\"tick\" x-on:click=\"open = true\">"
            "@if($on)<span wire:loading wire:target=\"save\">{{ $name }}</span>@endif"
            "<input wire:model.live.debounce.300ms=\"q\">"
            "</div>";
        Json data = Json::object();
        data["on"] = true;
        data["name"] = "Ravi";
        const std::string html = tpl.render(source, data);
        NOVA_CHECK_STR_EQ(html,
                          "<div wire:id=\"a\" wire:key=\"k1\" wire:poll.5s=\"tick\" x-on:click=\"open = true\">"
                          "<span wire:loading wire:target=\"save\">Ravi</span>"
                          "<input wire:model.live.debounce.300ms=\"q\">"
                          "</div>");
        // @if false -> body gaya, par attribute text kahin nahi toota
        data["on"] = false;
        const std::string hidden = tpl.render(source, data);
        NOVA_CHECK_FALSE(contains(hidden, "wire:loading"));
        NOVA_CHECK_TRUE(contains(hidden, "wire:model.live.debounce.300ms=\"q\""));
    }

    // ---------- 26. @live @if ke andar ----------
    setup(registry);
    {
        Json data = Json::object();
        data["show"] = true;
        const std::string shown = tpl.render("@if($show)@live('counter', ['count' => 5, 'label' => 'I'])@endif", data);
        NOVA_CHECK_TRUE(contains(shown, "wire:name=\"counter\""));
        NOVA_CHECK_TRUE(contains(shown, "I: 5"));
        data["show"] = false;
        const std::string hidden = tpl.render("@if($show)@live('counter', ['count' => 5, 'label' => 'I'])@endif", data);
        NOVA_CHECK_FALSE(contains(hidden, "wire:name"));
    }

    // ---------- 27. @foreach me @live (har item ka apna component) ----------
    setup(registry);
    {
        Json data = Json::object();
        data["items"] = Json::array({"a", "b"});
        const std::string html =
            tpl.render("@foreach($items as $it)@live('counter', ['count' => 1, 'label' => $it])@endforeach", data);
        NOVA_CHECK_EQ(static_cast<long long>(countOf(html, "wire:name=\"counter\"")), 2LL);
        NOVA_CHECK_TRUE(contains(html, "a: 1"));
        NOVA_CHECK_TRUE(contains(html, "b: 1"));
        // script phir bhi ek hi baar
        NOVA_CHECK_EQ(static_cast<long long>(countOf(html, "data-live-script")), 1LL);
    }

    // ---------- 28. @live ke baad ka text aur script ka order ----------
    setup(registry);
    {
        const std::string html = tpl.render("@live('counter', ['count' => 4, 'label' => 'L'])<p>tail</p>");
        NOVA_CHECK_TRUE(contains(html, "L: 4"));
        NOVA_CHECK_TRUE(html.rfind("data-live-script") > html.rfind("<p>tail</p>"));
    }

    // ---------- 29. recursion guard ----------
    setup(registry);
    {
        NOVA_CHECK_THROWS(tpl.render("@live('self')"));
    }

    // ---------- 30. Template::validate / hasDirective ----------
    {
        NOVA_CHECK_TRUE(Template::validate("@live('counter', ['count' => 1])"));
        NOVA_CHECK_TRUE(Template::validate("@teleport('#m')x@endteleport"));
        NOVA_CHECK_FALSE(Template::validate("@teleport('#m')x"));
        NOVA_CHECK_TRUE(Template::hasDirective("@live('a')", "live"));
        NOVA_CHECK_TRUE(Template::hasDirective("@livewire('a')", "livewire"));
        NOVA_CHECK_TRUE(Template::hasDirective("@liveScripts", "liveScripts"));
    }

    // ---------- 31. error ke baad collector saaf (agli render pe leak nahi) ----------
    setup(registry);
    {
        bool threw = false;
        try {
            tpl.render("@script window.__leak = 1; @endscript@live('nope')");
        } catch (const TemplateError&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_EQ(static_cast<long long>(Live::directives::pendingScriptCount()), 0LL);
        const std::string clean = tpl.render("<p>saaf</p>");
        NOVA_CHECK_STR_EQ(clean, "<p>saaf</p>");
        NOVA_CHECK_FALSE(contains(clean, "window.__leak"));
    }

    // ---------- 32. nested render (@include) me bhi wahi page collector ----------
    setup(registry);
    {
        const std::string html = tpl.render(
            "@script('outer')window.__o = 1;@endscript"
            "@if(true)@script('inner')window.__i = 2;@endscript@endif");
        NOVA_CHECK_EQ(static_cast<long long>(countOf(html, "data-live-script")), 2LL);
        NOVA_CHECK_TRUE(contains(html, "window.__o"));
        NOVA_CHECK_TRUE(contains(html, "window.__i"));
    }

    // safai: registry pointer hata do (doosre test ka global state na bigde)
    Live::directives::setRegistry(nullptr);
    Live::directives::resetPage();
}
NOVA_TEST_END();
