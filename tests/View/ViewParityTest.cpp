// ============================================================
//  ViewParityTest — interpreter (nova::Template::render) vs
//  compiled (nova-tpl + nova_add_views()) ka output byte-identical hona chahiye
//
//  Fixtures: tests/View/fixtures/*.nova
//  Ye sirf wahi syntax use karte hain jo DONO engine samajhte hain:
//      plain text, {{ $expr }}, {!! $expr !!}, {{-- comment --}}
//  (@if / @foreach sirf interpreter me hain — wo yahan nahi)
//
//  Generated functions ka namespace file ke naam se banta hai
//  (nova-tpl: home.nova -> home), isliye neeche declare kiye hain.
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>
#include <nova/View/Template.hpp>

#include <string>

using namespace nova;

// ---- nova_add_views() se bani hui functions ----
namespace hello {
std::string render(const nova::Json& data);
}
namespace greet {
std::string render(const nova::Json& data);
}
namespace escaping {
std::string render(const nova::Json& data);
}
namespace math {
std::string render(const nova::Json& data);
}

#ifndef NOVA_VIEW_FIXTURES_DIR
#define NOVA_VIEW_FIXTURES_DIR "tests/View/fixtures"
#endif

namespace {

Json parityData()
{
    Json data = Json::object();
    data["name"] = "Nova";
    data["title"] = "Hellow World";
    data["html"] = "<b>bold</b>";
    data["raw"] = "<b>Tom & \"Jerry\"</b>";
    data["a"] = 4;
    data["b"] = 5;
    Json user = Json::object();
    user["name"] = "Ada";
    user["age"] = 30;
    data["user"] = user;
    data["items"] = Json::array({"pen", "book"});
    return data;
}

// Windows par fixture CRLF ke saath checkout ho sakti hai (git autocrlf) aur
// generated code me bhi wahi CRLF aa jaata hai — isliye compare se pehle dono
// side ko LF par le aate hain, warna Linux par pass aur Windows par fail hota hai.
std::string toLf(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c != '\r') { out.push_back(c); }
    }
    return out;
}

// ek fixture: interpreter == compiled == expected
void checkParity(const std::string& file, const std::string& compiled, const std::string& expected,
                 const Json& data)
{
    const std::string source = FileSystem::readAll(std::string(NOVA_VIEW_FIXTURES_DIR) + "/" + file);
    NOVA_CHECK_FALSE(source.empty());
    const Template tpl;
    const std::string interpreted = tpl.render(source, data);
    NOVA_CHECK_STR_EQ(toLf(interpreted), toLf(compiled));
    NOVA_CHECK_STR_EQ(toLf(compiled), toLf(expected));
}

} // namespace

NOVA_TEST_MAIN("nova::View parity")

    const Json data = parityData();

    checkParity("hello.nova", hello::render(data),
                "<h1>Hello, Nova!</h1>\n"
                "<p>Total: 2 &middot; first: pen</p>\n"
                "<p>HELLOW WORLD / hellow world</p>\n",
                data);

    checkParity("greet.nova", greet::render(data),
                "<div class=\"card\"><span>Ada</span> (30)</div>\n"
                "<p>2 + 3 = 5 and 9 is the sum</p>\n",
                data);

    checkParity("escaping.nova", escaping::render(data),
                "<p>&lt;b&gt;Tom &amp; &quot;Jerry&quot;&lt;/b&gt;</p>\n"
                "<div><b>Tom & \"Jerry\"</b></div>\n"
                "<p>&lt;b&gt;bold&lt;/b&gt; | <b>bold</b></p>\n",
                data);

    checkParity("math.nova", math::render(data),
                "42 7 9 2\n"
                "NOVA nova lit dq\n",
                data);

    // ---- dono engine me expression error bhi same tarah ka TemplateError ----
    {
        bool interpretedThrew = false;
        try {
            const Template tpl;
            (void)tpl.render("{{ $a + }}", data);
        } catch (const TemplateError&) {
            interpretedThrew = true;
        }
        NOVA_CHECK_TRUE(interpretedThrew);

        bool evaluatedThrew = false;
        try {
            (void)Template::evaluateText("$a +", data);
        } catch (const TemplateError&) {
            evaluatedThrew = true;
        }
        NOVA_CHECK_TRUE(evaluatedThrew);   // compiled route bhi isi ko use karta hai
    }

NOVA_TEST_END()
