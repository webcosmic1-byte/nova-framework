#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Bcrypt — bcrypt password hashing ($2b$)
//
//  Usage:
//      std::string hash = nova::Bcrypt::hash("mera-password");     // cost 10
//          // "$2b$10$N9qo8uLOickgx2ZMRZoMyeIjZAgcfl7p92ldGxad68LJZdL17lhWy"
//
//      nova::Bcrypt::verify("mera-password", hash);   // true
//      nova::Bcrypt::verify("galat", hash);           // false
//
//      nova::Bcrypt::hash("mera-password", 12);       // cost 12 (zyada slow, zyada safe)
//      nova::Bcrypt::isHash(hash);                    // true
//      nova::Bcrypt::costOf(hash);                    // 10
//
//  cost 4..31 (2^cost rounds). 10-12 practical hai. Cost badhane par hash
//  time 2x hota hai. Salt (16 random bytes) har baar naya banta hai —
//  same password ka hash har baar alag hoga.
//
//  Password ke 72 byte se aage ka hissa bcrypt ignore karta hai (bcrypt
//  ka design). Ye 22-char salt + 31-char hash $2b$<cost>$... me aata hai.
// ============================================================
class Bcrypt {
public:
    static constexpr int minCost = 4;
    static constexpr int maxCost = 31;
    static constexpr int defaultCost = 10;

    static std::string hash(std::string_view password, int cost = defaultCost);

    // hash text galat ho to bhi false (throw nahi karta)
    static bool verify(std::string_view password, std::string_view hash);

    static bool isHash(std::string_view text);
    static int costOf(std::string_view hash);   // -1 = valid hash nahi
};

} // namespace nova
