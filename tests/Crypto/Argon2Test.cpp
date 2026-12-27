// ============================================================
//  nova::Argon2 self-check (RFC 9106 / argon2-cffi vectors)
// ============================================================

#include <nova/Crypto/Argon2.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Encoding/Hex.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Argon2")

    // ---- reference vectors (argon2-cffi se) ----
    {
        Argon2::Params p;
        p.memoryKiB = 256;
        p.iterations = 2;
        p.parallelism = 1;
        p.hashLength = 32;

        const auto id = Argon2::derive("password", "somesalt12345678", p, Argon2::Variant::Argon2id);
        NOVA_CHECK_STR_EQ(Hex::encode(id.data(), id.size()),
                          "8110e1165eb0e1114ee37d5ff017573ba0084b8366b4108db44749954b8d9871");

        const auto i = Argon2::derive("password", "somesalt12345678", p, Argon2::Variant::Argon2i);
        NOVA_CHECK_STR_EQ(Hex::encode(i.data(), i.size()),
                          "68cc9ef39741ef7b870f472cb937102affe9cdba89c754b5a7c72a725038f3a0");

        const auto d = Argon2::derive("password", "somesalt12345678", p, Argon2::Variant::Argon2d);
        NOVA_CHECK_EQ(d.size(), 32u);
    }

    // ---- parallelism 2 ----
    {
        Argon2::Params p;
        p.memoryKiB = 64;
        p.iterations = 1;
        p.parallelism = 2;
        p.hashLength = 32;
        const auto tag = Argon2::derive("password", "somesalt12345678", p, Argon2::Variant::Argon2id);
        NOVA_CHECK_STR_EQ(Hex::encode(tag.data(), tag.size()),
                          "8852c047801b355e817dead9302d409952da51d2af58b6727f96b1202a41ed65");
    }

    // ---- hash / verify (chhote params, fast) ----
    {
        Argon2::Params p;
        p.memoryKiB = 64;
        p.iterations = 1;
        p.parallelism = 1;
        p.hashLength = 32;

        const std::string hash = Argon2::hash("mera-password", p);
        NOVA_CHECK_TRUE(Argon2::isHash(hash));
        NOVA_CHECK_STR_EQ(hash.substr(0, 10), "$argon2id$");
        NOVA_CHECK(hash.find("$v=19$m=64,t=1,p=1$") != std::string::npos);
        NOVA_CHECK_TRUE(Argon2::verify("mera-password", hash));
        NOVA_CHECK_FALSE(Argon2::verify("galat", hash));

        const std::string hash2 = Argon2::hash("mera-password", p);
        NOVA_CHECK(hash != hash2);           // naya salt har baar
        NOVA_CHECK_TRUE(Argon2::verify("mera-password", hash2));

        const std::string hashI = Argon2::hash("mera-password", p, Argon2::Variant::Argon2i);
        NOVA_CHECK_STR_EQ(hashI.substr(0, 9), "$argon2i$");
        NOVA_CHECK_TRUE(Argon2::verify("mera-password", hashI));
    }

    // ---- galat params ----
    {
        Argon2::Params p;
        p.memoryKiB = 16;
        p.parallelism = 4;          // 16 < 8*4 -> galat
        NOVA_CHECK_THROWS(Argon2::derive("pw", "somesalt12345678", p));

        Argon2::Params q;
        q.iterations = 0;
        NOVA_CHECK_THROWS(Argon2::derive("pw", "somesalt12345678", q));

        NOVA_CHECK_THROWS(Argon2::derive("pw", "short"));    // salt < 8 byte
    }

    // ---- galat encoded text ----
    NOVA_CHECK_FALSE(Argon2::isHash("not-a-hash"));
    NOVA_CHECK_FALSE(Argon2::verify("pw", "not-a-hash"));
    NOVA_CHECK_FALSE(Argon2::verify("pw", "$argon2id$v=19$m=64,t=1,p=1$abc$def"));

NOVA_TEST_END()
