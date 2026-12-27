// ============================================================
//  nova::Password / nova::Crypto self-check
// ============================================================

#include <nova/Crypto/Argon2.hpp>
#include <nova/Crypto/Crypto.hpp>
#include <nova/Crypto/Password.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Password / nova::Crypto")

    // ---- bcrypt default ----
    {
        const std::string hash = Password::hash("mera-password", 4);
        NOVA_CHECK_STR_EQ(hash.substr(0, 7), "$2b$04$");
        NOVA_CHECK_TRUE(Password::verify("mera-password", hash));
        NOVA_CHECK_FALSE(Password::verify("galat", hash));
    }

    // ---- $2a$ bcrypt hash bhi verify hota hai ----
    {
        const std::string known =
            "$2a$10$N9qo8uLOickgx2ZMRZoMye8fOsiTWZqYtkxvXkKm8BMzjT7t/vIdq";
        NOVA_CHECK_TRUE(Password::verify("password", known));
        NOVA_CHECK_FALSE(Password::verify("galat", known));
    }

    // ---- argon2 hash bhi verify hota hai (auto-detect) ----
    {
        Argon2::Params p;
        p.memoryKiB = 64;
        p.iterations = 1;
        p.hashLength = 32;
        const std::string argonHash = Argon2::hash("mera-password", p);
        NOVA_CHECK_TRUE(Password::verify("mera-password", argonHash));
        NOVA_CHECK_FALSE(Password::verify("galat", argonHash));
        NOVA_CHECK_FALSE(Password::needsRehash(argonHash, 10));
    }

    // ---- needsRehash ----
    {
        const std::string cost4 = Password::hash("x", 4);
        NOVA_CHECK_TRUE(Password::needsRehash(cost4, 10));    // cost 4 < 10
        NOVA_CHECK_FALSE(Password::needsRehash(cost4, 4));
        NOVA_CHECK_TRUE(Password::needsRehash("not-a-hash", 10));
    }

    // ---- galat hash text ----
    NOVA_CHECK_FALSE(Password::verify("x", "not-a-hash"));
    NOVA_CHECK_FALSE(Password::verify("x", ""));
    NOVA_CHECK_FALSE(Password::verify("x", "$2b$04$short"));

    // ---- Crypto helpers ----
    {
        const auto bytes = Crypto::randomBytes(32);
        NOVA_CHECK_EQ(bytes.size(), 32u);
        NOVA_CHECK(Crypto::randomBytes(32) != bytes);

        const std::string key = Crypto::randomKey(32);
        NOVA_CHECK_EQ(key.size(), 32u);

        const std::string hex = Crypto::randomHex(8);
        NOVA_CHECK_EQ(hex.size(), 16u);

        NOVA_CHECK_TRUE(Crypto::constantTimeEquals("abc", "abc"));
        NOVA_CHECK_FALSE(Crypto::constantTimeEquals("abc", "abd"));
        NOVA_CHECK_FALSE(Crypto::constantTimeEquals("abc", "abcd"));
        NOVA_CHECK_TRUE(Crypto::constantTimeEquals("", ""));
    }

    // ---- wipe ----
    {
        std::string secret = "top-secret-key";
        Crypto::wipe(secret);
        NOVA_CHECK(secret.empty());

        char buf[8] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
        Crypto::wipe(buf, sizeof(buf));
        bool allZero = true;
        for (char c : buf) {
            if (c != 0) allZero = false;
        }
        NOVA_CHECK(allZero);
    }

NOVA_TEST_END()
