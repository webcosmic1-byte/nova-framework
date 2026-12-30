#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace nova {
namespace Storage {

// ============================================================
//  nova::Storage::SignedUrl — HMAC-SHA256 wale signed URLs
//
//  Usage:
//      std::string url = SignedUrl::build("https://cdn.example.com",
//                                         "docs/a.pdf", 1893456000, "secret");
//      // https://cdn.example.com/docs/a.pdf?expires=1893456000&signature=ab12...
//
//      auto v = SignedUrl::verify(url, "secret");   // v.ok / v.reason
//      if (!v.ok) { /* "expired" / "bad signature" ... */ }
//
//  Signature = hex(HMAC-SHA256(secret, key + "\n" + expiresAt))
//  Compare constant-time hota hai (Hmac::equals) — timing leak nahi.
// ============================================================
class SignedUrl {
public:
    // verify() ka result — bool + wajah
    struct Verification {
        bool ok = false;
        std::string reason;          // "ok" / "expired" / "bad signature" / ...
    };

    // ---- sign ----
    static std::string signature(const std::string& key, std::int64_t expiresAt,
                                 const std::string& secret);
    static std::string queryString(const std::string& key, std::int64_t expiresAt,
                                   const std::string& secret);
    static std::string build(const std::string& baseUrl, const std::string& key,
                             std::int64_t expiresAt, const std::string& secret);

    // ---- verify ----
    static Verification verify(const std::string& url, const std::string& secret,
                               std::int64_t now = 0);
    static Verification verifyParams(const std::string& key, const std::string& expires,
                                     const std::string& signature, const std::string& secret,
                                     std::int64_t now = 0);
    static bool isExpired(std::int64_t expiresAt, std::int64_t now = 0);

    // ---- url / query helpers ----
    static std::map<std::string, std::string> parseQuery(const std::string& query);
    static std::string keyFromUrl(const std::string& url);
    static std::string encodeComponent(const std::string& text, bool encodeSlash = true);
    static std::string decodeComponent(const std::string& text);
    static std::int64_t now();

    // query param ke naam (ek jagah)
    static const char* expiresParam() { return "expires"; }
    static const char* signatureParam() { return "signature"; }
};

} // namespace Storage
} // namespace nova
