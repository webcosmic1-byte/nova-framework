#pragma once

// ============================================================
//  <nova/Auth.hpp> — Auth module (abhi: JWT)
//
//      #include <nova/Auth.hpp>
//      std::string token = nova::Jwt::create(claims, "secret", 3600);
//      nova::Json payload = nova::Jwt::verify(token, "secret");
// ============================================================

#include <nova/Auth/Jwt.hpp>
