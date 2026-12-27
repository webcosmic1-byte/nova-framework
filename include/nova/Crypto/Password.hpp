#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Password — password hash ka ek hi darwaza
//
//  Usage:
//      std::string hash = nova::Password::hash("mera-password");   // bcrypt, cost 10
//      nova::Password::verify("mera-password", hash);              // true
//      nova::Password::verify("galat", hash);                      // false
//      nova::Password::needsRehash(hash);                          // false (cost 10 hai)
//
//  verify() hash text dekh kar khud pata karta hai:
//      "$2b$..." / "$2a$..." / "$2y$..."  -> Bcrypt
//      "$argon2id$..." / "$argon2i$..."   -> Argon2
//  Kuch aur / galat text -> false (throw nahi).
//
//  Kabhi plain password store mat karo — sirf ye hash. Login ke waqt
//  verify() chalao.
// ============================================================
class Password {
public:
    static std::string hash(std::string_view password, int bcryptCost = 10);
    static bool verify(std::string_view password, std::string_view hash);
    static bool needsRehash(std::string_view hash, int bcryptCost = 10);
};

} // namespace nova
