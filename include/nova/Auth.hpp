#pragma once

// ============================================================
//  <nova/Auth.hpp> — Auth + Security module
//
//      #include <nova/Auth.hpp>
//
//      // JWT
//      std::string token = nova::Jwt::create(claims, "secret", 3600);
//      nova::Json payload = nova::Jwt::verify(token, "secret");
//
//      // API key middleware
//      nova::ApiKeyAuth keys;
//      keys.addKey("sk-live-abc").addKey("sk-live-xyz");
//      router.use("api_key", keys.middleware());
//
//      // session auth (login/logout/remember me)
//      nova::SessionStore store;
//      nova::SessionAuth auth(store);
//      auth.login(req, res, "user-42");
//
//      // RBAC
//      nova::Rbac rbac;
//      rbac.addRole("admin").grant("admin", "post.delete");
//      rbac.can(nova::RbacUser("42", {"admin"}), "post.delete");
//
//      // CSRF
//      nova::Csrf csrf(store);
//      router.use("csrf", csrf.middleware());
//      res.setBody("<form method='post'>" + csrf.csrfField(session) + "</form>");
//
//      // CORS + security headers + sanitizer
//      nova::Cors cors;
//      cors.allowOrigin("https://app.example.com").allowCredentials(true).maxAge(600);
//      nova::SecurityHeaders headers;
//      nova::HtmlSanitizer sanitizer;
//
//  Docs: docs/auth.md
// ============================================================

#include <nova/Auth/ApiKey.hpp>
#include <nova/Auth/Csrf.hpp>
#include <nova/Auth/Jwt.hpp>
#include <nova/Auth/Rbac.hpp>
#include <nova/Auth/SessionAuth.hpp>
#include <nova/Security/Cors.hpp>
#include <nova/Security/Sanitizer.hpp>
#include <nova/Security/SecurityHeaders.hpp>
