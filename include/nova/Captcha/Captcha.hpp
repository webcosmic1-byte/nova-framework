#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace nova {

class Random;

// ============================================================
//  nova::Captcha — store-free captcha (token me hi answer ka hash + expiry)
//
//  Usage:
//      nova::Captcha::Challenge c =
//          nova::Captcha::generateArithmetic(secret, 300);
//
//      c.id;          // public challenge id ("3f9a1c2b")
//      c.question;    // "What is 7 + 5?"
//      c.token;       // "<hex payload>.<hmac sha256>" — client ko bhejo
//      c.expiresAt;   // epoch seconds
//
//      // user ka answer verify:
//      nova::Captcha::verify("12", c.token, secret, 300);   // true
//
//  Server par kuch store nahi karna padta — token me hi answer ka
//  normalized hash, issue time aur expiry hai, aur poora payload
//  nova::Hmac::sha256 se sign hota hai. Token ka koi bhi hissa badla
//  to verify() false dega.
//
//  Answer compare karne se pehle normalize hota hai: trim + lowercase +
//  andar ke space hata dena. Isliye "  Mango " == "mango".
//
//  Secret: server ke paas ek hi secret (e.g. nova::Random::secureBytes(32)
//  ka hex) hona chahiye. Secret badalne par purane token invalid ho jaate hain.
// ============================================================
class Captcha {
public:
    struct Challenge {
        std::string id;          // public id (random, 8 hex char)
        std::string question;    // user ko dikhane wala sawaal
        std::string token;       // signed token — verify() me isi ko bhejna hai
        std::string answer;      // debugging/test ke liye; client ko MAT bhejo
        std::int64_t issuedAt = 0;
        std::int64_t expiresAt = 0;
    };

    // a + b / a - b / a * b — bada operand chhota (<= maxOperand)
    static Challenge generateArithmetic(const std::string& secret, std::int64_t ttlSeconds = 300,
                                        std::int64_t nowEpoch = 0, Random* rng = nullptr,
                                        int maxOperand = 12);

    // random letters ka "word" (0/O/1/l jaise confusing characters nahi)
    static Challenge generateWord(const std::string& secret, int length = 6,
                                  std::int64_t ttlSeconds = 300, std::int64_t nowEpoch = 0,
                                  Random* rng = nullptr);

    // answer sahi hai, signature sahi hai, aur token purana nahi hua?
    // nowEpoch = 0 -> current time (clock). maxAgeSeconds <= 0 -> sirf expiry check.
    static bool verify(std::string_view answer, std::string_view token, const std::string& secret,
                       std::int64_t maxAgeSeconds = 300, std::int64_t nowEpoch = 0);

    // token ke andar ka payload (debug/test ke liye): "v1:id:issued:expires:hash"
    static std::string decodePayload(std::string_view token, const std::string& secret);
    static std::int64_t expiryOf(std::string_view token, const std::string& secret);   // 0 = galat token

    // "  Mango " -> "mango", " 7  +  5 " -> "7+5"
    static std::string normalizeAnswer(std::string_view answer);
    // normalize + sha256 ka pehle 16 hex char
    static std::string answerHash(std::string_view answer);
};

} // namespace nova
