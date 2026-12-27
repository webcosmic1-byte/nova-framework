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

NOVA_TEST_END()
