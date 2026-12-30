// ============================================================
//  ViewBugfixTest — View / CppTemplate review findings ke regression tests
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>
#include <nova/View/CppTemplate.hpp>
#include <nova/View/Template.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("View bugfix regressions")
{
    Template tpl;

    // ---- 1. @csrf: process-wide shared token nahi, per-render token ----
    {
        const std::string page1 = tpl.render("@csrf", Json::object());
        const std::string token1 = Template::lastCsrfToken();
        const std::string page2 = tpl.render("@csrf", Json::object());
        const std::string token2 = Template::lastCsrfToken();

        NOVA_CHECK(page1 != page2);                       // har render naya token
        NOVA_CHECK(token1 != token2);
        NOVA_CHECK(!token1.empty());
        NOVA_CHECK(page1.find(token1) != std::string::npos);   // caller ko token mil jata hai
        NOVA_CHECK(Template::csrfToken() != Template::csrfToken());   // har call naya

        // explicit per-request injection
        Template::setCsrfToken("tok-explicit");
        NOVA_CHECK_STR_EQ(tpl.render("@csrf", Json::object()),
                          "<input type=\"hidden\" name=\"_token\" value=\"tok-explicit\">");

        // session ka token (render data) sabse pehle
        Json data = Json::object();
        data["_token"] = Json("tok-session");
        const std::string page3 = tpl.render("@csrf", data);
        NOVA_CHECK(page3.find("tok-session") != std::string::npos);
        Template::setCsrfToken("");        // explicit token clear
    }

    // ---- 2. && / || short-circuit ----
    {
        Json falsy = Json::object();
        falsy["x"] = Json(false);
        Json truthy = Json::object();
        truthy["x"] = Json(true);

        // RHS dead branch hai -> helper call bhi nahi hota (pehle throw karta tha)
        NOVA_CHECK_NO_THROW(tpl.render("@if($x && nosuchfn())A@endif", falsy));
        NOVA_CHECK_STR_EQ(tpl.render("@if($x && nosuchfn())A@endif", falsy), "");
        NOVA_CHECK_STR_EQ(tpl.render("@if($x || nosuchfn())A@endif", truthy), "A");
        // RHS zinda hai to evaluate hota hai (helper milta hai to chalta hai)
        NOVA_CHECK_STR_EQ(tpl.render("@if($x && upper('ab'))A@endif", truthy), "A");

        NOVA_CHECK_FALSE(Template::evaluate("$x && nosuchfn()", falsy).toBool());
        NOVA_CHECK_TRUE(Template::evaluate("$x || nosuchfn()", truthy).toBool());

        // guard idiom: $user null ho to $user.name chhua hi nahi jata
        Json noUser = Json::object();
        noUser["user"] = Json();
        NOVA_CHECK_STR_EQ(tpl.render("@if($user && $user.name)yes@endif", noUser), "");
    }

    // ---- 3. non-container par member / index access: null, JsonError nahi ----
    {
        Json data = Json::object();
        data["s"] = Json("hello");
        data["arr"] = Json::array({"a", "b"});
        data["o"] = Json::parse("{\"k\":\"v\"}");

        NOVA_CHECK_STR_EQ(tpl.render("{{ $s.name }}", data), "");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $arr.name }}", data), "");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $arr[5] }}", data), "");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $arr[-1] }}", data), "");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $arr[1.5] }}", data), "");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $s[0] }}", data), "");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $arr[0] }}", data), "a");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $o.k }}", data), "v");
        NOVA_CHECK_STR_EQ(tpl.render("{{ $o.nope.deep }}", data), "");

        // module ka contract: sirf TemplateError (ya kuch bhi nahi) — JsonError nahi
        bool jsonError = false;
        try {
            (void)tpl.render("{{ $s.name }}{{ $arr[9] }}", data);
        } catch (const JsonError&) {
            jsonError = true;
        } catch (const TemplateError&) {
        }
        NOVA_CHECK_FALSE(jsonError);
    }

    // ---- 6. inline @section('n', $value) escaped ----
    {
        Json data = Json::object();
        data["t"] = Json("<script>alert(1)</script>");
        const std::string out = tpl.render("@section('title', $t)@yield('title')", data);
        NOVA_CHECK(out.find("<script>") == std::string::npos);
        NOVA_CHECK(out.find("&lt;script&gt;") != std::string::npos);

        // block section ka body HTML hai -> waise hi raw
        NOVA_CHECK_STR_EQ(tpl.render("@section('b')<b>hi</b>@endsection@yield('b')", data), "<b>hi</b>");
    }

    // ---- 8. @if() / @elseif() khaali condition -> TemplateError ----
    {
        NOVA_CHECK_THROWS(tpl.render("@if()x@endif", Json::object()));
        NOVA_CHECK_THROWS(tpl.render("@if($a)x@elseif()y@endif", Json::object()));
        NOVA_CHECK_FALSE(Template::validate("@if()x@endif"));
        NOVA_CHECK_TRUE(Template::validate("@if($a)x@else y@endif"));
    }

    // ---- 9. @break / @continue loop ke bahar -> TemplateError (std::exception) ----
    {
        bool templateError = false;
        try {
            (void)tpl.render("@break", Json::object());
        } catch (const TemplateError&) {
            templateError = true;
        } catch (...) {
        }
        NOVA_CHECK_TRUE(templateError);
        NOVA_CHECK_THROWS(tpl.render("@continue", Json::object()));

        // loop ke andar normal
        Json items = Json::object();
        items["items"] = Json::array({1, 2, 3});
        NOVA_CHECK_STR_EQ(
            tpl.render("@foreach($items as $i){{ $i }}@if($i == 2)@break@endif@endforeach", items), "12");
    }

    // ---- 10. @set compound assignment: checked arithmetic ----
    {
        Json data = Json::object();
        data["max"] = Json(9223372036854775807LL);
        data["one"] = Json(1);
        NOVA_CHECK_THROWS(tpl.render("@set($max += $one)", data));
        NOVA_CHECK_THROWS(tpl.render("@set($max++)", data));

        Json big = Json::object();
        big["big"] = Json(1e30);
        NOVA_CHECK_THROWS(tpl.render("@set($big++)", big));      // double -> long long UB nahi

        NOVA_CHECK_STR_EQ(tpl.render("@set($x = 1)@set($x += 2)@set($x++){{ $x }}", Json::object()), "4");
    }

    // ---- 11. splitArgs: trailing comma ka phantom argument ----
    {
        Json empty = Json::object();
        empty["items"] = Json::array();
        // pehle args.size()==4 ho jata tha aur khali naam wali view render hoti thi
        NOVA_CHECK_NO_THROW(tpl.render("@each('v', $items, 'item',)", empty));
        NOVA_CHECK_STR_EQ(tpl.render("@each('v', $items, 'item',)", empty), "");
        NOVA_CHECK_STR_EQ(tpl.render("@yield('n', 'def',)", empty), "def");
    }

    // ---- 12. CppTemplate: @@ escape ----
    {
        const std::string cpp = CppTemplate::compileToCpp("mail a@@if.com");
        NOVA_CHECK(cpp.find("a@if.com") != std::string::npos);
        NOVA_CHECK(CppTemplate::validate("a@@if.com"));
    }

    // ---- 13. CppTemplate: functionName / namespaceName validate ----
    {
        CppTemplateOptions badFunction;
        badFunction.functionName = "render; int x = 1; //";
        NOVA_CHECK_THROWS(CppTemplate::compileToCpp("hi", badFunction));

        CppTemplateOptions okNamespace;
        okNamespace.namespaceName = "app::views";
        NOVA_CHECK_NO_THROW(CppTemplate::compileToCpp("hi", okNamespace));

        CppTemplateOptions badNamespace;
        badNamespace.namespaceName = "app} int evil() {";
        NOVA_CHECK_THROWS(CppTemplate::compileToCpp("hi", badNamespace));
    }
}
NOVA_TEST_END()
