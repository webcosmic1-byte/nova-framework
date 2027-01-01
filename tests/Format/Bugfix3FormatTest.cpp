// ============================================================
//  nova::Format / View / GraphQL — regression tests (bugfix round 3)
//  Findings: 8 (Markdown depth), 9 (GraphQL depth), 10 (Template @show XSS),
//            18 (YAML folded blank line), 19 (YAML "1e" number),
//            20 (HtmlParser depth), 21 (Markdown escapeHtml=false),
//            22 (Ini::dump section name), 28 (CppTemplate sourceName)
//  Sab tests offline + in-process hain.
// ============================================================

#include <nova/Format.hpp>
#include <nova/Format/Markdown.hpp>
#include <nova/GraphQL/Parser.hpp>
#include <nova/GraphQL/Types.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>
#include <nova/View/CppTemplate.hpp>
#include <nova/View/Template.hpp>

#include <string>
#include <vector>

#include <nova/File/FileSystem.hpp>

using namespace nova;

NOVA_TEST_MAIN("nova::Format bugfix3")
{
    // ============================================================
    //  8: Markdown renderer me recursion depth cap
    // ============================================================
    {
        // normal nesting pehle jaisi hi chalti hai
        NOVA_CHECK_STR_EQ(Markdown::render("> a"), "<blockquote>\n<p>a</p>\n</blockquote>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("> > a"),
                          "<blockquote>\n<blockquote>\n<p>a</p>\n</blockquote>\n</blockquote>\n");

        // 200 '>' -> cap ke baad flat escaped text, stack overflow nahi
        std::string deepQuote(200, '>');
        deepQuote += " hi";
        const std::string quoted = Markdown::render(deepQuote);
        NOVA_CHECK_TRUE(quoted.find("<blockquote>") != std::string::npos);
        NOVA_CHECK_TRUE(quoted.find("hi") != std::string::npos);
        // bahut gehra hone par bhi '>' escape ho ke text ban jate hain
        NOVA_CHECK_TRUE(quoted.find("&gt;") != std::string::npos);

        // 200000 '>' — pehle ye stack overflow karta tha
        std::string hugeQuote(200000, '>');
        hugeQuote += " end";
        const std::string huge = Markdown::render(hugeQuote);
        NOVA_CHECK_TRUE(huge.find("end") != std::string::npos);

        // nested emphasis bhi cap hota hai ("*_*_*_..." jaisi line)
        std::string deepEm;
        for (int i = 0; i < 2000; ++i) deepEm += "*_";
        deepEm += "x";
        for (int i = 0; i < 2000; ++i) deepEm += "_*";
        const std::string emHtml = Markdown::render(deepEm);
        NOVA_CHECK_TRUE(emHtml.find("x") != std::string::npos);

        // nested lists bhi cap ke andar theek chalte hain
        const std::string listHtml = Markdown::render("- a\n  - b\n");
        NOVA_CHECK_TRUE(listHtml.find("<ul>") != std::string::npos);
        NOVA_CHECK_TRUE(listHtml.find("<li>b</li>") != std::string::npos);
    }

    // ============================================================
    //  21: escapeHtml = false par raw HTML nikalna chahiye
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(Markdown::render("<b>x</b>"), "<p>&lt;b&gt;x&lt;/b&gt;</p>\n");

        Markdown::Options raw;
        raw.escapeHtml = false;
        NOVA_CHECK_STR_EQ(Markdown::render("<b>x</b>", raw), "<p><b>x</b></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("<div class=\"c\">a</div>", raw),
                          "<p><div class=\"c\">a</div></p>\n");
        // default (escapeHtml = true) waisa hi rehta hai
        NOVA_CHECK_STR_EQ(Markdown::render("<script>alert(1)</script>"),
                          "<p>&lt;script&gt;alert(1)&lt;/script&gt;</p>\n");
        // code/url ka escaping raw mode me bhi bacha rehta hai
        NOVA_CHECK_STR_EQ(Markdown::render("`<b>`", raw), "<p><code>&lt;b&gt;</code></p>\n");
    }

    // ============================================================
    //  18: YAML folded (>) block scalar me khaali line newline bane
    // ============================================================
    {
        // pehle "a\n\nb" -> "a  b" (do space) ban jata tha
        const Json folded = Yaml::parse("text: >\n  a\n\n  b\n");
        NOVA_CHECK_STR_EQ(folded["text"].asString(), "a\n\nb\n");

        // bina khaali line wala fold pehle jaisa hi
        NOVA_CHECK_STR_EQ(Yaml::parse("text: >\n  line one\n  line two\n")["text"].asString(),
                          "line one line two\n");

        // literal (|) waisa hi
        NOVA_CHECK_STR_EQ(Yaml::parse("text: |\n  a\n\n  b\n")["text"].asString(), "a\n\nb\n");

        // folded strip (>) me aakhir ka newline bhi nahi
        NOVA_CHECK_STR_EQ(Yaml::parse("text: >-\n  a\n\n  b\n")["text"].asString(), "a\n\nb");
    }

    // ============================================================
    //  19: YAML scalar parser adhure number ko number nahi maane
    // ============================================================
    {
        const Json bad = Yaml::parse("x: 1e\n");
        NOVA_CHECK_TRUE(bad["x"].isString());
        NOVA_CHECK_STR_EQ(bad["x"].asString(), "1e");

        const Json bad2 = Yaml::parse("x: 1e+\n");
        NOVA_CHECK_TRUE(bad2["x"].isString());
        NOVA_CHECK_STR_EQ(bad2["x"].asString(), "1e+");

        // flow style me bhi wahi baat
        const Json flow = Yaml::parse("x: [1e, 2]\n");
        NOVA_CHECK_TRUE(flow["x"][0].isString());
        NOVA_CHECK_STR_EQ(flow["x"][0].asString(), "1e");
        NOVA_CHECK_TRUE(flow["x"][1].isNumber());

        // asli number pehle jaisa hi parse hote hain
        NOVA_CHECK_TRUE(Yaml::parse("x: 42\n")["x"].isNumber());
        NOVA_CHECK_EQ(Yaml::parse("x: 42\n")["x"].toInt(), 42);
        NOVA_CHECK_TRUE(Yaml::parse("x: 1e3\n")["x"].isNumberFloat());
        NOVA_CHECK_TRUE(Yaml::parse("x: 1.5\n")["x"].isNumberFloat());
        NOVA_CHECK_TRUE(Yaml::parse("x: -7\n")["x"].isNumber());
    }

    // ============================================================
    //  20: HtmlParser me nesting cap (unbounded depth tree nahi)
    // ============================================================
    {
        // normal HTML pehle jaisa hi
        const HtmlNode small = HtmlParser::parse("<div class=\"card\"><p>hi</p></div>");
        NOVA_CHECK_STR_EQ(small.innerText(), "hi");
        NOVA_CHECK_EQ(HtmlParser::query(small, "div.card p").size(), 1u);

        // "<div>" x 5000 -> pehle 5000 gehra tree banta tha, ab cap par flat
        std::string deep;
        for (int i = 0; i < 5000; ++i) deep += "<div>";
        deep += "deep text";
        for (int i = 0; i < 5000; ++i) deep += "</div>";

        const HtmlNode root = HtmlParser::parse(deep);
        NOVA_CHECK_STR_EQ(root.innerText(), "deep text");
        NOVA_CHECK_EQ(HtmlParser::query(root, "div").size(), 5000u);

        // tree ki asli depth cap se zyada nahi hoti (recursion safe)
        int maxDepth = 0;
        std::vector<const HtmlNode*> level{&root};
        while (!level.empty()) {
            std::vector<const HtmlNode*> next;
            for (const HtmlNode* node : level) {
                for (const HtmlNode& child : node->children) next.push_back(&child);
            }
            ++maxDepth;
            level = next;
        }
        NOVA_CHECK_TRUE(maxDepth <= 258);
    }

    // ============================================================
    //  9: GraphQL parser me recursion depth cap
    // ============================================================
    {
        // theek query pehle jaisi chalti hai
        const GraphQL::Document ok = GraphQL::parse("{ user { id name } }");
        NOVA_CHECK_EQ(ok.operations.size(), 1u);
        NOVA_CHECK_EQ(ok.operations[0].selections.size(), 1u);

        // 100 level nested selection set -> parse error (throw), crash nahi
        std::string deepSel;
        for (int i = 0; i < 100; ++i) deepSel += "{ a ";
        deepSel += "b";
        for (int i = 0; i < 100; ++i) deepSel += " }";

        NOVA_CHECK_THROWS(GraphQL::parse(deepSel));
        GraphQL::Document out;
        std::string message;
        NOVA_CHECK_FALSE(GraphQL::tryParse(deepSel, out, &message));
        NOVA_CHECK_TRUE(message.find("depth") != std::string::npos ||
                        message.find("gehra") != std::string::npos);

        // 200 level nested list value -> parse error
        std::string deepList = "{ f(x: ";
        for (int i = 0; i < 200; ++i) deepList += "[";
        deepList += "1";
        for (int i = 0; i < 200; ++i) deepList += "]";
        deepList += ") }";
        NOVA_CHECK_THROWS(GraphQL::parse(deepList));

        // 200 level nested object value -> parse error
        std::string deepObj = "{ f(x: ";
        for (int i = 0; i < 200; ++i) deepObj += "{k: ";
        deepObj += "1";
        for (int i = 0; i < 200; ++i) deepObj += "}";
        deepObj += ") }";
        NOVA_CHECK_THROWS(GraphQL::parse(deepObj));

        // 200 level nested list type -> parse error
        std::string deepType = "query ($v: ";
        for (int i = 0; i < 200; ++i) deepType += "[";
        deepType += "Int";
        for (int i = 0; i < 200; ++i) deepType += "]";
        deepType += ") { a }";
        NOVA_CHECK_THROWS(GraphQL::parse(deepType));

        // thoda gehra (cap ke andar) chalna chahiye
        std::string okDeep;
        for (int i = 0; i < 10; ++i) okDeep += "{ a ";
        okDeep += "b";
        for (int i = 0; i < 10; ++i) okDeep += " }";
        NOVA_CHECK_NO_THROW((void)GraphQL::parse(okDeep));
    }

    // ============================================================
    //  22: Ini::dump() section naam escape kare
    // ============================================================
    {
        // normal section naam byte-identical rehta hai
        Ini plain;
        plain.set("server", "port", "8080");
        NOVA_CHECK_STR_EQ(plain.dump(), "[server]\nport = 8080\n\n");

        // newline / ']' / '#' wale naam dump()->parse() me wapas wahi aate hain
        const char* trickyNames[] = {"we\nird]name", "a]b", "a#b", "semi;colon", " lead", "trail ",
                                     "qu\"ote", "back\\slash"};
        for (const char* raw : trickyNames) {
            Ini ini;
            ini.set(raw, "k", "v");
            const std::string text = ini.dump();
            // dump me raw newline nahi hona chahiye (file ek hi line me)
            NOVA_CHECK_TRUE(text.find("\n\n") != std::string::npos);
            NOVA_CHECK_NO_THROW((void)Ini::parse(text));
            const Ini back = Ini::parse(text);
            NOVA_CHECK_TRUE(back.hasSection(raw));
            NOVA_CHECK_STR_EQ(back.get(raw, "k"), "v");
        }

        // section ke baad comment allowed hai
        const Ini commented = Ini::parse("[server] # main\nport = 1\n");
        NOVA_CHECK_TRUE(commented.hasSection("server"));
        NOVA_CHECK_STR_EQ(commented.get("server", "port"), "1");

        // purane error cases abhi bhi throw karte hain
        NOVA_CHECK_THROWS(Ini::parse("[broken\n"));
        NOVA_CHECK_THROWS(Ini::parse("[]\n"));
        NOVA_CHECK_THROWS(Ini::parse("[a] junk\n"));
    }

    // ============================================================
    //  28: CppTemplate prologue me sourceName escape ho
    // ============================================================
    {
        CppTemplateOptions opts;
        opts.functionName = "render";
        opts.namespaceName = "myapp";
        opts.sourceName = "evil.tpl\n#include <danger>\nint pwn() { return 1; }\n";

        const std::string code = CppTemplate::compileToCpp("hi {{ $x }}", opts);
        // prologue comment ek hi line ka rehta hai — koi inject hui line nahi
        NOVA_CHECK_TRUE(code.find("\n#include <danger>") == std::string::npos);
        NOVA_CHECK_TRUE(code.find("\nint pwn()") == std::string::npos);
        NOVA_CHECK_TRUE(code.find("Source template: evil.tpl") != std::string::npos);
        NOVA_CHECK_TRUE(code.find("//  Source template:") != std::string::npos);
        // #line directive me file name string literal ke andar hi rehta hai
        NOVA_CHECK_TRUE(code.find("#line 1 \"evil.tpl\\n") != std::string::npos);

        // CR wala naam bhi safe
        CppTemplateOptions cr = opts;
        cr.sourceName = "win.tpl\r\n#include <win>\r\n";
        const std::string code2 = CppTemplate::compileToCpp("x", cr);
        NOVA_CHECK_TRUE(code2.find("\n#include <win>") == std::string::npos);
        NOVA_CHECK_TRUE(code2.find("Source template: win.tpl") != std::string::npos);

        // normal sourceName pehle jaisa hi
        CppTemplateOptions plain = opts;
        plain.sourceName = "home.html";
        const std::string code3 = CppTemplate::compileToCpp("x", plain);
        NOVA_CHECK_TRUE(code3.find("//  Source template: home.html\n") != std::string::npos);
    }

    // ============================================================
    //  10: template @show bhi inline section value escape kare (XSS)
    // ============================================================
    {
        Template tpl;
        Json data = Json::object();
        data["name"] = "<b>bold</b><script>alert(1)</script>";

        // ek hi template me: inline @section('title', $name) + @section('title')..@show
        const std::string one = "[@section('title', $name)@section('title')fallback @show]";
        const std::string out = tpl.render(one, data);
        NOVA_CHECK_STR_EQ(out, "[&lt;b&gt;bold&lt;/b&gt;&lt;script&gt;alert(1)&lt;/script&gt;]");
        NOVA_CHECK_TRUE(out.find("<script>") == std::string::npos);

        // @yield pehle se escape karta hi tha — waisa hi rahe
        NOVA_CHECK_STR_EQ(tpl.render("@section('t', $name)@yield('t')", data),
                          "&lt;b&gt;bold&lt;/b&gt;&lt;script&gt;alert(1)&lt;/script&gt;");

        // block section (HTML body) escape nahi hota
        const std::string block = "@section('body')<b>ok</b>@show";
        NOVA_CHECK_STR_EQ(tpl.render(block, data), "<b>ok</b>");

        // escape off ho to raw hi jata hai
        Template rawTpl;
        rawTpl.setEscape(false);
        NOVA_CHECK_STR_EQ(rawTpl.render(one, data), "[<b>bold</b><script>alert(1)</script>]");

        // ---- asli layout (@extends + @show) ke saath bhi ----
        const std::string dir = "nova_bugfix3_tpl_dir";
        FileSystem::removeAll(dir);
        FileSystem::createDirectories(dir);
        FileSystem::writeAll(dir + "/layout.html",
                             "<title>@section('title')Default @show</title>");
        FileSystem::writeAll(dir + "/child.html",
                             "@extends('layout')@section('title', $name)");

        Template fileTpl(dir);
        const std::string rendered = fileTpl.renderNamed("child", data);
        NOVA_CHECK_STR_EQ(rendered,
                          "<title>&lt;b&gt;bold&lt;/b&gt;&lt;script&gt;alert(1)&lt;/script&gt;</title>");
        NOVA_CHECK_TRUE(rendered.find("<script>") == std::string::npos);
        FileSystem::removeAll(dir);
    }
}

NOVA_TEST_END()
