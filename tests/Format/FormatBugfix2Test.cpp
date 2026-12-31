// ============================================================
//  nova::Format — regression tests (bugfix round 2)
//  Findings 14, 15, 16, 17, 28, 29, 30, 31, 32, 35
//  (Toml, Yaml, Ini, Xml, Csv, HtmlParser)
// ============================================================

#include <nova/Format.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::Format bugfix2")
{
    // ---- 14: TOML hex/oct/bin ka overflow chupchap negative nahi banna chahiye ----
    {
        NOVA_CHECK_THROWS(Toml::parse("x = 0xFFFFFFFFFFFFFFFF"));
        NOVA_CHECK_THROWS(Toml::parse("x = 0o1777777777777777777777"));
        NOVA_CHECK_THROWS(Toml::parse("x = 0b" + std::string(64, '1')));

        // jo value fit hoti hai wo pehle jaisi hi rehti hai
        NOVA_CHECK_STR_EQ(Toml::parse("x = 0x7FFFFFFFFFFFFFFF")["x"].dump(), "9223372036854775807");
        NOVA_CHECK_EQ(Toml::parse("x = 0xff")["x"].toInt(), 255);
        NOVA_CHECK_EQ(Toml::parse("x = 0b1010")["x"].toInt(), 10);
        NOVA_CHECK_EQ(Toml::parse("x = 0o17")["x"].toInt(), 15);
    }

    // ---- 15: YAML block scalar me khaali aur '#' wali lines bachni chahiye ----
    {
        const Json cfg = Yaml::parse("text: |\n  a\n\n  b\n");
        NOVA_CHECK_STR_EQ(cfg["text"].asString(), "a\n\nb\n");

        // block ke andar '#' comment nahi, content hai
        const Json cfg2 = Yaml::parse("text: |\n  a\n  # not a comment\n  b\n");
        NOVA_CHECK_STR_EQ(cfg2["text"].asString(), "a\n# not a comment\nb\n");

        // chomping: |- me aakhir newline nahi, default (clip) me ek, |+ me saare
        NOVA_CHECK_STR_EQ(Yaml::parse("text: |-\n  a\n  b\n")["text"].asString(), "a\nb");
        const Json clip = Yaml::parse("text: |\n  a\n\n\nnext: 1\n");
        NOVA_CHECK_STR_EQ(clip["text"].asString(), "a\n");
        NOVA_CHECK_EQ(clip["next"].toInt(), 1);
        NOVA_CHECK_STR_EQ(Yaml::parse("text: |+\n  a\n\n\nnext: 1\n")["text"].asString(), "a\n\n\n");

        // folded style bhi waisa hi chalta rahe
        NOVA_CHECK_STR_EQ(Yaml::parse("text: >\n  line one\n  line two\n")["text"].asString(),
                          "line one line two\n");

        // khaali/comment lines structure ko todni nahi chahiye
        const Json cfg3 = Yaml::parse("a: 1\n\n# beech ka comment\nb: 2\n\n");
        NOVA_CHECK_EQ(cfg3["a"].toInt(), 1);
        NOVA_CHECK_EQ(cfg3["b"].toInt(), 2);
        const Json seq = Yaml::parse("list:\n  - one\n\n  # comment\n  - two\n");
        NOVA_CHECK_EQ(seq["list"].size(), 2u);
        NOVA_CHECK_STR_EQ(seq["list"][1].asString(), "two");
    }

    // ---- 16: "---" ke saath trailing space/comment ho to bhi document marker ----
    {
        const Json cfg = Yaml::parse("--- # config file\nserver: localhost\nport: 8080\n");
        NOVA_CHECK_TRUE(cfg.isObject());
        NOVA_CHECK_STR_EQ(cfg["server"].asString(), "localhost");
        NOVA_CHECK_EQ(cfg["port"].toInt(), 8080);

        // trailing spaces wala marker bhi
        const Json cfg2 = Yaml::parse("---   \nkey: value\n");
        NOVA_CHECK_STR_EQ(cfg2["key"].asString(), "value");

        // doosra document phir bhi ignore hota hai (pehla hi lete hain)
        const Json cfg3 = Yaml::parse("a: 1\n--- # second\nb: 2\n");
        NOVA_CHECK_EQ(cfg3["a"].toInt(), 1);
        NOVA_CHECK_EQ(cfg3.count("b"), 0u);
    }

    // ---- 17: INI dump() default section ka header nahi hota, to wo pehle aaye ----
    {
        Ini ini;
        ini.set("app", "port", "8080");   // named section pehle add hua
        ini.set("", "top", "1");          // default section baad me
        ini.set("", "other", "2");

        const std::string text = ini.dump();
        const Ini back = Ini::parse(text);

        NOVA_CHECK_STR_EQ(back.get("", "top"), "1");
        NOVA_CHECK_STR_EQ(back.get("", "other"), "2");
        NOVA_CHECK_STR_EQ(back.get("app", "port"), "8080");
        // default section ke keys "app" ke andar nahi ghusne chahiye
        NOVA_CHECK_FALSE(back.has("app", "top"));
        NOVA_CHECK_FALSE(back.has("app", "other"));

        // default section pehle hi ho to bhi sab theek
        Ini ini2;
        ini2.set("", "top", "1");
        ini2.set("app", "port", "8080");
        const Ini back2 = Ini::parse(ini2.dump());
        NOVA_CHECK_STR_EQ(back2.get("", "top"), "1");
        NOVA_CHECK_STR_EQ(back2.get("app", "port"), "8080");
        NOVA_CHECK_FALSE(back2.has("app", "top"));
    }

    // ---- 28: XML me internal subset wala DOCTYPE ----
    {
        const std::string xml =
            "<!DOCTYPE root [\n"
            "  <!ENTITY foo \"bar\">\n"
            "  <!ELEMENT root (a)>\n"
            "]>\n"
            "<root><a>1</a></root>";
        XmlNode doc = Xml::parse(xml);
        const std::vector<std::string> text = Xml::selectText(doc, "/root/a/text()");
        NOVA_CHECK_EQ(text.size(), 1u);
        NOVA_CHECK_STR_EQ(text[0], "1");

        // quotes ke andar wala '>' bhi confuse na kare
        const std::string xml2 =
            "<!DOCTYPE root [ <!ENTITY x \"a>b\"> ]>\n<root><a>ok</a></root>";
        const std::vector<std::string> text2 = Xml::selectText(Xml::parse(xml2), "/root/a/text()");
        NOVA_CHECK_EQ(text2.size(), 1u);
        NOVA_CHECK_STR_EQ(text2[0], "ok");

        // saada DOCTYPE pehle jaisa hi
        NOVA_CHECK_NO_THROW(Xml::parse("<!DOCTYPE root>\n<root><a>x</a></root>"));

        // band na hua DOCTYPE ab bhi error deta hai
        NOVA_CHECK_THROWS(Xml::parse("<!DOCTYPE root [ <!ENTITY x \"y\"> <root></root>"));
    }

    // ---- 29: YAML mapping key ke escape bhi khulne chahiye ----
    {
        Json doc = Json::object();
        doc["a\"b"] = "quote";
        doc["c\\d"] = "slash";
        doc["e\nf"] = "newline";
        doc["plain"] = "ok";

        const std::string text = Yaml::dump(doc);
        const Json back = Yaml::parse(text);

        NOVA_CHECK_EQ(back.size(), 4u);
        NOVA_CHECK_EQ(back.count("a\"b"), 1u);
        NOVA_CHECK_EQ(back.count("c\\d"), 1u);
        NOVA_CHECK_EQ(back.count("e\nf"), 1u);
        NOVA_CHECK_STR_EQ(back["a\"b"].asString(), "quote");
        NOVA_CHECK_STR_EQ(back["c\\d"].asString(), "slash");
        NOVA_CHECK_STR_EQ(back["e\nf"].asString(), "newline");
        NOVA_CHECK_STR_EQ(back["plain"].asString(), "ok");

        // single-quoted key: sirf '' -> '
        const Json sq = Yaml::parse("'it''s': 1\n");
        NOVA_CHECK_EQ(sq.count("it's"), 1u);
        NOVA_CHECK_EQ(sq["it's"].toInt(), 1);
    }

    // ---- 30: CSV ki khaali lines ka behaviour consistent ho ----
    {
        // file ke aakhir wali khaali lines record nahi hain — chahe ek ho ya teen
        NOVA_CHECK_EQ(Csv::parse("a,b\n\n").size(), 1u);
        NOVA_CHECK_EQ(Csv::parse("a,b\n\n\n").size(), 1u);
        NOVA_CHECK_EQ(Csv::parse("a,b\n").size(), 1u);
        NOVA_CHECK_EQ(Csv::parse("a,b").size(), 1u);

        // beech wali khaali line ek khaali record hi rehti hai
        NOVA_CHECK_EQ(Csv::parse("a,b\n\nc,d\n").size(), 3u);
        NOVA_CHECK_STR_EQ(Csv::parse("a,b\n\nc,d\n")[1][0], "");
        NOVA_CHECK_STR_EQ(Csv::parse("a,b\n\nc,d\n")[2][1], "d");

        // poori file khaali rows ki ho to round-trip na toote
        const Csv::Rows oneEmpty{{std::string()}};
        NOVA_CHECK_EQ(Csv::parse("\n").size(), 1u);
        NOVA_CHECK_STR_EQ(Csv::write(oneEmpty), "\n");
    }

    // ---- 31: HTML — hasClass ka whitespace, aur [attr=""] ka match ----
    {
        const HtmlNode root = HtmlParser::parse(
            "<div class=\"a\tb\nc\">x</div>"
            "<p data-x=\"\">empty</p>"
            "<p data-x=\"1\">one</p>"
            "<span>none</span>");

        // tab/newline se alag kiye gaye class bhi match hone chahiye
        NOVA_CHECK_EQ(HtmlParser::query(root, ".b").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(root, ".c").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(root, ".a").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(root, ".zz").size(), 0u);

        // [attr=""] sirf khaali value wale element se match kare, sabse nahi
        NOVA_CHECK_EQ(HtmlParser::query(root, "p[data-x=\"\"]").size(), 1u);
        NOVA_CHECK_STR_EQ(HtmlParser::queryFirst(root, "p[data-x=\"\"]").text, "empty");
        // [attr="1"] pehle jaisa, aur [attr] (bina value) dono p se match kare
        NOVA_CHECK_EQ(HtmlParser::query(root, "p[data-x=\"1\"]").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(root, "p[data-x]").size(), 2u);
        NOVA_CHECK_EQ(HtmlParser::query(root, "span[data-x]").size(), 0u);
    }

    // ---- 32: XML [n] har parent ke apne result par lagta hai ----
    {
        const std::string xml =
            "<root>"
            "<g id=\"1\"><i>a</i><i>b</i></g>"
            "<g id=\"2\"><i>c</i><i>d</i></g>"
            "</root>";
        const XmlNode root = Xml::parse(xml);

        // pehle flattened set par index lagta tha -> sirf ek hi node milta tha
        const std::vector<XmlNode> first = Xml::select(root, "/root/g/i[1]");
        NOVA_CHECK_EQ(first.size(), 2u);
        if (first.size() == 2u) {
            NOVA_CHECK_STR_EQ(first[0].text, "a");
            NOVA_CHECK_STR_EQ(first[1].text, "c");
        }

        const std::vector<std::string> firstText = Xml::selectText(root, "/root/g/i[1]/text()");
        NOVA_CHECK_EQ(firstText.size(), 2u);
        if (firstText.size() == 2u) {
            NOVA_CHECK_STR_EQ(firstText[0], "a");
            NOVA_CHECK_STR_EQ(firstText[1], "c");
        }

        const std::vector<std::string> second = Xml::selectText(root, "/root/g/i[2]/text()");
        NOVA_CHECK_EQ(second.size(), 2u);
        if (second.size() == 2u) {
            NOVA_CHECK_STR_EQ(second[0], "b");
            NOVA_CHECK_STR_EQ(second[1], "d");
        }

        // g[1] root ka ek hi child hai, i[3] kisi ke paas nahi
        NOVA_CHECK_EQ(Xml::select(root, "/root/g[1]/i").size(), 2u);
        NOVA_CHECK_EQ(Xml::select(root, "/root/g/i[3]").size(), 0u);
        // ek hi parent wala purana case bhi waisa hi
        NOVA_CHECK_EQ(Xml::select(root, "/root/g[2]").size(), 1u);
        NOVA_CHECK_STR_EQ(Xml::select(root, "/root/g[2]")[0].attribute("id"), "2");
    }

    // ---- 35: Toml.hpp ka comment — inf/nan string nahi, double hote hain ----
    {
        const Json inf = Toml::parse("x = inf");
        NOVA_CHECK_TRUE(inf["x"].isNumber());
        NOVA_CHECK_TRUE(inf["x"].toDouble() > 1e308);
        const Json ninf = Toml::parse("x = -inf");
        NOVA_CHECK_TRUE(ninf["x"].toDouble() < -1e308);
        const Json nan = Toml::parse("x = nan");
        NOVA_CHECK_TRUE(nan["x"].isNumber());
        NOVA_CHECK_TRUE(nan["x"].toDouble() != nan["x"].toDouble());   // NaN khud se barabar nahi
    }
}
NOVA_TEST_END();
