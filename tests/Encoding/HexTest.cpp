// ============================================================
//  nova::Hex self-check
// ============================================================

#include <nova/Encoding/EncodingError.hpp>
#include <nova/Encoding/Hex.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Hex")

    NOVA_CHECK_STR_EQ(Hex::encode(""), "");
    NOVA_CHECK_STR_EQ(Hex::encode("Hi"), "4869");
    NOVA_CHECK_STR_EQ(Hex::encodeUpper("Hi"), "4869");
    NOVA_CHECK_STR_EQ(Hex::encode("abc"), "616263");
    NOVA_CHECK_STR_EQ(Hex::encode(std::string("\xff\x00\x0a", 3)), "ff000a");
    NOVA_CHECK_STR_EQ(Hex::encodeUpper(std::string("\xff\xab", 2)), "FFAB");

    NOVA_CHECK_STR_EQ(Hex::decode("4869"), "Hi");
    NOVA_CHECK_STR_EQ(Hex::decode("4869"), "Hi");
    NOVA_CHECK_STR_EQ(Hex::decode("616263"), "abc");
    NOVA_CHECK_STR_EQ(Hex::decode("ff000a"), std::string("\xff\x00\x0a", 3));
    NOVA_CHECK_STR_EQ(Hex::decode("FFAB"), std::string("\xff\xab", 2));

    // ---- digit() ----
    NOVA_CHECK_EQ(Hex::digit('0'), 0);
    NOVA_CHECK_EQ(Hex::digit('9'), 9);
    NOVA_CHECK_EQ(Hex::digit('a'), 10);
    NOVA_CHECK_EQ(Hex::digit('f'), 15);
    NOVA_CHECK_EQ(Hex::digit('A'), 10);
    NOVA_CHECK_EQ(Hex::digit('F'), 15);
    NOVA_CHECK_EQ(Hex::digit('g'), -1);
    NOVA_CHECK_EQ(Hex::digit(' '), -1);

    // ---- galat input ----
    NOVA_CHECK_FALSE(Hex::isValid("486"));      // odd length
    NOVA_CHECK_FALSE(Hex::isValid("48g9"));     // galat char
    NOVA_CHECK_TRUE(Hex::isValid("4869"));
    NOVA_CHECK_TRUE(Hex::isValid(""));
    NOVA_CHECK_THROWS(Hex::decode("4"));
    NOVA_CHECK_THROWS(Hex::decode("zz"));

    {
        std::string out = "purana";
        NOVA_CHECK_FALSE(Hex::tryDecode("xyz1", out));
        NOVA_CHECK_TRUE(Hex::tryDecode("4869", out));
        NOVA_CHECK_STR_EQ(out, "Hi");
    }

    // ---- round trip ----
    {
        std::string raw;
        for (int i = 0; i < 256; ++i) raw += static_cast<char>(i);
        NOVA_CHECK_STR_EQ(Hex::decode(Hex::encode(raw)), raw);
        NOVA_CHECK_EQ(Hex::encode(raw).size(), 512u);
    }

NOVA_TEST_END()
