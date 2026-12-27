#pragma once

#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::CryptoError — crypto me kuch galat (galat key size, galat
//  padding, GCM tag mismatch, galat bcrypt/argon2 hash text, ...)
// ============================================================
class CryptoError : public std::runtime_error {
public:
    explicit CryptoError(const std::string& what) : std::runtime_error(what) {}
};

} // namespace nova
