// ============================================================
//  Blade-style directives self-check (@extends, @section, @push, ...)
//  (nova::Test macros use kiye — dekho include/nova/Test.hpp)
// ============================================================

#include <nova/Test.hpp>

#include <nova/File/FileSystem.hpp>
#include <nova/Http/Router.hpp>
#include <nova/View/Template.hpp>
#include <nova/View/View.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Template (Blade features)")

    const std::string dir = "nova_blade_test_dir";
    FileSystem::removeAll(dir);
    FileSystem::createDirectories(dir);

    // ---- layout files ----
    FileSystem::writeAll(dir + "/layout.nova",
        "<html><head><title>@yield('title', 'Default')</title></head>\n"
        "<body>\n"
        "@section('sidebar')\n"
        "  <aside>master sidebar</aside>\n"
        "@show\n"
        "<main>@yield('content')</main>\n"
        "@stack('scripts')\n"
        "</body></html>");

    FileSystem::writeAll(dir + "/child.nova",
        "@extends('layout')\n"
        "@section('title', 'Home Page')\n"
        "@section('sidebar')\n"
        "  @parent\n"
        "  <p>child sidebar</p>\n"
        "@endsection\n"
        "@section('content')\n"
        "  <h1>Hello {{ $name }}</h1>\n"
        "@endsection\n"
        "@push('scripts')\n"
        "<script>child()</script>\n"
        "@endpush\n");

    FileSystem::writeAll(dir + "/partial.nova", "[partial {{ $name }} {{ $extra }}]");
    FileSystem::writeAll(dir + "/row.nova", "<li>{{ $item }}</li>");
    FileSystem::writeAll(dir + "/empty_row.nova", "<li>kuch nahi</li>");

    Template tpl(dir);
    Json data = Json::object({{"name", "Nova"}});

    // ---- @extends / @section / @yield / @parent / @show / @push / @stack ----
    {
        const std::string html = tpl.renderNamed("child", data);
        NOVA_CHECK(html.find("<title>Home Page</title>") != std::string::npos);
        NOVA_CHECK(html.find("<aside>master sidebar</aside>") != std::string::npos);
        NOVA_CHECK(html.find("<p>child sidebar</p>") != std::string::npos);
        NOVA_CHECK(html.find("<h1>Hello Nova</h1>") != std::string::npos);
        NOVA_CHECK(html.find("<script>child()</script>") != std::string::npos);
        NOVA_CHECK(html.find("master sidebar") < html.find("child sidebar"));
        // layout akela render ho to @show apna content deta hai
        const std::string alone = tpl.renderNamed("layout", data);
        NOVA_CHECK(alone.find("<title>Default</title>") != std::string::npos);
        NOVA_CHECK(alone.find("<aside>master sidebar</aside>") != std::string::npos);
        NOVA_CHECK(alone.find("<main></main>") != std::string::npos);
    }

    // ---- @section inline, @append, @overwrite ----
    {
        const std::string t1 = "@section('t', 'Inline Title'){{-- --}}@yield('t')";
        NOVA_CHECK_STR_EQ(tpl.render(t1, data), "Inline Title");

        const std::string t2 =
            "@section('s')A@endsection"
            "@section('s')B@append"
            "@section('s')C@overwrite"
            "[@yield('s')]";
        NOVA_CHECK_STR_EQ(tpl.render(t2, data), "[C]");
    }

    // ---- @prepend + @stack order ----
    {
        const std::string t =
            "@push('js')two@endpush"
            "@prepend('js')one@endprepend"
            "@push('js')three@endpush"
            "[@stack('js')]";
        NOVA_CHECK_STR_EQ(tpl.render(t, data), "[onetwothree]");
        NOVA_CHECK_STR_EQ(tpl.render("x@stack('none')y", data), "xy");
    }

    // ---- @forelse / @empty ----
    {
        const std::string t =
            "@forelse($items as $item)[{{ $item }}]@empty[none]@endforelse";
        NOVA_CHECK_STR_EQ(tpl.render(t, Json::object({{"items", Json::array({1, 2, 3})}})), "[1][2][3]");
        NOVA_CHECK_STR_EQ(tpl.render(t, Json::object({{"items", Json::array()}})), "[none]");
        NOVA_CHECK_STR_EQ(tpl.render(t, Json::object()), "[none]");
    }

    // ---- @unless / @isset / @empty ... @endempty ----
    {
        NOVA_CHECK_STR_EQ(tpl.render("@unless($ok)no@else yes@endunless", Json::object({{"ok", false}})), "no");
        NOVA_CHECK_STR_EQ(tpl.render("@unless($ok)no@else yes@endunless", Json::object({{"ok", true}})), " yes");
        NOVA_CHECK_STR_EQ(tpl.render("@isset($x)set@endisset", Json::object({{"x", "v"}})), "set");
        NOVA_CHECK_STR_EQ(tpl.render("@isset($x)set@endisset", Json::object()), "");
        NOVA_CHECK_STR_EQ(tpl.render("@isset($x)set@endisset", Json::object({{"x", 0}})), "set");
        NOVA_CHECK_STR_EQ(tpl.render("@empty($list)khali@else bhara@endempty", Json::object({{"list", Json::array()}})), "khali");
        NOVA_CHECK_STR_EQ(tpl.render("@empty($list)khali@else bhara@endempty", Json::object({{"list", Json::array({1})}})), " bhara");
    }

    // ---- @switch / @case / @default ----
    {
        const std::string t = "@switch($n)@case(1)one@break@case(2)two@break@default other@endswitch";
        NOVA_CHECK_STR_EQ(tpl.render(t, Json::object({{"n", 1}})), "one");
        NOVA_CHECK_STR_EQ(tpl.render(t, Json::object({{"n", 2}})), "two");
        NOVA_CHECK_STR_EQ(tpl.render(t, Json::object({{"n", 9}})), " other");
        NOVA_CHECK_STR_EQ(tpl.render("@switch($s)@case('a')A@break@endswitch", Json::object({{"s", "a"}})), "A");
    }

    // ---- @break / @continue ----
    {
        const Json items = Json::object({{"items", Json::array({1, 2, 3, 4})}});
        NOVA_CHECK_STR_EQ(tpl.render("@foreach($items as $i)@if($i == 3)@break @endif{{ $i }}@endforeach", items), "12");
        NOVA_CHECK_STR_EQ(tpl.render("@foreach($items as $i)@break($i == 3){{ $i }}@endforeach", items), "12");
        NOVA_CHECK_STR_EQ(tpl.render("@foreach($items as $i)@continue($i == 2){{ $i }}@endforeach", items), "134");
        NOVA_CHECK_STR_EQ(tpl.render("@for($i = 0; $i < 5; $i++)@continue($i == 1)@break($i == 4){{ $i }}@endfor", items), "023");
        NOVA_CHECK_STR_EQ(tpl.render("@while($n > 0){{ $n }}@set($n = $n - 1)@break($n == 1)@endwhile",
                                      Json::object({{"n", 3}})), "32");
    }

    // ---- @php / @verbatim / @once ----
    {
        NOVA_CHECK_STR_EQ(tpl.render("@php $x = 2; $y = $x + 3 @endphp{{ $y }}", data), "5");
        NOVA_CHECK_STR_EQ(tpl.render("@php($z = 10){{ $z }}", data), "10");
        NOVA_CHECK_STR_EQ(tpl.render("@verbatim{{ $x }} @if(true) @endverbatim", data), "{{ $x }} @if(true) ");
        NOVA_CHECK_STR_EQ(tpl.render("@foreach($items as $i)@once[X]@endonce@endforeach",
                                      Json::object({{"items", Json::array({1, 2, 3})}})), "[X]");
    }

    // ---- @hasSection / @sectionMissing ----
    {
        const std::string t = "@section('s')x@endsection@hasSection('s')has@else no@endif|@sectionMissing('z')missing@endif";
        NOVA_CHECK_STR_EQ(tpl.render(t, data), "has|missing");
        const std::string t2 = "@hasSection('s')has@else no@endif|@sectionMissing('z')missing@else ok@endif";
        NOVA_CHECK_STR_EQ(tpl.render(t2, data), " no|missing");
    }

    // ---- @class / @style / attr flags ----
    {
        NOVA_CHECK_STR_EQ(tpl.render("@class(['p-4', 'font-bold' => $on, 'hidden' => $off])",
                                      Json::object({{"on", true}, {"off", false}})),
                          "class=\"p-4 font-bold\"");
        NOVA_CHECK_STR_EQ(tpl.render("@style(['color: red', 'font-weight: bold' => $bold])",
                                      Json::object({{"bold", true}})),
                          "style=\"color: red; font-weight: bold\"");
        NOVA_CHECK_STR_EQ(tpl.render("<input @checked($c) @selected($c) @disabled($c) @readonly($c) @required($c)>",
                                      Json::object({{"c", true}})),
                          "<input checked selected disabled readonly required>");
        NOVA_CHECK_STR_EQ(tpl.render("<input @checked($c)>", Json::object({{"c", false}})), "<input >");
    }

    // ---- @dump / @method / @csrf ----
    {
        NOVA_CHECK_STR_EQ(tpl.render("@dump($v)", Json::object({{"v", 42}})), "42");
        NOVA_CHECK_STR_EQ(tpl.render("@method('PUT')", data),
                          "<input type=\"hidden\" name=\"_method\" value=\"PUT\">");
        Template::setCsrfToken("tok-123");
        NOVA_CHECK_STR_EQ(Template::csrfToken(), "tok-123");
        NOVA_CHECK_STR_EQ(tpl.render("@csrf", data),
                          "<input type=\"hidden\" name=\"_token\" value=\"tok-123\">");
    }

    // ---- @error ----
    {
        const Json withErrors = Json::object({{"errors", Json::object({{"email", "Email galat hai"}})}});
        NOVA_CHECK_STR_EQ(tpl.render("@error('email')<span>{{ $message }}</span>@enderror", withErrors),
                          "<span>Email galat hai</span>");
        NOVA_CHECK_STR_EQ(tpl.render("@error('name')<span>{{ $message }}</span>@enderror", withErrors), "");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $message }}", withErrors), "");     // message bahar leak nahi hota
    }

    // ---- @include variants ----
    {
        NOVA_CHECK_STR_EQ(tpl.render("@include('partial')", Json::object({{"name", "N"}})),
                          "[partial N ]");
        NOVA_CHECK_STR_EQ(tpl.render("@include('partial', ['extra' => 'E'])", Json::object({{"name", "N"}})),
                          "[partial N E]");
        NOVA_CHECK_STR_EQ(tpl.render("@includeWhen($yes, 'partial', ['extra' => 'E'])",
                                      Json::object({{"yes", true}, {"name", "N"}})), "[partial N E]");
        NOVA_CHECK_STR_EQ(tpl.render("@includeWhen($yes, 'partial')",
                                      Json::object({{"yes", false}, {"name", "N"}})), "");
        NOVA_CHECK_STR_EQ(tpl.render("@includeUnless($no, 'partial')",
                                      Json::object({{"no", false}, {"name", "N"}})), "[partial N ]");
        NOVA_CHECK_STR_EQ(tpl.render("@includeIf('nope')", data), "");
        NOVA_CHECK_STR_EQ(tpl.render("@includeIf('partial')", Json::object({{"name", "N"}})), "[partial N ]");
        NOVA_CHECK_STR_EQ(tpl.render("@includeFirst(['nope', 'partial'], ['extra' => 'F'])",
                                      Json::object({{"name", "N"}})), "[partial N F]");
    }

    // ---- @each ----
    {
        const Json items = Json::object({{"items", Json::array({"a", "b"})}});
        NOVA_CHECK_STR_EQ(tpl.render("@each('row', $items, 'item')", items), "<li>a</li><li>b</li>");
        NOVA_CHECK_STR_EQ(tpl.render("@each('row', $items, 'item', 'empty_row')",
                                      Json::object({{"items", Json::array()}})), "<li>kuch nahi</li>");
    }

    // ---- nested @include bhi sections dekh leta hai, @extends loop se bachta hai ----
    {
        FileSystem::writeAll(dir + "/selfext.nova", "@extends('selfext')hi");
        bool threw = false;
        try {
            (void)tpl.renderNamed("selfext", data);
        } catch (const std::exception&) {
            threw = true;
        }
        NOVA_CHECK(threw);
    }

    // ---- routes se view ko data bhejna ----
    {
        View::setPath(dir);
        const Http::Response res = nova::view("partial", Json::object({{"name", "R"}, {"extra", "X"}}));
        NOVA_CHECK_EQ(res.status(), 200);
        NOVA_CHECK_STR_EQ(res.contentType(), "text/html; charset=utf-8");
        NOVA_CHECK_STR_EQ(res.body(), "[partial R X]");

        Router router;
        router.view("/home", "partial", Json::object({{"name", "Route"}, {"extra", "!"}}));
        NOVA_CHECK(router.has("GET", "/home"));
        Http::Request req = Http::Request::create("GET", "/home");
        Http::Response out;
        router.handle(req, out);
        NOVA_CHECK_EQ(out.status(), 200);
        NOVA_CHECK_STR_EQ(out.body(), "[partial Route !]");

        // route me View::make se bhi data ja sakta hai
        router.get("/page", [](const Http::Request&, Http::Response& r) {
            View v = View::make("partial", Json::object({{"name", "Handler"}, {"extra", "?"}}));
            r = v.toResponse();
        });
        Http::Request req2 = Http::Request::create("GET", "/page");
        Http::Response out2;
        router.handle(req2, out2);
        NOVA_CHECK_STR_EQ(out2.body(), "[partial Handler ?]");
        View::reset();
    }

    FileSystem::removeAll(dir);

NOVA_TEST_END()
