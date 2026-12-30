#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Aes — AES block cipher (FIPS 197): 128 / 192 / 256-bit key
//
//  Usage (ek block):
//      nova::Aes aes(key);                 // key 16 / 24 / 32 bytes
//      std::uint8_t in[16], out[16];
//      aes.encryptBlock(in, out);
//      aes.decryptBlock(out, in);
//
//  Sirf ek block 16 byte ka hota hai. Lamba data ke liye niche wali
//  modes use karo: AesCbc (padding ke saath), AesCtr (stream),
//  AesGcm (authenticated encryption — sabse safe).
// ============================================================
class Aes {
public:
    static constexpr std::size_t blockSize = 16;

    explicit Aes(std::string_view key);    // 16 / 24 / 32 bytes warna CryptoError

    void encryptBlock(const std::uint8_t in[blockSize], std::uint8_t out[blockSize]) const;
    void decryptBlock(const std::uint8_t in[blockSize], std::uint8_t out[blockSize]) const;

    std::size_t keySize() const;           // 16 / 24 / 32
    int rounds() const;                    // 10 / 12 / 14

private:
    std::uint32_t roundKeys_[60];          // 4 * (rounds + 1) words
    int rounds_;
};

// ============================================================
//  nova::AesCbc — AES in CBC mode (PKCS#7 padding)
//
//  Usage:
//      std::string key = nova::Random::secureBytes(32);  // 32-byte key (AES-256)
//      std::string iv  = nova::Random::secureBytes(16);  // 16-byte IV (har message ka naya)
//
//      std::string ct = nova::AesCbc::encrypt("secret text", key, iv);
//      std::string pt = nova::AesCbc::decrypt(ct, key, iv);   // "secret text"
//
//  encrypt() hamesha PKCS#7 padding lagata hai (plaintext 16 ka multiple ho
//  to bhi ek poora block). decrypt() padding check karta hai — galat key /
//  galat IV / bina padding wala data -> CryptoError.
//
//  Note: plain CBC authenticated nahi hai (malleable + padding oracle).
//  Server code me AesGcm (AEAD) use karo; CBC zaroori ho to seal()/open().
// ============================================================
class AesCbc {
public:
    static std::string encrypt(std::string_view plaintext, std::string_view key, std::string_view iv,
                               bool padding = true);
    static std::string decrypt(std::string_view ciphertext, std::string_view key, std::string_view iv);

    // ---- authenticated CBC (encrypt-then-MAC, HMAC-SHA256) ----
    // Plain CBC malleable hai aur padding error ek oracle hai. Naya code
    // AesGcm use kare; jo CBC hi chahiye wo seal()/open() use kare:
    //   sealed = iv(16) || ciphertext || HMAC-SHA256(iv || ciphertext)
    static std::string seal(std::string_view plaintext, std::string_view key, std::string_view iv);
    static std::string open(std::string_view sealed, std::string_view key);
};

// ============================================================
//  nova::AesCtr — AES in CTR mode (stream cipher, no padding)
//
//  Usage:
//      std::string nonce = nova::Random::secureBytes(16);   // 16-byte initial counter block
//      std::string ct = nova::AesCtr::encrypt("secret text", key, nonce);
//      std::string pt = nova::AesCtr::decrypt(ct, key, nonce);   // wahi function
//
//  ciphertext plaintext jitna hi lamba hota hai (no padding). Encrypt aur
//  decrypt ek hi function hai. nonce kabhi dobara use mat karo.
// ============================================================
class AesCtr {
public:
    static std::string encrypt(std::string_view plaintext, std::string_view key,
                               std::string_view nonce);
    static std::string decrypt(std::string_view ciphertext, std::string_view key,
                               std::string_view nonce);
};

// ============================================================
//  nova::AesGcm — AES in GCM mode (AEAD: encryption + integrity)
//
//  Usage:
//      std::string key   = nova::Random::secureBytes(32);
//      std::string nonce = nova::Random::secureBytes(12);   // 12-byte nonce (standard)
//
//      auto r = nova::AesGcm::encrypt("secret text", key, nonce, "aad");
//      r.ciphertext;   // plaintext jitna hi lamba
//      r.tag;          // 16-byte auth tag
//
//      std::string pt = nova::AesGcm::decrypt(r.ciphertext, r.tag, key, nonce, "aad");
//      // tag / aad / ciphertext me ek bit bhi badla -> CryptoError
//
//      // ek string me ciphertext + tag (seal / open shortcut)
//      std::string sealed = nova::AesGcm::seal("secret text", key, nonce);
//      std::string opened = nova::AesGcm::open(sealed, key, nonce);
//
//  nonce 12 byte se lamba/chhota bhi chalega (GCM spec jaisa J0 banta hai),
//  par 12 byte hi recommend hai — aur kabhi repeat mat karna.
// ============================================================
class AesGcm {
public:
    static constexpr std::size_t tagSize = 16;
    static constexpr std::size_t defaultNonceSize = 12;

    struct Result {
        std::string ciphertext;
        std::string tag;          // 16 bytes
    };

    static Result encrypt(std::string_view plaintext, std::string_view key, std::string_view nonce,
                          std::string_view aad = std::string_view());

    static std::string decrypt(std::string_view ciphertext, std::string_view tag,
                               std::string_view key, std::string_view nonce,
                               std::string_view aad = std::string_view());

    // ciphertext + tag ek saath ("seal" -> "open")
    static std::string seal(std::string_view plaintext, std::string_view key, std::string_view nonce,
                            std::string_view aad = std::string_view());
    static std::string open(std::string_view sealed, std::string_view key, std::string_view nonce,
                            std::string_view aad = std::string_view());
};

} // namespace nova
