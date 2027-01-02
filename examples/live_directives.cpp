// ============================================================
//  examples/live_directives.cpp — nova::Live template directives
//
//  @live / @livewire, @this, @entangle, @script, @assets,
//  @teleport, @persist, @island, @liveStyles, @liveScripts
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_live_directives
//      ./build/example_live_directives
// ============================================================

#include <nova/Live/Directives.hpp>
#include <nova/View/Template.hpp>

#include <iostream>
#include <memory>
#include <string>

#if defined(__has_include)
#  if __has_include(<nova/Live/Component.hpp>)
#    define NOVA_EXAMPLE_LIVE_HAVE_CORE 1
#    include <nova/Live/Component.hpp>
#  endif
#  if __has_include(<nova/Live.hpp>)
#    include <nova/Live.hpp>
#  endif
#endif
#ifndef NOVA_EXAMPLE_LIVE_HAVE_CORE
#include <nova/Live/_CoreFallback.hpp>
#endif

using namespace nova;

// Ek chhota counter component: apna @script block bhi laata hai.
class Counter : public Live::Component {
public:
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
};

int main()
{
    // registry app start me ek baar di jati hai
    Live::LiveRegistry registry;
    registry.add("counter", []() { return std::make_shared<Counter>(); });
    Live::directives::setRegistry(&registry);

    Template tpl;

    const std::string page =
        "<!doctype html>\n<html>\n<head>@liveStyles</head>\n<body>\n"
        "@live('counter', ['count' => 3, 'label' => 'Hi'])\n"
        "@live('counter', ['count' => 4, 'label' => 'Do'])\n"          // doosra instance -> @script ek hi baar
        "@teleport('#modal')<p>modal me</p>@endteleport\n"
        "@persist('player')<audio controls></audio>@endpersist\n"
        "@island<p>{{ $stats }}</p>@endisland\n"
        "<input x-model=\"@entangle('query')\">\n"
        "@liveScripts\n"
        "</body>\n</html>\n";

    Json data = Json::object();
    data["stats"] = 42;
    std::cout << tpl.render(page, data) << "\n";

    // unknown component: default error, option se HTML comment
    Live::directives::Options opts;
    opts.throwOnMissing = false;
    Live::directives::setOptions(opts);
    std::cout << tpl.render("@live('missing')") << "\n";

    Live::directives::setRegistry(nullptr);
    return 0;
}
