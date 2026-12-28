// ============================================================
//  nova::Jwt — chhota example (token banao, verify karo, refresh karo)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_jwt_example
// ============================================================

#include <nova/Auth.hpp>

#include <iostream>
#include <string>

int main()
{
    const std::string secret = "mera-secret-key";

    // ---- claims ----
    nova::Json claims = nova::Json::object();
    claims["sub"] = nova::Json("user-42");
    claims["role"] = nova::Json("admin");

    // ---- token banao (1 ghante ke liye) ----
    const std::string token = nova::Jwt::create(claims, secret, 3600);
    std::cout << "token   : " << token << "\n";

    // ---- verify ----
    nova::Json payload = nova::Jwt::verify(token, secret);
    std::cout << "sub     : " << payload["sub"].asString() << "\n";
    std::cout << "role    : " << payload["role"].asString() << "\n";
    std::cout << "exp     : " << payload["exp"].toLong() << "\n";

    // ---- galat secret ----
    try {
        nova::Jwt::verify(token, "galat-secret");
    } catch (const nova::JwtError& e) {
        std::cout << "galat   : " << e.what() << "\n";
    }

    // ---- tryVerify ----
    nova::Json out;
    std::string error;
    const bool ok = nova::Jwt::tryVerify(token, secret, out, &error);
    std::cout << "try     : " << (ok ? "ok" : error) << "\n";

    // ---- refresh ----
    const std::string fresh = nova::Jwt::refresh(token, secret, 7200);
    std::cout << "fresh   : " << (fresh != token ? "naya token mila" : "same token") << "\n";

    return 0;
}
