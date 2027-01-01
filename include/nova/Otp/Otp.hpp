#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::Otp — phone/email OTP ka chhota engine
//
//  OTP ka code numeric hota hai; use server par plain store nahi karte —
//  HMAC-SHA256(secret, code) ka hash token me jaata hai, aur token
//  HMAC se signed hota hai (code hash + expiry + attempts sab token ke
//  andar, isliye stateless hai — DB sirf token rakhe).
//
//  Usage:
//      nova::OtpConfig cfg;
//      cfg.secret = "otp-secret";        // .env se aaye
//      cfg.digits = 6;
//      cfg.ttlSeconds = 300;
//      cfg.maxAttempts = 5;
//      nova::Otp otp(cfg);
//
//      nova::Otp::Issued issued = otp.issueNew(now);
//      // SMS/email se issued.code bhejo, issued.token client ko do (ya apne DB me)
//
//      nova::OtpVerifyResult r = otp.verify(issued.token, userCode, now);
//      if (r.ok) { /* login kar do */ }
//      else if (r.reason == "mismatch") { /* r.token naya token hai, use save karo */ }
//
//  Token format: base64url(payloadJson) "." hex(HMAC-SHA256(secret, payloadJson))
//  payloadJson: {"c":"<codeHash>","i":<issuedAt>,"e":<expiresAt>,"a":<attempts>}
//
//  Resend throttle bhi isi class me hai (per key = phone/email):
//      if (otp.canResend("+9198...", now)) { otp.markSent("+9198...", now); ... }
// ============================================================

// galat config (khaali secret, digits range se bahar, ttl <= 0...)
class OtpError : public std::runtime_error {
public:
    explicit OtpError(const std::string& what) : std::runtime_error(what) {}
};

struct OtpConfig {
    std::string secret;                  // HMAC secret (khaali -> OtpError)
    int digits = 6;                      // 4..10
    int ttlSeconds = 300;                // code kitni der zinda
    int maxAttempts = 5;                 // galat code kitni baar chala
    int resendCooldownSeconds = 30;      // do SMS ke beech kam se kam itne second
};

// token ke andar ka data (signature verify hone ke baad hi milta hai)
struct OtpToken {
    std::string codeHash;                // hex(HMAC-SHA256(secret, code))
    std::int64_t issuedAt = 0;
    std::int64_t expiresAt = 0;
    int attempts = 0;                    // ab tak kitni galat koshish

    bool expired(std::int64_t now) const { return now >= expiresAt; }
    std::int64_t secondsLeft(std::int64_t now) const { return now >= expiresAt ? 0 : expiresAt - now; }
};

// verify() ka natija
struct OtpVerifyResult {
    bool ok = false;
    std::string reason;                  // "" | "invalid_token" | "expired" | "too_many_attempts" | "mismatch"
    int attemptsLeft = 0;
    // mismatch par ye naya token hai (attempts +1). Caller ise save kare,
    // warna attempt limit kabhi lagoo nahi hogi.
    std::string token;
};

class Otp {
public:
    // ek hi shot me code + token
    struct Issued {
        std::string code;                // user ko bhejne wala code
        std::string token;               // signed token (DB me rakho)
        std::int64_t expiresAt = 0;
    };

    explicit Otp(const OtpConfig& config);

    const OtpConfig& config() const { return config_; }

    // ---- code ----
    // CSPRNG se numeric code (leading zero allowed: "007123" bhi valid)
    std::string generateCode() const;
    // code ka hash (token me yahi jaata hai)
    std::string hashCode(const std::string& code) const;
    static std::string hashCode(const std::string& secret, const std::string& code);

    // ---- token ----
    // diye hue code ka signed token banao
    std::string issue(const std::string& code, std::int64_t now) const;
    // naya code generate karo + token
    Issued issueNew(std::int64_t now) const;

    // signature + payload parse (expiry/attempts nahi dekhta)
    bool parse(const std::string& token, OtpToken& out) const;
    std::int64_t expiresAt(const std::string& token) const;   // -1 = token galat
    int attemptsLeft(const std::string& token) const;         // -1 = token galat

    // ---- verify ----
    // ok=true -> code sahi tha.
    // reason: "" | "invalid_token" | "expired" | "too_many_attempts" | "mismatch"
    OtpVerifyResult verify(const std::string& token, const std::string& code,
                           std::int64_t now) const;

    // ---- resend throttle (key = phone / email) ----
    bool canResend(const std::string& key, std::int64_t now) const;
    int resendWait(const std::string& key, std::int64_t now) const;   // 0 = abhi allowed
    void markSent(const std::string& key, std::int64_t now);
    void clearThrottle(const std::string& key);
    void clearAllThrottles();

private:
    std::string sign(const std::string& payloadText) const;

    OtpConfig config_;
    mutable std::mutex throttleMutex_;
    std::map<std::string, std::int64_t> lastSent_;      // key -> epoch seconds
};

} // namespace nova
