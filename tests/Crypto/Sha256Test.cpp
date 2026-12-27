// ============================================================
//  nova::Sha256 / nova::Sha1 / nova::Md5 self-check
// ============================================================

#include <nova/Crypto/Md5.hpp>
#include <nova/Crypto/Sha1.hpp>
#include <nova/Crypto/Sha256.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Sha256 / Sha1 / Md5")

    // ---- SHA-256 (FIPS 180-4 vectors) ----
    NOVA_CHECK_STR_EQ(Sha256::hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    NOVA_CHECK_STR_EQ(Sha256::hex("abc"),
                      "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    NOVA_CHECK_STR_EQ(Sha256::hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
                      "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    NOVA_CHECK_STR_EQ(Sha256::hex(std::string(1000, 'a')),
                      "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");

    // ---- SHA-1 ----
    NOVA_CHECK_STR_EQ(Sha1::hex(""), "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    NOVA_CHECK_STR_EQ(Sha1::hex("abc"), "a9993e364706816aba3e25717850c26c9cd0d89d");
    NOVA_CHECK_STR_EQ(Sha1::hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
                      "84983e441c3bd26ebaae4aa1f95129e5e54670f1");

    // ---- MD5 (RFC 1321 vectors) ----
    NOVA_CHECK_STR_EQ(Md5::hex(""), "d41d8cd98f00b204e9800998ecf8427e");
    NOVA_CHECK_STR_EQ(Md5::hex("abc"), "900150983cd24fb0d6963f7d28e17f72");
    NOVA_CHECK_STR_EQ(Md5::hex("message digest"), "f96b697d7cb7938d525a2f31aaf161d0");
    NOVA_CHECK_STR_EQ(Md5::hex("abcdefghijklmnopqrstuvwxyz"), "c3fcd3d76192e4007dfb496cca67e13b");

    // ---- streaming == one-shot ----
    {
        Sha256 h;
        h.update("abc");
        NOVA_CHECK_STR_EQ(h.hexDigest(), Sha256::hex("abc"));

        Sha256 h2;
        h2.update("a");
        h2.update("b");
        h2.update("c");
        NOVA_CHECK_STR_EQ(h2.hexDigest(), Sha256::hex("abc"));

        // block boundary ke aar-paar (64-byte block)
        const std::string longText(200, 'x');
        Sha256 h3;
        for (int i = 0; i < 20; ++i) h3.update(longText.data() + i * 10, 10);
        NOVA_CHECK_STR_EQ(h3.hexDigest(), Sha256::hex(longText));
    }

    {
        Md5 h;
        h.update("message ");
        h.update("digest");
        NOVA_CHECK_STR_EQ(h.hexDigest(), "f96b697d7cb7938d525a2f31aaf161d0");
    }

    // ---- reset ke baad dobara use ----
    {
        Sha256 h;
        h.update("abc");
        const std::string first = h.hexDigest();
        h.reset();
        h.update("abc");
        NOVA_CHECK_STR_EQ(h.hexDigest(), first);
    }

    // ---- digest bytes ----
    {
        const Sha256::Digest d = Sha256::digestOf("abc");
        NOVA_CHECK_EQ(d.size(), 32u);
        NOVA_CHECK_EQ(d[0], 0xba);
        const Sha1::Digest d1 = Sha1::digestOf("abc");
        NOVA_CHECK_EQ(d1.size(), 20u);
        const Md5::Digest d5 = Md5::digestOf("abc");
        NOVA_CHECK_EQ(d5.size(), 16u);
    }

    // ---- binary data (NUL byte ke saath) ----
    {
        const std::string raw("a\0b", 3);
        NOVA_CHECK_STR_EQ(Sha256::hex(raw), "59b271ae1bbcb1d31d41929817f4b16fb439eb4f31520b5ad1d5ce98920a7138");
    }

NOVA_TEST_END()
