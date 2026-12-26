// ============================================================
//  nova::CppTemplate + nova::Test self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/View/CppTemplate.hpp>
#include <nova/View/Template.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::CppTemplate")

    // ---- nova::Test macros khud theek hain? ----
    NOVA_CHECK(1 + 1 == 2);
    NOVA_CHECK_TRUE(true);
    NOVA_CHECK_FALSE(false);
    NOVA_CHECK_EQ(4, 2 + 2);
    NOVA_CHECK_NE(4, 5);
    NOVA_CHECK_LT(1, 2);
    NOVA_CHECK_LE(2, 2);
    NOVA_CHECK_GT(3, 2);
    NOVA_CHECK_GE(3, 3);
    NOVA_CHECK_STR_EQ(std::string("ab"), "ab");
    NOVA_CHECK_STR_NE(std::string("ab"), "cd");
    NOVA_CHECK_NEAR(0.1 + 0.2, 0.3, 1e-9);
    NOVA_CHECK_THROWS(throw std::runtime_error("boom"));
    NOVA_CHECK_NO_THROW({ int x = 1 + 1; (void)x; });
    NOVA_CHECK_MSG(true, "message wala check");
    NOVA_CHECK_EQ(Test::total() > 0, true);

    // ---- helpers ----
    NOVA_CHECK_STR_EQ(CppTemplate::namespaceFromPath("views/home.html"), "views_home_html");
    NOVA_CHECK_STR_EQ(CppTemplate::namespaceFromPath("a/b-c.d"), "a_b_c_d");
    NOVA_CHECK_STR_EQ(CppTemplate::namespaceFromPath(""), "nova_tpl");
    NOVA_CHECK_STR_EQ(CppTemplate::namespaceFromPath("9lives.html"), "tpl_9lives_html");
    NOVA_CHECK_STR_EQ(CppTemplate::cppStringLiteral("a\"b\\c\nd"), "\"a\\\"b\\\\c\\nd\"");
    NOVA_CHECK_STR_EQ(CppTemplate::cppStringLiteral(std::string("x\ty")), "\"x\\ty\"");

    // ---- simple compile ----
    {
        const std::string tpl = "<h1>{{ $title }}</h1>\n<p>Hi</p>\n";
        const std::string code = CppTemplate::compileToCpp(tpl, CppTemplateOptions{"render", "myapp", "home.html", true});
        NOVA_CHECK(code.find("namespace myapp {") != std::string::npos);
        NOVA_CHECK(code.find("std::string render(const nova::Json& data)") != std::string::npos);
        NOVA_CHECK(code.find("#include <nova/View/CppTemplate.hpp>") != std::string::npos);
        NOVA_CHECK(code.find("out += \"<h1>\";") != std::string::npos);
        NOVA_CHECK(code.find("nova::Template::evaluateText(\"$title\", data, true)") != std::string::npos);
        NOVA_CHECK(code.find("out += \"</h1>\\n<p>Hi</p>\\n\";") != std::string::npos);
        NOVA_CHECK(code.find("return out;") != std::string::npos);
        NOVA_CHECK(code.find("} // namespace myapp") != std::string::npos);
    }

    // ---- raw echo + comment ----
    {
        const std::string tpl = "{!! $html !!}{{-- hidden --}}ok";
        const std::string code = CppTemplate::compileToCpp(tpl);
        NOVA_CHECK(code.find("evaluateText(\"$html\", data, false)") != std::string::npos);
        NOVA_CHECK(code.find("hidden") == std::string::npos);
        NOVA_CHECK(code.find("out += \"ok\";") != std::string::npos);
    }

    // ---- @cpp block ----
    {
        const std::string tpl =
            "<ul>\n"
            "@cpp{\n"
            "    for (const auto& item : data[\"items\"].getArray()) {\n"
            "        out += \"<li>\" + esc(str(item)) + \"</li>\";\n"
            "    }\n"
            "}\n"
            "</ul>\n";
        const std::string code = CppTemplate::compileToCpp(tpl, CppTemplateOptions{"render", "t", "x.html", true});
        NOVA_CHECK(code.find("// ---- @cpp block ----") != std::string::npos);
        NOVA_CHECK(code.find("for (const auto& item : data[\"items\"].getArray())") != std::string::npos);
        NOVA_CHECK(code.find("out += \"<li>\" + esc(str(item)) + \"</li>\";") != std::string::npos);
        NOVA_CHECK(code.find("auto esc = [](const std::string& text)") != std::string::npos);
        NOVA_CHECK(code.find("auto str = [](const nova::Json& value)") != std::string::npos);
        NOVA_CHECK_EQ(static_cast<long long>(CppTemplate::cppBlockCount(tpl)), 1);
        NOVA_CHECK(CppTemplate::hasCppBlocks(tpl));
        NOVA_CHECK(!CppTemplate::hasCppBlocks("<p>no code</p>"));
    }

    // ---- @cpp block me braces, strings, comments ----
    {
        const std::string tpl =
            "@cpp{ if (true) { out += \"}\"; } // } comment\n }"
            "{{ $x }}";
        NOVA_CHECK_TRUE(CppTemplate::validate(tpl));
        const std::string code = CppTemplate::compileToCpp(tpl);
        NOVA_CHECK(code.find("if (true) { out += \"}\"; }") != std::string::npos);
        NOVA_CHECK(code.find("evaluateText(\"$x\"") != std::string::npos);
    }

    // ---- errors ----
    {
        std::string error;
        NOVA_CHECK(!CppTemplate::validate("@cpp{ out += \"x\"; ", &error));
        NOVA_CHECK(!error.empty());
        error.clear();
        NOVA_CHECK(!CppTemplate::validate("{{ $x ", &error));
        error.clear();
        NOVA_CHECK(!CppTemplate::validate("{{-- note", &error));
        error.clear();
        NOVA_CHECK(!CppTemplate::validate("@if($x) hi @endif", &error));
        NOVA_CHECK(error.find("@if") != std::string::npos);
        error.clear();
        NOVA_CHECK(!CppTemplate::validate("@cpp out += \"x\";", &error));
        error.clear();
        NOVA_CHECK(!CppTemplate::validate("{{ $x + }}", &error));

        bool threw = false;
        try {
            (void)CppTemplate::compileToCpp("@cpp{ unclosed");
        } catch (const TemplateError&) {
            threw = true;
        }
        NOVA_CHECK(threw);
    }

    // ---- options ----
    {
        const std::string tpl = "hi";
        const std::string noNs = CppTemplate::compileToCpp(tpl, CppTemplateOptions{"renderHome", "", "", true});
        NOVA_CHECK(noNs.find("namespace") == std::string::npos);
        NOVA_CHECK(noNs.find("std::string renderHome(const nova::Json& data)") != std::string::npos);
        const std::string noPrologue = CppTemplate::compileToCpp(tpl, CppTemplateOptions{"render", "ns", "", false});
        NOVA_CHECK(noPrologue.find("#include") == std::string::npos);
        NOVA_CHECK(noPrologue.find("auto esc") == std::string::npos);
        NOVA_CHECK(noPrologue.find("namespace ns {") != std::string::npos);
        const std::string def = CppTemplate::compileToCpp(tpl);
        NOVA_CHECK(def.find("std::string render(const nova::Json& data)") != std::string::npos);
    }

    // ---- @word jo directive nahi hai -> literal text ----
    {
        const std::string code = CppTemplate::compileToCpp("<p>mail me @you.com</p>");
        NOVA_CHECK(code.find("@you.com") != std::string::npos);
    }

    // ---- Template::helper + evaluate ----
    {
        Template::helper("double_it", [](const std::vector<Json>& args) {
            return Json(args.empty() ? 0 : args[0].toInt() * 2);
        });
        NOVA_CHECK(Template::hasHelper("double_it"));
        NOVA_CHECK(!Template::hasHelper("nope"));
        const Template tpl;
        NOVA_CHECK_STR_EQ(tpl.render("{{ double_it(21) }}", Json::object()), "42");
        NOVA_CHECK_STR_EQ(tpl.render("{{ double_it($n) }}", Json::object({{"n", 5}})), "10");
        NOVA_CHECK_STR_EQ(tpl.render("@if(double_it(3) == 6)yes@endif", Json::object()), "yes");

        // helper escape kare ya na kare — jo return kare wahi
        Template::helper("bold", [](const std::vector<Json>& args) {
            return Json("<b>" + (args.empty() ? std::string() : args[0].asString()) + "</b>");
        });
        NOVA_CHECK_STR_EQ(tpl.render("{{ bold('x') }}", Json::object()), "&lt;b&gt;x&lt;/b&gt;");
        NOVA_CHECK_STR_EQ(tpl.render("{!! bold('x') !!}", Json::object()), "<b>x</b>");

        Template::clearHelpers();
        NOVA_CHECK(!Template::hasHelper("double_it"));
        NOVA_CHECK_THROWS((void)tpl.render("{{ double_it(1) }}", Json::object()));

        // evaluate API
        NOVA_CHECK_EQ(Template::evaluate("1 + 2 * 3", Json::object()).toInt(), 7);
        NOVA_CHECK_STR_EQ(Template::evaluateText("$name", Json::object({{"name", "Nova"}})), "Nova");
        NOVA_CHECK_STR_EQ(Template::evaluateText("$html", Json::object({{"html", "<b>"}})), "&lt;b&gt;");
        NOVA_CHECK_STR_EQ(Template::evaluateText("$html", Json::object({{"html", "<b>"}}), false), "<b>");
        NOVA_CHECK_STR_EQ(Template::text(Json(42)), "42");
        NOVA_CHECK_STR_EQ(Template::text(Json()), "");
        NOVA_CHECK_STR_EQ(Template::text(Json(true)), "true");
    }

NOVA_TEST_END()
