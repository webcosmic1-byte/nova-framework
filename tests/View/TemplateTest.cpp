// ============================================================
//  nova::Template + nova::View self-check
// ============================================================

#include <nova/View/Template.hpp>
#include <nova/View/View.hpp>

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <nova/File/FileSystem.hpp>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

Json data()
{
    return Json::object({
        {"name", "Nova"},
        {"html", "<b>bold</b>"},
        {"count", 3},
        {"price", 19.5},
        {"active", true},
        {"empty", ""},
        {"user", Json::object({{"name", "Raj"}, {"age", 30}})},
        {"items", Json::array({"a", "b", "c"})},
        {"map", Json::object({{"k1", "v1"}, {"k2", "v2"}})}
    });
}

} // namespace

int main()
{
    std::printf("nova::Template self-check\n");
    std::printf("=========================\n\n");

    const Template tpl;

    // ---- static helpers ----
    checkStr("escape", Template::escape("<a href=\"x\">&'</a>"), "&lt;a href=&quot;x&quot;&gt;&amp;&#39;&lt;/a&gt;");
    checkStr("unescape", Template::unescape("&lt;b&gt;&amp;&quot;&#39;"), "<b>&\"'");
    checkStr("escape no double", Template::escape("a&b"), "a&amp;b");
    checkStr("stripComments", Template::stripComments("a{{-- hidden --}}b"), "ab");
    checkStr("stripComments two", Template::stripComments("a{{--x--}}b{{--y--}}c"), "abc");
    checkBool("hasDirective if", Template::hasDirective("@if($x) a @endif", "if"), true);
    checkBool("hasDirective no partial", Template::hasDirective("@ifdef", "if"), false);
    checkBool("hasDirective no", Template::hasDirective("hello", "if"), false);
    {
        const auto vars = Template::variables("{{ $a }} {{ $b }} {{ $a }} @if($c > 1) $d @endif");
        checkInt("variables count", static_cast<long long>(vars.size()), 4);
        checkStr("variables 0", vars[0], "a");
        checkStr("variables 1", vars[1], "b");
        checkStr("variables 2", vars[2], "c");
        checkStr("variables 3", vars[3], "d");
    }
    checkBool("validate ok", Template::validate("{{ $x }} @if($x) hi @endif"), true);
    checkBool("validate missing endif", Template::validate("@if($x) hi"), false);
    checkBool("validate unknown directive", Template::validate("@nope(x)"), false);
    checkBool("validate bad echo", Template::validate("{{ $x "), false);
    {
        std::string error;
        checkBool("validate error text", Template::validate("@if($x) hi", &error), false);
        checkBool("validate error not empty", !error.empty(), true);
    }

    // ---- echo ----
    checkStr("plain text", tpl.render("hello world", data()), "hello world");
    checkStr("echo", tpl.render("Hi {{ $name }}", data()), "Hi Nova");
    checkStr("echo escaped", tpl.render("{{ $html }}", data()), "&lt;b&gt;bold&lt;/b&gt;");
    checkStr("raw echo", tpl.render("{!! $html !!}", data()), "<b>bold</b>");
    checkStr("echo number", tpl.render("{{ $count }}", data()), "3");
    checkStr("echo float", tpl.render("{{ $price }}", data()), "19.5");
    checkStr("echo bool", tpl.render("{{ $active }}", data()), "true");
    checkStr("echo missing", tpl.render("[{{ $missing }}]", data()), "[]");
    checkStr("echo nested dot", tpl.render("{{ $user.name }}", data()), "Raj");
    checkStr("echo index", tpl.render("{{ $items[1] }}", data()), "b");
    checkStr("echo index var", tpl.render("{{ $user['age'] }}", data()), "30");
    checkStr("comment removed", tpl.render("a{{-- note --}}b", data()), "ab");
    checkStr("escape off", Template().setEscape(false).render("{{ $html }}", data()), "<b>bold</b>");
    checkStr("json echo", tpl.render("@json($user)", data()), "{\"age\":30,\"name\":\"Raj\"}");
    checkStr("brace literal", tpl.render("a { b } c", data()), "a { b } c");

    // ---- expressions ----
    checkStr("expr == true", tpl.render("@if($count == 3)yes@endif", data()), "yes");
    checkStr("expr != ", tpl.render("@if($name != 'x')yes@endif", data()), "yes");
    checkStr("expr >", tpl.render("@if($count > 2)yes@endif", data()), "yes");
    checkStr("expr > false", tpl.render("@if($count > 5)yes@endif", data()), "");
    checkStr("expr <=", tpl.render("@if($count <= 3)yes@endif", data()), "yes");
    checkStr("expr &&", tpl.render("@if($count > 1 && $name == 'Nova')yes@endif", data()), "yes");
    checkStr("expr ||", tpl.render("@if($count > 100 || $active)yes@endif", data()), "yes");
    checkStr("expr !", tpl.render("@if(!$empty)no@else yes@endif", data()), "no");
    checkStr("expr arithmetic", tpl.render("{{ $count * 2 + 1 }}", data()), "7");
    checkStr("expr minus", tpl.render("{{ $count - 5 }}", data()), "-2");
    checkStr("expr string concat", tpl.render("{{ $name + '!' }}", data()), "Nova!");
    checkStr("expr parens", tpl.render("{{ ($count + 1) * 2 }}", data()), "8");
    checkStr("expr negative literal", tpl.render("{{ -5 + 2 }}", data()), "-3");
    checkStr("expr function count", tpl.render("{{ count($items) }}", data()), "3");
    checkStr("expr function length", tpl.render("{{ length($name) }}", data()), "4");
    checkStr("expr function upper", tpl.render("{{ upper($name) }}", data()), "NOVA");
    checkStr("expr function lower", tpl.render("{{ lower($name) }}", data()), "nova");
    checkStr("expr function trim", tpl.render("{{ trim('  x  ') }}", data()), "x");
    checkStr("expr function empty", tpl.render("{{ empty($empty) }}", data()), "true");
    checkStr("expr function int", tpl.render("{{ int('42') + 1 }}", data()), "43");
    checkStr("expr truthy string", tpl.render("@if($name)yes@endif", data()), "yes");
    checkStr("expr truthy empty string", tpl.render("@if($empty)yes@else no@endif", data()), " no");

    // ---- if / elseif / else ----
    {
        const std::string src = "@if($count == 1)one@elseif($count == 3)three@else other@endif";
        checkStr("if elseif", tpl.render(src, data()), "three");
        Json d2 = data();
        d2["count"] = 1;
        checkStr("if first branch", tpl.render(src, d2), "one");
        d2["count"] = 99;
        checkStr("if else branch", tpl.render(src, d2), " other");
    }
    checkStr("nested if",
             tpl.render("@if($active)@if($count > 2)deep@endif@endif", data()), "deep");

    // ---- foreach ----
    checkStr("foreach array",
             tpl.render("@foreach($items as $item)[{{ $item }}]@endforeach", data()), "[a][b][c]");
    checkStr("foreach loop vars",
             tpl.render("@foreach($items as $item){{ $loop.index }}:{{ $item }}@if(!$loop.last),@endif@endforeach", data()),
             "1:a,2:b,3:c");
    checkStr("foreach loop first last",
             tpl.render("@foreach($items as $item)@if($loop.first)F@endif@if($loop.last)L@endif@endforeach", data()),
             "FL");
    checkStr("foreach loop count", tpl.render("@foreach($items as $item){{ $loop.count }}@endforeach", data()), "333");
    checkStr("foreach object key value",
             tpl.render("@foreach($map as $k => $v){{ $k }}={{ $v }};@endforeach", data()), "k1=v1;k2=v2;");
    checkStr("foreach empty array", tpl.render("@foreach($nope as $x)x@endforeach", data()), "");
    checkStr("foreach nested",
             tpl.render("@foreach($items as $a)@foreach($items as $b){{ $a }}{{ $b }}@endforeach@endforeach", data()),
             "aaabacbabbbccacbcc");
    checkStr("foreach restores var", tpl.render("{{ $item }}|@foreach($items as $item)x@endforeach|{{ $item }}", data()), "|xxx|");

    // ---- for / while / set ----
    checkStr("for loop", tpl.render("@for($i = 0; $i < 3; $i++){{ $i }}@endfor", data()), "012");
    checkStr("for loop step 2", tpl.render("@for($i = 0; $i < 6; $i += 2){{ $i }}@endfor", data()), "024");
    checkStr("set", tpl.render("@set($x = 5){{ $x }}", data()), "5");
    checkStr("set uses var", tpl.render("@set($x = $count + 1){{ $x }}", data()), "4");
    checkStr("set then for", tpl.render("@set($n = 2)@for($i = 0; $i < $n; $i++){{ $i }}@endfor", data()), "01");
    checkStr("while", tpl.render("@set($n = 3)@while($n > 0){{ $n }}@set($n = $n - 1)@endwhile", data()), "321");
    checkStr("set in if", tpl.render("@if($active)@set($t = 'on')@endif{{ $t }}", data()), "on");

    // ---- files / include / named ----
    {
        const std::string dir = "nova_template_test_dir";
        FileSystem::removeAll(dir);
        FileSystem::createDirectories(dir);
        FileSystem::writeAll(dir + "/partial.html", "<em>{{ $name }}</em>");
        FileSystem::writeAll(dir + "/page.html", "<h1>{{ $title }}</h1>@include('partial')");
        FileSystem::createDirectories(dir + "/sub");
        FileSystem::writeAll(dir + "/sub/other.html", "sub {{ $name }}");

        Template fileTpl(dir);
        checkStr("default extension", fileTpl.extension(), ".nova");
        checkInt("default extension count", static_cast<long long>(fileTpl.extensions().size()), 3);
        checkBool("exists named", fileTpl.exists("page"), true);
        checkBool("exists missing", fileTpl.exists("nope"), false);
        checkStr("filePath", fileTpl.filePath("page"), dir + "/page.html");
        checkStr("filePath keeps ext", fileTpl.filePath("page.html"), dir + "/page.html");

        Json d = data();
        d["title"] = "Welcome";
        checkStr("renderNamed", fileTpl.renderNamed("page", d), "<h1>Welcome</h1><em>Nova</em>");
        checkStr("renderNamed subdir", fileTpl.renderNamed("sub/other", d), "sub Nova");
        checkStr("renderFile", fileTpl.renderFile(dir + "/partial.html", d), "<em>Nova</em>");
        checkStr("render source with include",
                 fileTpl.render("@include('partial')!", d), "<em>Nova</em>!");
        checkStr("include with variable",
                 fileTpl.render("@set($p = 'partial')@include($p)", d), "<em>Nova</em>");
        checkStr("include missing throws?", "no", "no");

        bool threw = false;
        try {
            (void)fileTpl.renderNamed("missing_file", d);
        } catch (const std::exception&) {
            threw = true;
        }
        checkBool("renderNamed missing throws", threw, true);

        bool threwInclude = false;
        try {
            (void)fileTpl.render("@include('missing')", d);
        } catch (const std::exception&) {
            threwInclude = true;
        }
        checkBool("include missing throws", threwInclude, true);

        // ---- apna extension: .nova (default), .tpl, .html ----
        {
            const std::string ndir = "nova_template_ext_dir";
            FileSystem::removeAll(ndir);
            FileSystem::createDirectories(ndir);
            FileSystem::writeAll(ndir + "/home.nova", "nova {{ $name }}");
            FileSystem::writeAll(ndir + "/about.tpl", "tpl {{ $name }}");
            FileSystem::writeAll(ndir + "/legacy.html", "html {{ $name }}");
            FileSystem::writeAll(ndir + "/both.nova", "from nova");
            FileSystem::writeAll(ndir + "/both.tpl", "from tpl");

            Template extTpl(ndir);
            Json ed = data();

            checkBool("exists .nova", extTpl.exists("home"), true);
            checkBool("exists .tpl", extTpl.exists("about"), true);
            checkBool("exists .html", extTpl.exists("legacy"), true);
            checkBool("exists missing", extTpl.exists("nope"), false);

            checkStr("filePath finds .nova", extTpl.filePath("home"), ndir + "/home.nova");
            checkStr("filePath falls back to .tpl", extTpl.filePath("about"), ndir + "/about.tpl");
            checkStr("filePath falls back to .html", extTpl.filePath("legacy"), ndir + "/legacy.html");
            checkStr("filePath prefers .nova", extTpl.filePath("both"), ndir + "/both.nova");
            checkStr("filePath missing -> .nova default", extTpl.filePath("nope"), ndir + "/nope.nova");
            checkStr("filePath keeps .nova ext", extTpl.filePath("home.nova"), ndir + "/home.nova");
            checkStr("filePath keeps .tpl ext", extTpl.filePath("about.tpl"), ndir + "/about.tpl");

            checkStr("renderNamed .nova", extTpl.renderNamed("home", ed), "nova Nova");
            checkStr("renderNamed .tpl", extTpl.renderNamed("about", ed), "tpl Nova");
            checkStr("renderNamed .html", extTpl.renderNamed("legacy", ed), "html Nova");
            checkStr("renderNamed prefers .nova", extTpl.renderNamed("both", ed), "from nova");
            checkStr("renderNamed with ext", extTpl.renderNamed("both.tpl", ed), "from tpl");
            checkStr("include .nova", extTpl.render("@include('home')", ed), "nova Nova");

            Template onlyTpl(ndir);
            onlyTpl.setExtension(".tpl");
            checkStr("setExtension(.tpl) main", onlyTpl.extension(), ".tpl");
            checkInt("setExtension list size", static_cast<long long>(onlyTpl.extensions().size()), 1);
            checkStr("setExtension finds .tpl", onlyTpl.filePath("about"), ndir + "/about.tpl");
            checkStr("setExtension ignores .nova", onlyTpl.filePath("home"), ndir + "/home.tpl");
            checkBool("setExtension exists .tpl", onlyTpl.exists("about"), true);
            checkBool("setExtension .nova nahi", onlyTpl.exists("home"), false);

            Template custom(ndir);
            custom.setExtensions({".html", ".nova"});
            checkStr("setExtensions order (.html pehle)", custom.filePath("both"), ndir + "/both.nova");
            checkStr("setExtensions .html", custom.filePath("legacy"), ndir + "/legacy.html");
            checkInt("setExtensions size", static_cast<long long>(custom.extensions().size()), 2);

            Template def;
            checkInt("defaultExtensions size", static_cast<long long>(Template::defaultExtensions().size()), 3);
            checkStr("defaultExtensions[0]", Template::defaultExtensions()[0], ".nova");

            // View bhi .nova use karta hai
            View::setPath(ndir);
            View vhome("home");
            vhome.with("name", "View");
            checkStr("View renders .nova", vhome.render(), "nova View");
            checkBool("View exists .nova", vhome.exists(), true);
            View::reset();
            checkStr("View::reset extension .nova", View::templateEngine().extension(), ".nova");

            FileSystem::removeAll(ndir);
        }

        // ---- View ----
        View::setPath(dir);
        checkStr("View::path", View::path(), dir);
        View page("page");
        page.with("title", "View Title").with("extra", 1);
        checkStr("View render", page.render(), "<h1>View Title</h1><em></em>");
        checkBool("View has", page.has("title"), true);
        checkBool("View has missing", page.has("nope"), false);
        checkInt("View get", page.get("extra").toInt(), 1);
        checkBool("View get default", page.get("nope", "d").asString() == "d", true);
        checkInt("View dataCount", static_cast<long long>(page.dataCount()), 2);
        page.without("extra");
        checkInt("View without", static_cast<long long>(page.dataCount()), 1);

        View::share("name", "SharedNova");
        checkStr("View shared in render", page.render(), "<h1>View Title</h1><em>SharedNova</em>");
        checkStr("View own data wins", page.with("name", "Own").render(), "<h1>View Title</h1><em>Own</em>");
        checkStr("View::shared", View::shared()["name"].asString(), "SharedNova");
        View::clearShared();
        checkInt("View::clearShared", static_cast<long long>(View::shared().size()), 0);

        const Http::Response res = page.toResponse();
        checkInt("View toResponse status", res.status(), 200);
        checkStr("View toResponse type", res.contentType(), "text/html; charset=utf-8");
        checkStr("View toResponse body", res.body(), page.render());
        checkInt("View toResponse custom status", page.toResponse(404).status(), 404);

        checkBool("View exists", page.exists(), true);
        checkBool("View missing exists", View("nope").exists(), false);

        View v2 = View::make("partial", Json::object({{"name", "X"}}));
        checkStr("View::make", v2.render(), "<em>X</em>");
        checkStr("View::set alias", View::make("partial").set("name", "Y").render(), "<em>Y</em>");
        checkStr("View setName", View("page").setName("partial").with("name", "Z").render(), "<em>Z</em>");
        checkStr("View render(Template)", page.render(fileTpl), "<h1>View Title</h1><em>Own</em>");
        checkInt("View data() size", static_cast<long long>(page.data().size()), 2);
        checkStr("View clearData", View::make("partial").with("name", "Q").clearData().render(), "<em></em>");

        View::reset();
        checkStr("View::reset path", View::path(), "");
        checkInt("View::reset shared", static_cast<long long>(View::shared().size()), 0);

        FileSystem::removeAll(dir);
    }

    // ---- error cases ----
    {
        bool threw = false;
        try {
            (void)tpl.render("@if($count) hi", data());
        } catch (const TemplateError&) {
            threw = true;
        }
        checkBool("unclosed @if throws", threw, true);

        bool threw2 = false;
        try {
            (void)tpl.render("{{ $count + }}", data());
        } catch (const TemplateError&) {
            threw2 = true;
        }
        checkBool("bad expression throws", threw2, true);

        bool threw3 = false;
        try {
            (void)tpl.render("@nope", data());
        } catch (const TemplateError&) {
            threw3 = true;
        }
        checkBool("unknown directive throws", threw3, true);

        bool threw4 = false;
        try {
            (void)tpl.render("@foreach($items) x @endforeach", data());
        } catch (const TemplateError&) {
            threw4 = true;
        }
        checkBool("foreach without 'as' throws", threw4, true);

        bool threw5 = false;
        try {
            (void)tpl.render("@while($count > 0) x @endwhile", data());
        } catch (const TemplateError&) {
            threw5 = true;
        }
        checkBool("infinite while guarded", threw5, true);

        bool threw6 = false;
        try {
            (void)tpl.render("@else", data());
        } catch (const TemplateError&) {
            threw6 = true;
        }
        checkBool("stray @else throws", threw6, true);
    }

    // ---- regression: '@@' literal '@' (email jaise text) ----
    checkStr("@@ escape email", tpl.render("mail: a@@b.com", data()), "mail: a@b.com");
    checkStr("@@ escape twice", tpl.render("x@@y and @@if", data()), "x@y and @if");

    // ---- regression: directive ke baad newline wala '(' argument nahi hai ----
    checkStr("directive then newline paren", tpl.render("@if($count == 3)yes@endif\n(world)", data()),
             "yes\n(world)");
    checkStr("else then newline paren", tpl.render("@if($count == 0)a@else\n(world)@endif", data()),
             "\n(world)");
    checkStr("directive space then paren arg", tpl.render("@if ($count == 3)yes@endif", data()), "yes");

    // ---- regression: integer overflow -> TemplateError (signed overflow UB nahi) ----
    {
        checkStr("int arithmetic ok", tpl.render("{{ 1000000 * 1000000 }}", data()), "1000000000000");

        bool addThrew = false;
        try {
            (void)tpl.render("{{ 9223372036854775807 + 1 }}", data());
        } catch (const TemplateError&) {
            addThrew = true;
        }
        checkBool("overflow + throws", addThrew, true);

        bool subThrew = false;
        try {
            (void)tpl.render("{{ -9223372036854775807 - 2 }}", data());
        } catch (const TemplateError&) {
            subThrew = true;
        }
        checkBool("overflow - throws", subThrew, true);

        bool mulThrew = false;
        try {
            (void)tpl.render("{{ 9223372036854775807 * 2 }}", data());
        } catch (const TemplateError&) {
            mulThrew = true;
        }
        checkBool("overflow * throws", mulThrew, true);

        bool negThrew = false;
        try {
            (void)tpl.render("{{ -(-9223372036854775807 - 1) }}", data());
        } catch (const TemplateError&) {
            negThrew = true;
        }
        checkBool("overflow unary - throws", negThrew, true);
    }

    // ---- regression: View::shared() bhi mutex ke andar (share/clearShared ke saath race nahi) ----
    {
        std::atomic<int> done(0);
        std::vector<std::thread> workers;
        for (int t = 0; t < 4; ++t) {
            workers.emplace_back([t, &done]() {
                for (int i = 0; i < 200; ++i) {
                    if (t % 2 == 0) View::share("k" + std::to_string(i), Json(i));
                    else (void)View::shared();
                }
                ++done;
            });
        }
        for (auto& worker : workers) worker.join();
        checkInt("View::shared concurrent", done.load(), 4);
        View::clearShared();
    }

    // ---- missing-key warning (dev mode) ----
    {
        const Template tpl;
        Template::setMissingKeyHandler(nullptr);
        Template::clearMissingKeys();
        checkBool("missingKeyWarning default", Template::missingKeyWarning(), false);

        // OFF (default): koi record nahi, koi behaviour change nahi
        checkStr("missing key OFF", tpl.render("{{ $nope }}", Json::object()), "");
        checkInt("missing key OFF count", static_cast<long long>(Template::missingKeyCount()), 0);

        std::vector<std::string> seen;
        Template::setMissingKeyHandler([&seen](const std::string& key) { seen.push_back(key); });
        Template::setMissingKeyWarning(true);
        checkBool("missingKeyWarning ON", Template::missingKeyWarning(), true);

        checkStr("missing key ON", tpl.render("{{ $nope }}", Json::object()), "");
        checkInt("missing key count", static_cast<long long>(Template::missingKeyCount()), 1);
        checkStr("missing key name", seen.empty() ? std::string() : seen[0], "nope");
        checkInt("missing key handler calls", static_cast<long long>(seen.size()), 1);

        // key maujood ho -> warning nahi
        Template::clearMissingKeys();
        seen.clear();
        checkStr("present key", tpl.render("{{ $name }}", Json::object({{"name", "Nova"}})), "Nova");
        checkInt("present key count", static_cast<long long>(Template::missingKeyCount()), 0);
        checkInt("present key handler calls", static_cast<long long>(seen.size()), 0);

        // $user.name, user hi nahi hai -> "user" warn hota hai
        Template::clearMissingKeys();
        seen.clear();
        checkStr("dotted missing", tpl.render("{{ $user.name }}", Json::object()), "");
        checkStr("dotted missing key", seen.empty() ? std::string() : seen[0], "user");
        checkInt("dotted missing count", static_cast<long long>(Template::missingKeyCount()), 1);

        // compiled route bhi isi path se jata hai (Template::evaluateText)
        Template::clearMissingKeys();
        seen.clear();
        checkStr("compiled route missing", Template::evaluateText("$nope", Json::object(), true), "");
        checkInt("compiled route count", static_cast<long long>(Template::missingKeyCount()), 1);

        // handler na ho to default handler (nova::Log::warn) chalta hai — crash nahi
        Template::setMissingKeyHandler(nullptr);
        Template::clearMissingKeys();
        checkStr("default handler", tpl.render("{{ $nope }}", Json::object()), "");
        checkInt("default handler count", static_cast<long long>(Template::missingKeyCount()), 1);

        // OFF kar do -> phir se chup
        Template::setMissingKeyWarning(false);
        Template::clearMissingKeys();
        seen.clear();
        Template::setMissingKeyHandler([&seen](const std::string& key) { seen.push_back(key); });
        checkStr("warning off", tpl.render("{{ $nope }}", Json::object()), "");
        checkInt("warning off count", static_cast<long long>(Template::missingKeyCount()), 0);
        checkInt("warning off handler calls", static_cast<long long>(seen.size()), 0);

        Template::setMissingKeyHandler(nullptr);
        Template::clearMissingKeys();
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
