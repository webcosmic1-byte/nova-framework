// ============================================================
//  nova::Yaml self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Yaml")

    // ---- block mapping + nested ----
    {
        const Json cfg = Yaml::parse(R"(
server:
  host: 127.0.0.1
  port: 8080
  debug: false
)");
        NOVA_CHECK_STR_EQ(cfg["server"]["host"].asString(), "127.0.0.1");
        NOVA_CHECK_EQ(cfg["server"]["port"].toInt(), 8080);
        NOVA_CHECK_FALSE(cfg["server"]["debug"].toBool());
    }

    // ---- sequence ----
    {
        const Json cfg = Yaml::parse("users:\n  - Ram\n  - Sita\n  - 3\n");
        NOVA_CHECK_EQ(cfg["users"].size(), 3u);
        NOVA_CHECK_STR_EQ(cfg["users"][0].asString(), "Ram");
        NOVA_CHECK_EQ(cfg["users"][2].toInt(), 3);
    }

    // ---- sequence of mappings ----
    {
        const Json cfg = Yaml::parse("users:\n  - name: Ram\n    age: 20\n  - name: Sita\n    age: 21\n");
        NOVA_CHECK_EQ(cfg["users"].size(), 2u);
        NOVA_CHECK_STR_EQ(cfg["users"][0]["name"].asString(), "Ram");
        NOVA_CHECK_EQ(cfg["users"][1]["age"].toInt(), 21);
    }

    // ---- flow style + quotes + null ----
    {
        const Json cfg = Yaml::parse("list: [1, 2, \"three\"]\nmap: {a: 1, b: two}\nempty: null\ntilde: ~\n");
        NOVA_CHECK_EQ(cfg["list"].size(), 3u);
        NOVA_CHECK_STR_EQ(cfg["list"][2].asString(), "three");
        NOVA_CHECK_EQ(cfg["map"]["a"].toInt(), 1);
        NOVA_CHECK_STR_EQ(cfg["map"]["b"].asString(), "two");
        NOVA_CHECK_TRUE(cfg["empty"].isNull());
        NOVA_CHECK_TRUE(cfg["tilde"].isNull());
    }

    // ---- comments + numbers ----
    {
        const Json cfg = Yaml::parse("# top comment\nport: 8080  # port number\nratio: 1.5\n");
        NOVA_CHECK_EQ(cfg["port"].toInt(), 8080);
        NOVA_CHECK_NEAR(cfg["ratio"].toDouble(), 1.5, 1e-9);
    }

    // ---- block scalar ----
    {
        const Json cfg = Yaml::parse("text: |\n  line one\n  line two\n");
        NOVA_CHECK_STR_EQ(cfg["text"].asString(), "line one\nline two\n");
    }
    {
        const Json cfg = Yaml::parse("text: >\n  line one\n  line two\n");
        NOVA_CHECK_STR_EQ(cfg["text"].asString(), "line one line two\n");
    }

    // ---- dump -> parse round trip ----
    {
        const Json original = Yaml::parse("server:\n  host: localhost\n  port: 8080\nusers:\n  - Ram\n  - Sita\n");
        const std::string text = Yaml::dump(original);
        const Json again = Yaml::parse(text);
        NOVA_CHECK_STR_EQ(again["server"]["host"].asString(), "localhost");
        NOVA_CHECK_EQ(again["server"]["port"].toInt(), 8080);
        NOVA_CHECK_STR_EQ(again["users"][1].asString(), "Sita");
    }

    // ---- galat input ----
    NOVA_CHECK_THROWS(Yaml::parse("key: [1, 2\n"));
    // tab se indent karna YAML me galat hai
    NOVA_CHECK_THROWS(Yaml::parse("a:\n\tb: 1\n"));

    // ---- regression: double-quoted string me escaped quote ke baad ka '#' ----
    {
        const Json cfg = Yaml::parse("v: \"5\\\" # x\"\n");
        NOVA_CHECK_STR_EQ(cfg["v"].asString(), "5\" # x");
        // asli comment abhi bhi kata jata hai
        const Json tail = Yaml::parse("v: \"a\" # comment\n");
        NOVA_CHECK_STR_EQ(tail["v"].asString(), "a");
    }

    // ---- regression: top-level scalar/null ka dump -> parse round-trip ----
    {
        const std::string scalarText = Yaml::dump(Json("hello"));
        NOVA_CHECK_STR_EQ(Yaml::parse(scalarText).asString(), "hello");
        const Json nullDoc = Yaml::parse(Yaml::dump(Json()));
        NOVA_CHECK_TRUE(nullDoc.isNull());
        const Json intDoc = Yaml::parse(Yaml::dump(Json(42)));
        NOVA_CHECK_EQ(intDoc.toInt(), 42);
        // ek plain scalar document valid YAML hai
        const Json plainDoc = Yaml::parse("just some text\n");
        NOVA_CHECK_STR_EQ(plainDoc.asString(), "just some text");
    }

NOVA_TEST_END()
