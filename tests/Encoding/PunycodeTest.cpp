// ============================================================
//  nova::Punycode self-check (RFC 3492 + IDN)
// ============================================================

#include <nova/Encoding/EncodingError.hpp>
#include <nova/Encoding/Punycode.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Punycode")

    // ---- encode / decode ----
    NOVA_CHECK_STR_EQ(Punycode::encode("m\xc3\xbcnchen"), "mnchen-3ya");
    NOVA_CHECK_STR_EQ(Punycode::encode("b\xc3\xbc" "cher"), "bcher-kva");
    NOVA_CHECK_STR_EQ(Punycode::encode("r\xc3\xa4ksm\xc3\xb6rg\xc3\xa5s"), "rksmrgs-5wao1o");
    NOVA_CHECK_STR_EQ(Punycode::encode("\xe4\xbe\x8b\xe3\x81\x88"), "r8jz45g");   // 例え
    NOVA_CHECK_STR_EQ(Punycode::encode("hello"), "hello-");                        // sab ASCII

    NOVA_CHECK_STR_EQ(Punycode::decode("mnchen-3ya"), "m\xc3\xbcnchen");
    NOVA_CHECK_STR_EQ(Punycode::decode("bcher-kva"), "b\xc3\xbc" "cher");
    NOVA_CHECK_STR_EQ(Punycode::decode("r8jz45g"), "\xe4\xbe\x8b\xe3\x81\x88");

    // ---- toAscii / toUnicode ----
    NOVA_CHECK_STR_EQ(Punycode::toAscii("m\xc3\xbcnchen.de"), "xn--mnchen-3ya.de");
    NOVA_CHECK_STR_EQ(Punycode::toUnicode("xn--mnchen-3ya.de"), "m\xc3\xbcnchen.de");
    NOVA_CHECK_STR_EQ(Punycode::toAscii("example.com"), "example.com");            // ASCII waisa hi
    NOVA_CHECK_STR_EQ(Punycode::toUnicode("example.com"), "example.com");
    NOVA_CHECK_STR_EQ(Punycode::toAscii("www.m\xc3\xbcnchen.de"), "www.xn--mnchen-3ya.de");
    NOVA_CHECK_STR_EQ(Punycode::toUnicode("www.xn--mnchen-3ya.de"), "www.m\xc3\xbcnchen.de");
    NOVA_CHECK_STR_EQ(Punycode::toAscii("\xe0\xa4\xad\xe0\xa4\xbe\xe0\xa4\xb0\xe0\xa4\xa4.in"),
                      "xn--h2brj9c.in");   // भारत.in
    NOVA_CHECK_STR_EQ(Punycode::toUnicode("xn--h2brj9c.in"), "\xe0\xa4\xad\xe0\xa4\xbe\xe0\xa4\xb0\xe0\xa4\xa4.in");

    // ---- isAscii ----
    NOVA_CHECK_TRUE(Punycode::isAscii("example.com"));
    NOVA_CHECK_FALSE(Punycode::isAscii("m\xc3\xbcnchen"));
    NOVA_CHECK_TRUE(Punycode::isAscii(""));

    // ---- round trip ----
    {
        const std::string domain = "test.m\xc3\xbcnchen.de.\xe4\xbe\x8b\xe3\x81\x88.jp";
        NOVA_CHECK_STR_EQ(Punycode::toUnicode(Punycode::toAscii(domain)), domain);
    }

    // ---- galat input ----
    NOVA_CHECK_THROWS(Punycode::encode("\xff\xfe"));     // galat UTF-8
    NOVA_CHECK_THROWS(Punycode::decode("abc-@@@"));

NOVA_TEST_END()
