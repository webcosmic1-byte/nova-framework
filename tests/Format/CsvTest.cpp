// ============================================================
//  nova::Csv self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Csv")

    // ---- simple parse ----
    {
        const auto rows = Csv::parse("name,age\nRam,20\nSita,21\n");
        NOVA_CHECK_EQ(rows.size(), 3u);
        NOVA_CHECK_STR_EQ(rows[0][0], "name");
        NOVA_CHECK_STR_EQ(rows[1][0], "Ram");
        NOVA_CHECK_STR_EQ(rows[2][1], "21");
    }

    // ---- quoted fields + escaped quotes + newline in quotes ----
    {
        const auto rows = Csv::parse("a,\"b,c\",\"he said \"\"hi\"\"\"\n\"multi\nline\",x,y\n");
        NOVA_CHECK_EQ(rows.size(), 2u);
        NOVA_CHECK_EQ(rows[0].size(), 3u);
        NOVA_CHECK_STR_EQ(rows[0][1], "b,c");
        NOVA_CHECK_STR_EQ(rows[0][2], "he said \"hi\"");
        NOVA_CHECK_STR_EQ(rows[1][0], "multi\nline");
    }

    // ---- CRLF ----
    {
        const auto rows = Csv::parse("a,b\r\n1,2\r\n");
        NOVA_CHECK_EQ(rows.size(), 2u);
        NOVA_CHECK_STR_EQ(rows[1][1], "2");
    }

    // ---- headers ----
    {
        const auto table = Csv::parseWithHeaders("name,age\nRam,20\n");
        NOVA_CHECK_EQ(table.headers.size(), 2u);
        NOVA_CHECK_STR_EQ(table.headers[1], "age");
        NOVA_CHECK_EQ(table.rows.size(), 1u);
    }

    // ---- write ----
    {
        const std::string text = Csv::write({{"a", "b,c", "he said \"hi\""}, {"1", "2", "3"}});
        NOVA_CHECK_STR_EQ(text, "a,\"b,c\",\"he said \"\"hi\"\"\"\n1,2,3\n");
    }

    // ---- escapeField ----
    NOVA_CHECK_STR_EQ(Csv::escapeField("plain"), "plain");
    NOVA_CHECK_STR_EQ(Csv::escapeField("a,b"), "\"a,b\"");
    NOVA_CHECK_STR_EQ(Csv::escapeField("a\"b"), "\"a\"\"b\"");

    // ---- custom delimiter ----
    {
        const auto rows = Csv::parse("a;b;c\n1;2;3\n", ';');
        NOVA_CHECK_EQ(rows.size(), 2u);
        NOVA_CHECK_STR_EQ(rows[0][1], "b");
    }

    // ---- CSV -> JSON ----
    {
        const Json json = Csv::toJson("name,age\nRam,20\nSita,21\n");
        NOVA_CHECK_TRUE(json.isArray());
        NOVA_CHECK_EQ(json.size(), 2u);
        NOVA_CHECK_STR_EQ(json[0]["name"].asString(), "Ram");
        NOVA_CHECK_STR_EQ(json[1]["age"].asString(), "21");
    }

    // ---- JSON -> CSV ----
    {
        // Json object ke keys sorted hote hain (std::map) — isliye column order
        // alphabetical aata hai, data wahi rehta hai
        const Json json = Csv::toJson("name,age\nRam,20\n");
        const std::string back = Csv::fromJson(json);
        NOVA_CHECK_STR_EQ(back, "age,name\n20,Ram\n");
    }
    {
        const std::string text = Csv::fromJson(Json::parse("[[1,2],[3,4]]"));
        NOVA_CHECK_STR_EQ(text, "1,2\n3,4\n");
    }
    NOVA_CHECK_THROWS(Csv::fromJson(Json::parse("123")));

    // ---- galat input ----
    NOVA_CHECK_THROWS(Csv::parse("\"unterminated\n"));

    // ---- khaali input ----
    NOVA_CHECK_EQ(Csv::parse("").size(), 0u);

    // ---- regression: ek khaali cell wali row ka round-trip ----
    {
        const Csv::Rows single = {{ "" }};
        const std::string text = Csv::write(single);
        NOVA_CHECK_STR_EQ(text, "\n");
        const auto rows = Csv::parse(text);
        const bool oneRow = rows.size() == 1u && rows[0].size() == 1u;
        NOVA_CHECK_TRUE(oneRow);
        if (oneRow) NOVA_CHECK_STR_EQ(rows[0][0], "");

        const Csv::Rows both = {{ "" }, { "" }};
        const auto two = Csv::parse(Csv::write(both));
        NOVA_CHECK_EQ(two.size(), 2u);
        // normal trailing newline abhi bhi extra row nahi banata
        const auto one = Csv::parse("a\n");
        NOVA_CHECK_EQ(one.size(), 1u);
        NOVA_CHECK_STR_EQ(one[0][0], "a");
    }

NOVA_TEST_END()
