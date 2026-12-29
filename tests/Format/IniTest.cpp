// ============================================================
//  nova::Ini self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Ini")

    {
        const Ini ini = Ini::parse(R"(
; comment
[server]
host = 127.0.0.1
port = 8080   # inline comment

[db]
name = "nova db"
)");
        NOVA_CHECK_STR_EQ(ini.get("server", "host"), "127.0.0.1");
        NOVA_CHECK_STR_EQ(ini.get("server", "port"), "8080");
        NOVA_CHECK_STR_EQ(ini.get("db", "name"), "nova db");
        NOVA_CHECK_STR_EQ(ini.get("server", "missing", "fallback"), "fallback");
        NOVA_CHECK_TRUE(ini.has("db", "name"));
        NOVA_CHECK_FALSE(ini.has("db", "nope"));
        NOVA_CHECK_TRUE(ini.hasSection("server"));
        NOVA_CHECK_FALSE(ini.hasSection("nope"));
        NOVA_CHECK_EQ(ini.sections().size(), 2u);
        NOVA_CHECK_EQ(ini.keys("server").size(), 2u);
        NOVA_CHECK_EQ(ini.entries("db").size(), 1u);
    }

    // ---- default section (section se pehle) ----
    {
        const Ini ini = Ini::parse("name = top\n[sec]\nx = 1\n");
        NOVA_CHECK_STR_EQ(ini.get("", "name"), "top");
        NOVA_CHECK_STR_EQ(ini.get("sec", "x"), "1");
    }

    // ---- set / remove ----
    {
        Ini ini = Ini::parse("[a]\nx = 1\n");
        ini.set("a", "y", "2");
        NOVA_CHECK_STR_EQ(ini.get("a", "y"), "2");
        ini.set("b", "z", "3");
        NOVA_CHECK_TRUE(ini.hasSection("b"));
        NOVA_CHECK_TRUE(ini.remove("a", "x"));
        NOVA_CHECK_FALSE(ini.has("a", "x"));
        NOVA_CHECK_FALSE(ini.remove("a", "x"));
    }

    // ---- dump / round-trip ----
    {
        const Ini ini = Ini::parse("[server]\nhost = 127.0.0.1\nport = 8080\n");
        const std::string text = ini.dump();
        const Ini again = Ini::parse(text);
        NOVA_CHECK_STR_EQ(again.get("server", "port"), "8080");
    }

    // ---- galat input ----
    NOVA_CHECK_THROWS(Ini::parse("[broken\n"));
    NOVA_CHECK_THROWS(Ini::parse("no equals sign\n"));

    // ---- regression: quoted value ke andar ka '#' comment nahi hai ----
    {
        const Ini ini = Ini::parse("k = \"a#b\"\nq = 'x;y'\n");
        NOVA_CHECK_STR_EQ(ini.get("", "k"), "a#b");
        NOVA_CHECK_STR_EQ(ini.get("", "q"), "x;y");
        // quoted value ke baad wala comment abhi bhi kata jata hai
        const Ini tail = Ini::parse("k = \"a#b\"   # trailing comment\n");
        NOVA_CHECK_STR_EQ(tail.get("", "k"), "a#b");
        // key me apostrophe (don't) se quoted string khulna nahi chahiye
        const Ini apos = Ini::parse("don't = 1 # comment\n");
        NOVA_CHECK_STR_EQ(apos.get("", "don't"), "1");
    }

    // ---- regression: dump()->parse() me quote/backslash escaping wapas khulti hai ----
    {
        Ini ini;
        const std::string tricky = std::string("say \"hi\" \\ ok");
        ini.set("s", "quote", tricky);
        const std::string text = ini.dump();
        const Ini back = Ini::parse(text);
        NOVA_CHECK_STR_EQ(back.get("s", "quote"), tricky);
    }

    // ---- regression: newline wali value dump me escape hoti hai (raw newline nahi) ----
    {
        Ini ini;
        const std::string multi = "line1\nline2";
        ini.set("s", "multi", multi);
        const std::string text = ini.dump();
        NOVA_CHECK_TRUE(text.find("line1\nline2") == std::string::npos);   // file ek hi line me
        const Ini back = Ini::parse(text);
        NOVA_CHECK_STR_EQ(back.get("s", "multi"), multi);
    }

NOVA_TEST_END()
