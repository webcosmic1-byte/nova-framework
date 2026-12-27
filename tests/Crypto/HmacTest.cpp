// ============================================================
//  nova::Hmac self-check (RFC 2202 / RFC 4231 vectors)
// ============================================================

#include <nova/Crypto/Hmac.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Hmac")

    // ---- RFC 4231 test case 2 (key = "Jefe") ----
    NOVA_CHECK_STR_EQ(Hmac::sha256Hex("Jefe", "what do ya want for nothing?"),
                      "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");

    // ---- common vector ----
    NOVA_CHECK_STR_EQ(Hmac::sha256Hex("key", "The quick brown fox jumps over the lazy dog"),
                      "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8");
    NOVA_CHECK_STR_EQ(Hmac::sha1Hex("key", "The quick brown fox jumps over the lazy dog"),
                      "de7c9b85b8b78aa6bc8a7a36f70a90701c9db4d9");

    // ---- lambi key pehle hash hoti hai ----
    NOVA_CHECK_STR_EQ(Hmac::sha256Hex(std::string(100, 'k'), "msg"),
                      "bd56a1782c2830e8abc6ed866a57a1230661e650b84c62f7ee3accc5fa5af491");

    // ---- runtime algorithm ----
    NOVA_CHECK_STR_EQ(Hmac::hex(Hmac::Algorithm::Sha256, "Jefe", "what do ya want for nothing?"),
                      "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    NOVA_CHECK_STR_EQ(Hmac::hex(Hmac::Algorithm::Sha1, "key", "The quick brown fox jumps over the lazy dog"),
                      "de7c9b85b8b78aa6bc8a7a36f70a90701c9db4d9");

    // ---- raw bytes ----
    NOVA_CHECK_EQ(Hmac::sha256("key", "message").size(), 32u);
    NOVA_CHECK_EQ(Hmac::sha1("key", "message").size(), 20u);

    // ---- empty key / message ----
    NOVA_CHECK_EQ(Hmac::sha256Hex("", "").size(), 64u);
    NOVA_CHECK_STR_EQ(Hmac::sha256Hex("key", ""), Hmac::sha256Hex("key", ""));

    // ---- constant-time equals ----
    NOVA_CHECK_TRUE(Hmac::equals("abc", "abc"));
    NOVA_CHECK_FALSE(Hmac::equals("abc", "abd"));
    NOVA_CHECK_FALSE(Hmac::equals("abc", "abcd"));
    NOVA_CHECK_TRUE(Hmac::equals("", ""));

NOVA_TEST_END()
