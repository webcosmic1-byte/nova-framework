// ============================================================
//  nova::Pbkdf2 self-check (RFC 6070 / common vectors)
// ============================================================

#include <nova/Crypto/Pbkdf2.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Pbkdf2")

    // ---- PBKDF2-HMAC-SHA256 ----
    NOVA_CHECK_STR_EQ(Pbkdf2::deriveHex("password", "salt", 1, 32),
                      "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    NOVA_CHECK_STR_EQ(Pbkdf2::deriveHex("password", "salt", 2, 32),
                      "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");

    // ---- PBKDF2-HMAC-SHA1 (RFC 6070) ----
    NOVA_CHECK_STR_EQ(Pbkdf2::deriveHex("password", "salt", 1, 20, Pbkdf2::Hash::Sha1),
                      "0c60c80f961f0e71f3a9b524af6012062fe037a6");
    NOVA_CHECK_STR_EQ(Pbkdf2::deriveHex("password", "salt", 2, 20, Pbkdf2::Hash::Sha1),
                      "ea6c014dc72d6f8ccd1ed92ace1d41f0d8de8957");

    // ---- key length digest se lamba (multi-block) ----
    {
        const auto key = Pbkdf2::derive("password", "salt", 2, 64);
        NOVA_CHECK_EQ(key.size(), 64u);
        const std::string hex = Pbkdf2::deriveHex("password", "salt", 2, 64);
        // pehla 32-byte block wahi hai jo 32-byte wale me aata hai
        NOVA_CHECK_STR_EQ(hex.substr(0, 64), "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
        NOVA_CHECK(hex.size() == 128u);
    }

    // ---- verify ----
    {
        const std::string saved = Pbkdf2::deriveHex("password", "salt", 2, 32);
        NOVA_CHECK_TRUE(Pbkdf2::verify("password", "salt", 2, 32, saved));
        NOVA_CHECK_FALSE(Pbkdf2::verify("galat", "salt", 2, 32, saved));
        NOVA_CHECK_FALSE(Pbkdf2::verify("password", "salt", 2, 32, "not-hex"));
        NOVA_CHECK_FALSE(Pbkdf2::verify("password", "salt", 2, 32, "aabb"));
    }

    // ---- galat parameters ----
    NOVA_CHECK_THROWS(Pbkdf2::derive("p", "s", 0, 32));
    NOVA_CHECK_THROWS(Pbkdf2::derive("p", "s", 1, 0));

NOVA_TEST_END()
