// ============================================================
//  nova::Crypto — chhota example
//  (hash, HMAC, PBKDF2, bcrypt, Argon2, AES)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_crypto_example
// ============================================================

#include <nova/Crypto.hpp>
#include <nova/Encoding/Hex.hpp>

#include <iostream>

int main()
{
    // ---- hashes ----
    std::cout << "SHA-256(\"hello\") : " << nova::Sha256::hex("hello") << "\n";
    std::cout << "SHA-1(\"abc\")     : " << nova::Sha1::hex("abc") << "\n";
    std::cout << "MD5(\"abc\")       : " << nova::Md5::hex("abc") << "\n";

    // ---- HMAC ----
    std::cout << "HMAC-SHA256      : " << nova::Hmac::sha256Hex("key", "The quick brown fox jumps over the lazy dog") << "\n";

    // ---- PBKDF2 ----
    std::cout << "PBKDF2           : " << nova::Pbkdf2::deriveHex("password", "salt", 1000, 32) << "\n";

    // ---- password hashing ----
    const std::string bcryptHash = nova::Bcrypt::hash("mera-password", 4);   // cost 4 = demo ke liye fast
    std::cout << "bcrypt hash      : " << bcryptHash << "\n";
    std::cout << "bcrypt verify    : " << (nova::Bcrypt::verify("mera-password", bcryptHash) ? "true" : "false") << "\n";

    nova::Argon2::Params small;
    small.memoryKiB = 1024;     // demo ke liye chhota (real me 64 MiB)
    small.iterations = 1;
    const std::string argonHash = nova::Argon2::hash("mera-password", small);
    std::cout << "argon2 hash      : " << argonHash << "\n";
    std::cout << "argon2 verify    : " << (nova::Argon2::verify("mera-password", argonHash) ? "true" : "false") << "\n";

    // ---- AES-GCM ----
    const std::string key = nova::Crypto::randomKey(32);
    const std::string nonce = nova::Crypto::randomKey(12);
    const std::string sealed = nova::AesGcm::seal("secret text", key, nonce);
    std::cout << "AES-GCM sealed   : " << nova::Hex::encode(sealed) << "\n";
    std::cout << "AES-GCM opened   : " << nova::AesGcm::open(sealed, key, nonce) << "\n";

    // ---- AES-CBC ----
    const std::string iv = nova::Crypto::randomKey(16);
    const std::string ct = nova::AesCbc::encrypt("secret text", key, iv);
    std::cout << "AES-CBC decrypt  : " << nova::AesCbc::decrypt(ct, key, iv) << "\n";

    // ---- AES-CTR ----
    const std::string nonce16 = nova::Crypto::randomKey(16);
    const std::string ctr = nova::AesCtr::encrypt("secret text", key, nonce16);
    std::cout << "AES-CTR decrypt  : " << nova::AesCtr::decrypt(ctr, key, nonce16) << "\n";

    // ---- Password facade ----
    const std::string hash = nova::Password::hash("mera-password", 4);
    std::cout << "Password verify  : " << (nova::Password::verify("mera-password", hash) ? "true" : "false") << "\n";

    // ---- helpers ----
    std::cout << "constantTimeEquals: " << (nova::Crypto::constantTimeEquals("abc", "abc") ? "true" : "false") << "\n";
    std::cout << "randomHex(8)     : " << nova::Crypto::randomHex(8) << "\n";
    return 0;
}
