// ============================================================
//  nova::Password — implementation (bcrypt + argon2 auto-detect)
// ============================================================

#include <nova/Crypto/Password.hpp>
#include <nova/Crypto/Argon2.hpp>
#include <nova/Crypto/Bcrypt.hpp>

namespace nova {

std::string Password::hash(std::string_view password, int bcryptCost)
{
    return Bcrypt::hash(password, bcryptCost);
}

bool Password::verify(std::string_view password, std::string_view hash)
{
    if (hash.size() >= 4 && hash[0] == '$' && hash[1] == '2' &&
        (hash[2] == 'b' || hash[2] == 'a' || hash[2] == 'y') && hash[3] == '$') {
        return Bcrypt::verify(password, hash);
    }
    if (hash.rfind("$argon2", 0) == 0) {
        return Argon2::verify(password, hash);
    }
    return false;
}

bool Password::needsRehash(std::string_view hash, int bcryptCost)
{
    if (hash.size() >= 4 && hash[0] == '$' && hash[1] == '2' &&
        (hash[2] == 'b' || hash[2] == 'a' || hash[2] == 'y') && hash[3] == '$') {
        const int cost = Bcrypt::costOf(hash);
        return cost < bcryptCost;
    }
    if (hash.rfind("$argon2", 0) == 0) {
        return false;   // argon2 hash ko hum kabhi purana nahi kehte
    }
    return true;
}

} // namespace nova
