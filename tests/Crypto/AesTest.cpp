// ============================================================
//  nova::Aes / AesCbc / AesCtr / AesGcm self-check
//  (FIPS 197 + Python cryptography se liye vectors)
// ============================================================

#include <nova/Crypto/Aes.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Encoding/Hex.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Aes")

    // ---- FIPS 197 block vectors ----
    {
        const std::string key = Hex::decode("000102030405060708090a0b0c0d0e0f");
        const std::string pt = Hex::decode("00112233445566778899aabbccddeeff");
        Aes aes(key);
        NOVA_CHECK_EQ(aes.keySize(), 16u);
        NOVA_CHECK_EQ(aes.rounds(), 10);

        std::uint8_t out[16];
        aes.encryptBlock(reinterpret_cast<const std::uint8_t*>(pt.data()), out);
        NOVA_CHECK_STR_EQ(Hex::encode(out, 16), "69c4e0d86a7b0430d8cdb78070b4c55a");

        std::uint8_t back[16];
        aes.decryptBlock(out, back);
        NOVA_CHECK_STR_EQ(Hex::encode(back, 16), Hex::encode(pt.data(), pt.size()));
    }
    {
        const std::string key = Hex::decode("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
        const std::string pt = Hex::decode("00112233445566778899aabbccddeeff");
        Aes aes(key);
        NOVA_CHECK_EQ(aes.keySize(), 32u);
        NOVA_CHECK_EQ(aes.rounds(), 14);

        std::uint8_t out[16];
        aes.encryptBlock(reinterpret_cast<const std::uint8_t*>(pt.data()), out);
        NOVA_CHECK_STR_EQ(Hex::encode(out, 16), "8ea2b7ca516745bfeafc49904b496089");
    }
    // 24-byte key bhi chalti hai
    {
        Aes aes(Hex::decode("000102030405060708090a0b0c0d0e0f1011121314151617"));
        NOVA_CHECK_EQ(aes.keySize(), 24u);
        NOVA_CHECK_EQ(aes.rounds(), 12);
    }
    NOVA_CHECK_THROWS(Aes(std::string(10, 'k')));

    // ---- CBC ----
    {
        const std::string key = Hex::decode("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
        const std::string iv = Hex::decode("000102030405060708090a0b0c0d0e0f");
        const std::string pt = "hello world, this is a test of aes!";

        const std::string ct = AesCbc::encrypt(pt, key, iv);
        NOVA_CHECK_STR_EQ(Hex::encode(ct.data(), ct.size()),
                          "5d0c2c39c0391c8869c3b859ab3a4766af8d1c4590a71ca4185ac68455bd0674"
                          "f0af9317f5c3f99fd929c94eded26680");
        NOVA_CHECK_STR_EQ(AesCbc::decrypt(ct, key, iv), pt);

        // galat key -> CryptoError (ya kabhi-kabhi padding sahi nikle to galat plaintext)
        bool wrongKeyCaught = false;
        try {
            wrongKeyCaught = AesCbc::decrypt(ct, std::string(32, 'x'), iv) != pt;
        } catch (const CryptoError&) {
            wrongKeyCaught = true;
        }
        NOVA_CHECK(wrongKeyCaught);

        // galat iv -> wahi baat
        bool wrongIvCaught = false;
        try {
            wrongIvCaught = AesCbc::decrypt(ct, key, std::string(16, 'y')) != pt;
        } catch (const CryptoError&) {
            wrongIvCaught = true;
        }
        NOVA_CHECK(wrongIvCaught);

        // galat size
        NOVA_CHECK_THROWS(AesCbc::decrypt("short", key, iv));
    }

    // ---- CTR ----
    {
        const std::string key = Hex::decode("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
        const std::string iv = Hex::decode("000102030405060708090a0b0c0d0e0f");
        const std::string pt = "hello world, this is a test of aes!";

        const std::string ct = AesCtr::encrypt(pt, key, iv);
        NOVA_CHECK_STR_EQ(Hex::encode(ct.data(), ct.size()),
                          "320b683b67db06f98242311122b7cefb13d379a6e3e4782930658f711d8300ae791656");
        NOVA_CHECK_EQ(ct.size(), pt.size());                  // no padding
        NOVA_CHECK_STR_EQ(AesCtr::decrypt(ct, key, iv), pt);
    }

    // ---- GCM ----
    {
        const std::string key = Hex::decode("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
        const std::string nonce = Hex::decode("000102030405060708090a0b");
        const std::string pt = "hello world, this is a test of aes!";

        const auto r = AesGcm::encrypt(pt, key, nonce, "aad");
        NOVA_CHECK_STR_EQ(Hex::encode(r.ciphertext.data(), r.ciphertext.size()),
                          "2f67ba77aac5b574ff2df3a7919d1004f0f6ee47d01a7f085d1491a5720f20d364638f");
        NOVA_CHECK_STR_EQ(Hex::encode(r.tag.data(), r.tag.size()),
                          "faed0545f3f271484036d0f4537a209b");
        NOVA_CHECK_STR_EQ(AesGcm::decrypt(r.ciphertext, r.tag, key, nonce, "aad"), pt);

        // aad badla -> tag galat -> CryptoError
        NOVA_CHECK_THROWS(AesGcm::decrypt(r.ciphertext, r.tag, key, nonce, "other"));
        // ciphertext ka ek bit badla -> CryptoError
        {
            std::string bad = r.ciphertext;
            bad[0] = static_cast<char>(bad[0] ^ 0x01);
            NOVA_CHECK_THROWS(AesGcm::decrypt(bad, r.tag, key, nonce, "aad"));
        }

        // seal / open
        const std::string sealed = AesGcm::seal(pt, key, nonce);
        NOVA_CHECK_EQ(sealed.size(), pt.size() + 16u);
        NOVA_CHECK_STR_EQ(AesGcm::open(sealed, key, nonce), pt);
        NOVA_CHECK_THROWS(AesGcm::open("short", key, nonce));

        // 16-byte nonce (GHASH wala J0 path)
        const std::string nonce16 = Hex::decode("000102030405060708090a0b0c0d0e0f");
        const auto r2 = AesGcm::encrypt(pt, key, nonce16, "aad");
        NOVA_CHECK_STR_EQ(Hex::encode(r2.ciphertext.data(), r2.ciphertext.size()),
                          "0f09cc1a56c43d47ef93bf0575d044da279302d247ecf337214d39f5e19fecab0d0ca8");
        NOVA_CHECK_STR_EQ(Hex::encode(r2.tag.data(), r2.tag.size()),
                          "649798ebeeedb01d0d444e6c1378322a");
        NOVA_CHECK_STR_EQ(AesGcm::decrypt(r2.ciphertext, r2.tag, key, nonce16, "aad"), pt);

        // khaali plaintext
        const auto empty = AesGcm::encrypt("", key, nonce);
        NOVA_CHECK_STR_EQ(empty.ciphertext, "");
        NOVA_CHECK_STR_EQ(AesGcm::decrypt("", empty.tag, key, nonce), "");
    }

    // ---- khaali / galat nonce ----
    NOVA_CHECK_THROWS(AesGcm::encrypt("x", std::string(32, 'k'), ""));
    NOVA_CHECK_THROWS(AesGcm::decrypt("x", "1234567890123456", std::string(32, 'k'), ""));

NOVA_TEST_END()
