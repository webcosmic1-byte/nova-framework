#pragma once

// ============================================================
//  <nova/Captcha.hpp> — poora Captcha module ek include me
//
//      #include <nova/Captcha.hpp>
//
//      const std::string secret = "server-ka-secret";
//      auto c = nova::Captcha::generateArithmetic(secret, 300);
//      c.question;      // "What is 7 + 5?"
//      c.token;         // client ko bhejo
//
//      nova::Captcha::verify("12", c.token, secret, 300);   // true
//
//  Store-free: answer ka hash aur expiry token ke andar hi hain, aur
//  poora token HMAC-SHA256 se sign hai.
// ============================================================

// API me nova::Random* aata hai, isliye wo bhi saath me
#include <nova/Random.hpp>

#include <nova/Captcha/Captcha.hpp>
