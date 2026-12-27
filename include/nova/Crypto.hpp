#pragma once

// ============================================================
//  <nova/Crypto.hpp> — ek hi include me poora Crypto module
//
//      #include <nova/Crypto.hpp>
//      nova::Sha256::hex("hello");
//      nova::Hmac::sha256Hex(key, body);
//      nova::Password::hash("mera-password");
//      nova::AesGcm::seal(text, key, nonce);
// ============================================================

#include <nova/Crypto/Aes.hpp>
#include <nova/Crypto/Argon2.hpp>
#include <nova/Crypto/Bcrypt.hpp>
#include <nova/Crypto/Crypto.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Crypto/Hmac.hpp>
#include <nova/Crypto/Md5.hpp>
#include <nova/Crypto/Password.hpp>
#include <nova/Crypto/Pbkdf2.hpp>
#include <nova/Crypto/Sha1.hpp>
#include <nova/Crypto/Sha256.hpp>
