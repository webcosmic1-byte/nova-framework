#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Cookie — one HTTP cookie (RFC 6265)
//
//  Usage:
//      nova::Cookie c("session", "abc123");
//      c.setPath("/").setHttpOnly(true).setSameSite(SameSite::Lax);
//      c.toString();   // "session=abc123; Path=/; HttpOnly; SameSite=Lax"
//
//      auto cookies = nova::Cookie::parseAll(request.header("Cookie"));
//      std::string sid = cookies.empty() ? "" : cookies[0].value();
//
//  parse()   -> "name=value; Path=/; HttpOnly"  (ek Set-Cookie header)
//  parseAll()-> "a=1; b=2"                      (ek Cookie header, kai cookies)
// ============================================================

// SameSite attribute (RFC 6265bis)
enum class SameSite {
    None = 0,     // cross-site allowed (Secure ke saath)
    Lax = 1,      // default
    Strict = 2    // sirf same-site
};

class Cookie {
private:
    std::string name_;
    std::string value_;
    std::string domain_;
    std::string path_ = "/";
    bool hasPath_ = false;
    bool hasMaxAge_ = false;
    int maxAge_ = 0;
    // Max-Age relative hota hai — jab cookie bani/parse hui us waqt se ginte hain
    // (unix epoch seconds). 0 = pata nahi (tab "abhi" maan lete hain).
    std::int64_t created_ = 0;
    bool hasExpires_ = false;
    std::int64_t expires_ = 0;        // unix epoch seconds (UTC)
    bool secure_ = false;
    bool httpOnly_ = false;
    SameSite sameSite_ = SameSite::Lax;
    bool hasSameSite_ = false;

public:
    // ---- construction ----
    Cookie();
    Cookie(const std::string& name, const std::string& value);

    static Cookie create(const std::string& name, const std::string& value);
    static Cookie parse(const std::string& header);                 // "name=value; Path=/; HttpOnly"
    static std::vector<Cookie> parseAll(const std::string& header); // "a=1; b=2"
    static Cookie expired(const std::string& name);                 // delete this cookie in the browser

    // ---- static helpers ----
    static bool isValidName(const std::string& name);
    static std::string sameSiteToString(SameSite sameSite);         // "Lax"
    static SameSite sameSiteFromString(const std::string& text);    // "lax" -> Lax
    static std::string formatDate(std::int64_t epochSeconds);       // "Thu, 01 Jan 1970 00:00:00 GMT"
    static std::int64_t parseDate(const std::string& text);         // 0 when it cannot be parsed

    // ---- name / value ----
    const std::string& name() const;
    Cookie& setName(const std::string& name);
    const std::string& value() const;
    Cookie& setValue(const std::string& value);
    bool isEmpty() const;                 // name khali hai
    bool isValid() const;                 // name valid hai aur value me ; / CR / LF nahi

    // ---- attributes ----
    const std::string& domain() const;
    Cookie& setDomain(const std::string& domain);
    Cookie& clearDomain();
    bool hasDomain() const;

    const std::string& path() const;
    Cookie& setPath(const std::string& path);
    Cookie& clearPath();
    bool hasPath() const;

    Cookie& setMaxAge(int seconds);
    int maxAge() const;
    bool hasMaxAge() const;
    Cookie& clearMaxAge();
    Cookie& expireNow();                  // Max-Age=0 (browser turant hata dega)

    Cookie& setExpires(std::int64_t epochSeconds);
    std::int64_t expires() const;
    bool hasExpires() const;
    Cookie& clearExpires();

    Cookie& setSecure(bool on);
    bool isSecure() const;
    Cookie& setHttpOnly(bool on);
    bool isHttpOnly() const;
    Cookie& setSameSite(SameSite sameSite);
    SameSite sameSite() const;
    bool hasSameSite() const;
    Cookie& clearSameSite();

    // ---- state ----
    bool isExpired(std::int64_t now = 0) const;   // now = 0 -> abhi ka time
    std::int64_t createdAt() const;                // Max-Age ginne ka base (0 = set nahi)
    bool isSession() const;                        // koi Expires / Max-Age nahi
    bool isPersistent() const;                     // isSession() ka ulta

    // ---- serialisation ----
    std::string toString() const;          // "name=value; Path=/; HttpOnly; SameSite=Lax"
    std::string toHeaderValue() const;     // same as toString()
    std::string toSetCookieHeader() const; // same as toString()
    std::string toPair() const;            // "name=value"

    // ---- comparison ----
    bool operator==(const Cookie& other) const;
    bool operator!=(const Cookie& other) const;
};

} // namespace nova
