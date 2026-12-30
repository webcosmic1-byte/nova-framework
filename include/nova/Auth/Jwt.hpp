#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Jwt — JSON Web Token (HS256)
//
//  Usage:
//      // banane ke liye
//      nova::Json claims = nova::Json::object();
//      claims["sub"] = nova::Json("user-42");
//      claims["role"] = nova::Json("admin");
//      std::string token = nova::Jwt::create(claims, "secret", 3600);   // 1 ghante
//
//      // check karne ke liye
//      nova::Json payload = nova::Jwt::verify(token, "secret");   // galat -> JwtError
//      payload["sub"].asString();   // "user-42"
//
//      // bina verify (sirf padhne ke liye, kabhi bharosa mat karo)
//      nova::Json data = nova::Jwt::decode(token);
//
//      // silent check
//      nova::Json payload;
//      std::string error;
//      if (!nova::Jwt::tryVerify(token, "secret", payload, &error)) { ... }
//
//  Secret khaali nahi ho sakta: sign/verify dono JwtError throw karte hain
//  (khaali secret = koi bhi token bana sakta hai). Lamba random secret use karo.
//
//  Sirf HS256 (HMAC-SHA256) support hai. "alg":"none" ya koi aur alg wala
//  token reject hota hai. exp / nbf check hota hai (leewaySeconds ke saath).
// ============================================================

class JwtError : public std::runtime_error {
public:
    explicit JwtError(const std::string& what) : std::runtime_error(what) {}
};

class Jwt {
public:
    // header = {"alg":"HS256","typ":"JWT"}
    static std::string sign(const Json& payload, const std::string& secret);

    // apna header (alg HS256 hona chahiye, warna verify fail hoga)
    static std::string sign(const Json& payload, const std::string& secret, const Json& header);

    // claims + iat + exp (+ nbf) daal kar token banao
    static std::string create(const Json& claims, const std::string& secret,
                              int expiresInSeconds = 3600, int notBeforeSeconds = 0);

    // signature + exp + nbf check; payload (claims) wapas
    static Json verify(const std::string& token, const std::string& secret, int leewaySeconds = 0);

    // verify, par throw nahi — false + error text
    static bool tryVerify(const std::string& token, const std::string& secret, Json& payload,
                          std::string* error = nullptr, int leewaySeconds = 0);

    // bina signature check (sirf padhne ke liye)
    static Json decode(const std::string& token);
    static Json decodeHeader(const std::string& token);

    // verify karke naya iat/exp wala token banao
    static std::string refresh(const std::string& token, const std::string& secret,
                               int expiresInSeconds = 3600);
};

} // namespace nova
