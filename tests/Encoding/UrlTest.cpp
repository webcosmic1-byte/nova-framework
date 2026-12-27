// ============================================================
//  nova::Url self-check
// ============================================================

#include <nova/Encoding/EncodingError.hpp>
#include <nova/Encoding/Url.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Url")

    // ---- encode ----
    NOVA_CHECK_STR_EQ(Url::encode(""), "");
    NOVA_CHECK_STR_EQ(Url::encode("hello"), "hello");
    NOVA_CHECK_STR_EQ(Url::encode("a b&c"), "a%20b%26c");
    NOVA_CHECK_STR_EQ(Url::encode("a b"), "a%20b");
    NOVA_CHECK_STR_EQ(Url::encode("file/name.txt"), "file%2Fname.txt");
    NOVA_CHECK_STR_EQ(Url::encode("a?b=c#d"), "a%3Fb%3Dc%23d");
    NOVA_CHECK_STR_EQ(Url::encode("100%"), "100%25");
    NOVA_CHECK_STR_EQ(Url::encode("abc-_.~"), "abc-_.~");     // unreserved rehte hain
    NOVA_CHECK_STR_EQ(Url::encode("+"), "%2B");
    NOVA_CHECK_STR_EQ(Url::encode("\xc3\xa9"), "%C3%A9");     // UTF-8 byte-wise

    // ---- encodePath: '/' bachta hai ----
    NOVA_CHECK_STR_EQ(Url::encodePath("file/name.txt"), "file/name.txt");
    NOVA_CHECK_STR_EQ(Url::encodePath("/a b/c d"), "/a%20b/c%20d");
    NOVA_CHECK_STR_EQ(Url::encodeComponent("a b"), "a%20b");

    // ---- decode ----
    NOVA_CHECK_STR_EQ(Url::decode("a%20b%26c"), "a b&c");
    NOVA_CHECK_STR_EQ(Url::decode("a+b"), "a+b");             // '+' waisa hi rehta hai
    NOVA_CHECK_STR_EQ(Url::decode("a%2Bb"), "a+b");
    NOVA_CHECK_STR_EQ(Url::decode("100%25"), "100%");
    NOVA_CHECK_STR_EQ(Url::decode("%c3%a9"), "\xc3\xa9");      // lowercase hex bhi chalta hai
    NOVA_CHECK_STR_EQ(Url::decode("plain"), "plain");

    // ---- form encoding ----
    NOVA_CHECK_STR_EQ(Url::encodeForm("a b"), "a+b");
    NOVA_CHECK_STR_EQ(Url::encodeForm("a+b"), "a%2Bb");
    NOVA_CHECK_STR_EQ(Url::encodeForm("name=Ram&city=Delhi"), "name%3DRam%26city%3DDelhi");
    NOVA_CHECK_STR_EQ(Url::decodeForm("a+b"), "a b");
    NOVA_CHECK_STR_EQ(Url::decodeForm("a%20b"), "a b");

    // ---- galat percent encoding ----
    NOVA_CHECK_FALSE(Url::isValid("a%2"));
    NOVA_CHECK_FALSE(Url::isValid("a%zz"));
    NOVA_CHECK_TRUE(Url::isValid("a%20b"));
    NOVA_CHECK_TRUE(Url::isValid("plain"));
    NOVA_CHECK_THROWS(Url::decode("a%zz"));
    NOVA_CHECK_THROWS(Url::decode("a%2"));
    NOVA_CHECK_THROWS(Url::decodeForm("%g1"));

    // ---- round trip ----
    {
        const std::string text = "Naam: Ram & Sons? (50%) = \xc2\xa9";
        NOVA_CHECK_STR_EQ(Url::decode(Url::encode(text)), text);
        NOVA_CHECK_STR_EQ(Url::decodeForm(Url::encodeForm(text)), text);
    }

NOVA_TEST_END()
