// ============================================================
//  nova::Bcrypt self-check
// ============================================================

#include <nova/Crypto/Bcrypt.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Bcrypt")

    // ---- known hash ($2a$, OpenBSD/Python se) ----
    {
        const std::string known = "$2a$10$N9qo8uLOickgx2ZMRZoMye8fOsiTWZqYtkxvXkKm8BMzjT7t/vIdq";
        NOVA_CHECK_TRUE(Bcrypt::verify("password", known));
        NOVA_CHECK_FALSE(Bcrypt::verify("password2", known));
        NOVA_CHECK_TRUE(Bcrypt::isHash(known));
        NOVA_CHECK_EQ(Bcrypt::costOf(known), 10);
    }

    // ---- khud ka hash (cost 4 = fast) ----
    {
        const std::string hash = Bcrypt::hash("mera-password", 4);
        NOVA_CHECK_EQ(hash.size(), 60u);
        NOVA_CHECK_STR_EQ(hash.substr(0, 7), "$2b$04$");
        NOVA_CHECK_TRUE(Bcrypt::isHash(hash));
        NOVA_CHECK_EQ(Bcrypt::costOf(hash), 4);
        NOVA_CHECK_TRUE(Bcrypt::verify("mera-password", hash));
        NOVA_CHECK_FALSE(Bcrypt::verify("galat", hash));
    }

    // ---- salt har baar naya -> same password ka hash alag ----
    {
        const std::string a = Bcrypt::hash("same", 4);
        const std::string b = Bcrypt::hash("same", 4);
        NOVA_CHECK(a != b);
        NOVA_CHECK_TRUE(Bcrypt::verify("same", a));
        NOVA_CHECK_TRUE(Bcrypt::verify("same", b));
    }

    // ---- 72 byte se aage ignore ----
    {
        const std::string base(72, 'x');
        const std::string hash = Bcrypt::hash(base + "EXTRA-IGNORED", 4);
        NOVA_CHECK_TRUE(Bcrypt::verify(base + "EXTRA-IGNORED", hash));
        NOVA_CHECK_TRUE(Bcrypt::verify(base, hash));
    }

    // ---- galat hash text ----
    NOVA_CHECK_FALSE(Bcrypt::isHash("not-a-hash"));
    NOVA_CHECK_FALSE(Bcrypt::isHash("$2b$04$short"));
    NOVA_CHECK_EQ(Bcrypt::costOf("not-a-hash"), -1);
    NOVA_CHECK_FALSE(Bcrypt::verify("x", "not-a-hash"));
    NOVA_CHECK_FALSE(Bcrypt::verify("x", ""));

    // ---- galat cost ----
    NOVA_CHECK_THROWS(Bcrypt::hash("x", 3));
    NOVA_CHECK_THROWS(Bcrypt::hash("x", 32));

    // ---- UTF-8 / khaali password ----
    {
        const std::string hash = Bcrypt::hash("", 4);
        NOVA_CHECK_TRUE(Bcrypt::verify("", hash));
        NOVA_CHECK_FALSE(Bcrypt::verify("x", hash));

        const std::string hindi = Bcrypt::hash("namaste \xe0\xa4\xa8\xe0\xa4\xae\xe0\xa4\xb8\xe0\xa5\x8d\xe0\xa4\xa4\xe0\xa5\x87", 4);
        NOVA_CHECK_TRUE(Bcrypt::verify("namaste \xe0\xa4\xa8\xe0\xa4\xae\xe0\xa4\xb8\xe0\xa5\x8d\xe0\xa4\xa4\xe0\xa5\x87", hindi));
    }

NOVA_TEST_END()
