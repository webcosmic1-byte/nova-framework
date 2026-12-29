// ============================================================
//  nova::Toml self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Toml")

    // ---- basic ----
    {
        const Json cfg = Toml::parse(R"(
title = "Nova"
port = 8080
ratio = 1.5
debug = false
)");
        NOVA_CHECK_STR_EQ(cfg["title"].asString(), "Nova");
        NOVA_CHECK_EQ(cfg["port"].toInt(), 8080);
        NOVA_CHECK_NEAR(cfg["ratio"].toDouble(), 1.5, 1e-9);
        NOVA_CHECK_FALSE(cfg["debug"].toBool());
    }

    // ---- tables + dotted keys ----
    {
        const Json cfg = Toml::parse(R"(
[server]
host = "127.0.0.1"
port = 8080

[server.tls]
enabled = true

[db.primary]
name = "nova"
)");
        NOVA_CHECK_STR_EQ(cfg["server"]["host"].asString(), "127.0.0.1");
        NOVA_CHECK_EQ(cfg["server"]["port"].toInt(), 8080);
        NOVA_CHECK_TRUE(cfg["server"]["tls"]["enabled"].toBool());
        NOVA_CHECK_STR_EQ(cfg["db"]["primary"]["name"].asString(), "nova");
    }

    // ---- arrays + array of tables ----
    {
        const Json cfg = Toml::parse(R"(
ports = [ 8000, 8001, 8002 ]
names = ["a", "b"]

[[users]]
name = "Ram"
age = 20

[[users]]
name = "Sita"
age = 21
)");
        NOVA_CHECK_EQ(cfg["ports"].size(), 3u);
        NOVA_CHECK_EQ(cfg["ports"][1].toInt(), 8001);
        NOVA_CHECK_STR_EQ(cfg["names"][1].asString(), "b");
        NOVA_CHECK_EQ(cfg["users"].size(), 2u);
        NOVA_CHECK_STR_EQ(cfg["users"][0]["name"].asString(), "Ram");
        NOVA_CHECK_EQ(cfg["users"][1]["age"].toInt(), 21);
    }

    // ---- inline table, escapes, literal string, numbers ----
    {
        const Json cfg = Toml::parse(R"(
point = { x = 1, y = 2 }
escaped = "line\nbreak"
literal = 'C:\path\to'
hex = 0xff
oct = 0o17
bin = 0b1010
big = 1_000_000
neg = -5
)");
        NOVA_CHECK_EQ(cfg["point"]["y"].toInt(), 2);
        NOVA_CHECK_STR_EQ(cfg["escaped"].asString(), "line\nbreak");
        NOVA_CHECK_STR_EQ(cfg["literal"].asString(), "C:\\path\\to");
        NOVA_CHECK_EQ(cfg["hex"].toInt(), 255);
        NOVA_CHECK_EQ(cfg["oct"].toInt(), 15);
        NOVA_CHECK_EQ(cfg["bin"].toInt(), 10);
        NOVA_CHECK_EQ(cfg["big"].toInt(), 1000000);
        NOVA_CHECK_EQ(cfg["neg"].toInt(), -5);
    }

    // ---- multiline string ----
    {
        const Json cfg = Toml::parse("text = \"\"\"\nhello\nworld\"\"\"\n");
        NOVA_CHECK_STR_EQ(cfg["text"].asString(), "hello\nworld");
    }

    // ---- dump -> parse round trip ----
    {
        const Json original = Toml::parse("[server]\nhost = \"localhost\"\nport = 8080\n\n[[users]]\nname = \"Ram\"\n");
        const std::string text = Toml::dump(original);
        const Json again = Toml::parse(text);
        NOVA_CHECK_STR_EQ(again["server"]["host"].asString(), "localhost");
        NOVA_CHECK_EQ(again["server"]["port"].toInt(), 8080);
        NOVA_CHECK_STR_EQ(again["users"][0]["name"].asString(), "Ram");
    }

    // ---- galat input ----
    NOVA_CHECK_THROWS(Toml::parse("[broken\n"));
    NOVA_CHECK_THROWS(Toml::parse("key = \n"));
    NOVA_CHECK_THROWS(Toml::parse("no equals\n"));

    // ---- regression: [[a]] ke baad [a.b] (array-of-tables ke andar table) ----
    {
        const Json cfg = Toml::parse("[[a]]\nx = 1\n\n[a.b]\ny = 2\n");
        NOVA_CHECK_EQ(cfg["a"].size(), 1u);
        NOVA_CHECK_EQ(cfg["a"][0]["x"].toInt(), 1);
        NOVA_CHECK_EQ(cfg["a"][0]["b"]["y"].toInt(), 2);
    }

    // ---- regression: dump() ka [[a]] + [a.b] shape wapas parse ho ----
    {
        const Json original = Toml::parse("[[a]]\nx = 1\n[a.b]\ny = 2\n");
        const std::string text = Toml::dump(original);
        const Json again = Toml::parse(text);
        NOVA_CHECK_EQ(again["a"][0]["b"]["y"].toInt(), 2);
    }

    // ---- regression: leading UTF-8 BOM skip hota hai ----
    {
        const Json cfg = Toml::parse("\xEF\xBB\xBFtitle = \"Nova\"\n");
        NOVA_CHECK_STR_EQ(cfg["title"].asString(), "Nova");
    }

    // ---- regression: integral double dump me "3.0" hota hai (type bacha rahe) ----
    {
        const Json original = Json::object({{ "ratio", Json(3.0) }, { "count", Json(3) }});
        const std::string text = Toml::dump(original);
        const Json again = Toml::parse(text);
        NOVA_CHECK_TRUE(again["ratio"].isNumberFloat());
        NOVA_CHECK_TRUE(again["count"].isNumberInteger());
        NOVA_CHECK_NEAR(again["ratio"].toDouble(), 3.0, 1e-9);
    }

NOVA_TEST_END()
