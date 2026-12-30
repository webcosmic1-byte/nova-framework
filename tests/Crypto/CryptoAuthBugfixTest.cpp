// ============================================================
//  CryptoAuthBugfixTest — Crypto / Auth review findings ke regression tests
//  (4: bcrypt cost DoS bound, 15: $2a$, 16: Jwt empty secret,
//   17: digest() idempotent, 18: AesCbc padding oracle)
// ============================================================

#include <nova/Auth/Jwt.hpp>
#include <nova/Crypto/Aes.hpp>
#include <nova/Crypto/Bcrypt.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Crypto/Md5.hpp>
#include <nova/Crypto/Sha1.hpp>
#include <nova/Crypto/Sha256.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("Crypto/Auth bugfix regressions")
{
    // ---- 4 + 15. bcrypt: verify ka cost ceiling, $2a$ unsupported ----
    {
        const std::string hash = Bcrypt::hash("pw", 4);
        NOVA_CHECK_TRUE(Bcrypt::verify("pw", hash));

        // cost 21: isHash/costOf pehchante hain, par verify compute nahi karta (DoS bound)
        std::string cost21 = hash;
        cost21[4] = '2';
        cost21[5] = '1';
        NOVA_CHECK_TRUE(Bcrypt::isHash(cost21));
        NOVA_CHECK_EQ(Bcrypt::costOf(cost21), 21);
        NOVA_CHECK_FALSE(Bcrypt::verify("pw", cost21));

        std::string cost31 = hash;
        cost31[4] = '3';
        cost31[5] = '1';
        NOVA_CHECK_TRUE(Bcrypt::isHash(cost31));
        NOVA_CHECK_FALSE(Bcrypt::verify("pw", cost31));

        // legacy $2a$: ASCII password par $2b$ jaisa hi hai
        std::string legacy = hash;
        legacy[2] = 'a';
        NOVA_CHECK_TRUE(Bcrypt::isHash(legacy));
        NOVA_CHECK_TRUE(Bcrypt::verify("pw", legacy));

        // par high-bit (non-ASCII) password wala $2a$ verify nahi hota
        // (purane sign-extension bug ka hash $2b$ se alag hota hai)
        std::string uni = "p";
        uni += static_cast<char>(0xC3);
        uni += static_cast<char>(0xA9);
        uni += "ssword";
        std::string legacyUni = Bcrypt::hash(uni, 4);
        legacyUni[2] = 'a';
        NOVA_CHECK_FALSE(Bcrypt::verify(uni, legacyUni));

        // $2y$ $2b$ jaisa hi hai
        std::string php = hash;
        php[2] = 'y';
        NOVA_CHECK_TRUE(Bcrypt::isHash(php));
        NOVA_CHECK_TRUE(Bcrypt::verify("pw", php));
    }

    // ---- 16. Jwt: khaali secret ----
    {
        Json claims = Json::object();
        claims["sub"] = Json("user-1");

        NOVA_CHECK_THROWS(Jwt::sign(claims, ""));
        NOVA_CHECK_THROWS(Jwt::create(claims, ""));
        const std::string token = Jwt::create(claims, "secret", 3600);
        NOVA_CHECK_THROWS(Jwt::verify(token, ""));

        Json payload;
        NOVA_CHECK_FALSE(Jwt::tryVerify(token, "", payload));
        NOVA_CHECK_TRUE(Jwt::tryVerify(token, "secret", payload));
        NOVA_CHECK_STR_EQ(payload["sub"].asString(), "user-1");
    }

    // ---- 17. digest() object ko mutate nahi karta ----
    {
        Sha256 sha;
        sha.update("hello");
        const Sha256::Digest d1 = sha.digest();
        const Sha256::Digest d2 = sha.digest();
        NOVA_CHECK_TRUE(d1 == d2);
        NOVA_CHECK_STR_EQ(sha.hexDigest(),
                          "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824");
        NOVA_CHECK_STR_EQ(sha.hexDigest(),
                          "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824");

        // digest ke baad update -> streaming aage chalti hai
        Sha256 stream;
        stream.update("hello");
        NOVA_CHECK_STR_EQ(stream.hexDigest(), Sha256::hex("hello"));
        stream.update(" world");
        NOVA_CHECK_STR_EQ(stream.hexDigest(), Sha256::hex("hello world"));

        Sha1 sha1;
        sha1.update("abc");
        const Sha1::Digest s1 = sha1.digest();
        const Sha1::Digest s2 = sha1.digest();
        NOVA_CHECK_TRUE(s1 == s2);
        NOVA_CHECK_STR_EQ(sha1.hexDigest(), "a9993e364706816aba3e25717850c26c9cd0d89d");

        Md5 md5;
        md5.update("abc");
        const Md5::Digest m1 = md5.digest();
        const Md5::Digest m2 = md5.digest();
        NOVA_CHECK_TRUE(m1 == m2);
        NOVA_CHECK_STR_EQ(md5.hexDigest(), "900150983cd24fb0d6963f7d28e17f72");
    }

    // ---- 18. AesCbc: ek hi error message (padding oracle nahi) + seal/open ----
    {
        const std::string key = "0123456789abcdef";     // 16-byte key
        const std::string iv = "abcdef0123456789";
        const std::string ct = AesCbc::encrypt("secret text", key, iv);
        NOVA_CHECK_STR_EQ(AesCbc::decrypt(ct, key, iv), "secret text");

        std::string msg1;
        std::string msg2;
        for (std::size_t k = 0; k < 8 && msg1.empty(); ++k) {
            std::string bad = ct;
            bad[bad.size() - 1] = static_cast<char>(bad[bad.size() - 1] ^ (k + 1));
            try {
                (void)AesCbc::decrypt(bad, key, iv);
            } catch (const CryptoError& e) {
                msg1 = e.what();
            }
        }
        for (std::size_t k = 0; k < 8 && msg2.empty(); ++k) {
            std::string bad = ct;
            bad[0] = static_cast<char>(bad[0] ^ (k + 1));
            try {
                (void)AesCbc::decrypt(bad, key, iv);
            } catch (const CryptoError& e) {
                msg2 = e.what();
            }
        }
        NOVA_CHECK(!msg1.empty());
        NOVA_CHECK_STR_EQ(msg1, msg2);      // dono failure modes ek hi message

        // encrypt-then-MAC
        const std::string sealed = AesCbc::seal("secret text", key, iv);
        NOVA_CHECK_STR_EQ(AesCbc::open(sealed, key), "secret text");
        std::string tampered = sealed;
        tampered[20] = static_cast<char>(tampered[20] ^ 0x01);
        NOVA_CHECK_THROWS(AesCbc::open(tampered, key));
        NOVA_CHECK_THROWS(AesCbc::open(sealed, "ffffffffffffffff"));
    }
}
NOVA_TEST_END()
