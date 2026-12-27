// ============================================================
//  nova::Base64 / nova::Base64Url self-check
// ============================================================

#include <nova/Encoding/Base64.hpp>
#include <nova/Encoding/EncodingError.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Base64")

    // ---- RFC 4648 test vectors ----
    NOVA_CHECK_STR_EQ(Base64::encode(""), "");
    NOVA_CHECK_STR_EQ(Base64::encode("f"), "Zg==");
    NOVA_CHECK_STR_EQ(Base64::encode("fo"), "Zm8=");
    NOVA_CHECK_STR_EQ(Base64::encode("foo"), "Zm9v");
    NOVA_CHECK_STR_EQ(Base64::encode("foob"), "Zm9vYg==");
    NOVA_CHECK_STR_EQ(Base64::encode("fooba"), "Zm9vYmE=");
    NOVA_CHECK_STR_EQ(Base64::encode("foobar"), "Zm9vYmFy");

    NOVA_CHECK_STR_EQ(Base64::decode("Zg=="), "f");
    NOVA_CHECK_STR_EQ(Base64::decode("Zm8="), "fo");
    NOVA_CHECK_STR_EQ(Base64::decode("Zm9v"), "foo");
    NOVA_CHECK_STR_EQ(Base64::decode("Zm9vYmFy"), "foobar");
    NOVA_CHECK_STR_EQ(Base64::decode("SGVsbG8="), "Hello");

    // ---- binary data round trip ----
    {
        std::string raw;
        for (int i = 0; i < 256; ++i) raw += static_cast<char>(i);
        const std::string encoded = Base64::encode(raw);
        NOVA_CHECK_STR_EQ(Base64::decode(encoded), raw);
        NOVA_CHECK_EQ(encoded.size(), Base64::encodedSize(raw.size()));
    }

    // ---- whitespace ignore hota hai ----
    NOVA_CHECK_STR_EQ(Base64::decode("SGVs\nbG8="), "Hello");
    NOVA_CHECK_STR_EQ(Base64::decode(" SGVs bG8= "), "Hello");

    // ---- galat input ----
    NOVA_CHECK_THROWS(Base64::decode("!!!!"));
    NOVA_CHECK_STR_EQ(Base64::decode("SGVsbG8"), "Hello");   // padding ke bina bhi chalta hai
    NOVA_CHECK_FALSE(Base64::isValid("A"));
    NOVA_CHECK_FALSE(Base64::isValid("****"));
    NOVA_CHECK_TRUE(Base64::isValid("SGVsbG8="));

    {
        std::string out = "purana";
        NOVA_CHECK_TRUE(Base64::tryDecode("SGVsbG8=", out));
        NOVA_CHECK_STR_EQ(out, "Hello");
        NOVA_CHECK_FALSE(Base64::tryDecode("@@@", out));
    }

    // ---- Base64Url ----
    NOVA_CHECK_STR_EQ(Base64Url::encode("Hello"), "SGVsbG8");            // no padding
    NOVA_CHECK_STR_EQ(Base64Url::encode("Hello", true), "SGVsbG8=");
    NOVA_CHECK_STR_EQ(Base64Url::decode("SGVsbG8"), "Hello");
    NOVA_CHECK_STR_EQ(Base64Url::decode("SGVsbG8="), "Hello");

    {
        // 0xFF 0xFE 0xFD -> "//79" standard me, "__79" URL me
        const std::string raw("\xff\xfe\xfd", 3);
        NOVA_CHECK_STR_EQ(Base64::encode(raw), "//79");
        NOVA_CHECK_STR_EQ(Base64Url::encode(raw), "__79");
        NOVA_CHECK_STR_EQ(Base64Url::decode("__79"), raw);
        NOVA_CHECK_STR_EQ(Base64Url::decode("//79"), raw);   // standard alphabet bhi chalta hai

        // URL-safe alphabet ka asli farq: 0xFB 0xFF -> "+/8" vs "-_8"
        const std::string raw2("\xfb\xff", 2);
        NOVA_CHECK_STR_EQ(Base64::encode(raw2), "+/8=");
        NOVA_CHECK_STR_EQ(Base64Url::encode(raw2), "-_8");
    }

    NOVA_CHECK_FALSE(Base64Url::isValid("a"));
    NOVA_CHECK_THROWS(Base64Url::decode("@@@@"));

NOVA_TEST_END()
