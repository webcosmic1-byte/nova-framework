// ============================================================
//  nova::Cookie — implementation
// ============================================================

#include <nova/Http/Cookie.hpp>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace nova {

namespace {

std::string trimCopy(const std::string& text)
{
    std::size_t b = 0;
    std::size_t e = text.size();
    while (b < e && std::isspace(static_cast<unsigned char>(text[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(text[e - 1]))) --e;
    return text.substr(b, e - b);
}

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool isTokenChar(char c)
{
    if (std::isalnum(static_cast<unsigned char>(c))) return true;
    switch (c) {
        case '!': case '#': case '$': case '%': case '&': case '\'': case '*':
        case '+': case '-': case '.': case '^': case '_': case '`': case '|': case '~':
            return true;
        default:
            return false;
    }
}

// unix epoch seconds -> "Thu, 01 Jan 1970 00:00:00 GMT" (RFC 7231 IMF-fixdate)
std::string formatEpoch(std::int64_t epochSeconds)
{
    static const char* days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    std::time_t t = static_cast<std::time_t>(epochSeconds);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s, %02d %s %04d %02d:%02d:%02d GMT",
                  days[tm.tm_wday % 7], tm.tm_mday, months[tm.tm_mon % 12],
                  tm.tm_year + 1900, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buf);
}

std::int64_t epochFromUtc(std::tm& tm)
{
#if defined(_WIN32)
    return static_cast<std::int64_t>(_mkgmtime(&tm));
#else
    return static_cast<std::int64_t>(timegm(&tm));
#endif
}

// RFC 7231 IMF-fixdate -> epoch seconds. "Thu, 01 Jan 1970 00:00:00 GMT"
// bhi ek valid date hai (0 seconds) -> isliye bool se "parse hua ya nahi" batao,
// 0 ko failure mat maano.
bool parseCookieDate(const std::string& text, std::int64_t& out)
{
    static const char* months[] = {"jan", "feb", "mar", "apr", "may", "jun",
                                   "jul", "aug", "sep", "oct", "nov", "dec"};
    const std::string t = trimCopy(text);
    // weekday part hata do
    std::string rest = t;
    const std::size_t comma = rest.find(',');
    if (comma != std::string::npos) rest = trimCopy(rest.substr(comma + 1));

    int day = 0;
    char month[16] = {0};
    int year = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    if (std::sscanf(rest.c_str(), "%d %15s %d %d:%d:%d", &day, month, &year, &hour, &minute, &second) < 6) {
        return false;
    }
    const std::string monthText = lowerCopy(month);
    int monthIndex = -1;
    for (int i = 0; i < 12; ++i) {
        if (monthText == months[i]) {
            monthIndex = i;
            break;
        }
    }
    if (monthIndex < 0) return false;
    // lower bounds bhi zaroori hain: "-1:00:00" jaisa waqt sscanf %d se nikal aata tha
    // aur timegm use chupchap normalise kar deta tha.
    if (year < 1970 || day < 1 || day > 31) return false;
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 60) return false;

    // mahine ke hisaab se din ki limit: "31 Feb" timegm se 3 March ban jata tha
    static const int kDaysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = kDaysInMonth[monthIndex];
    if (monthIndex == 1) {
        const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        if (leap) maxDay = 29;
    }
    if (day > maxDay) return false;

    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = monthIndex;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min = minute;
    tm.tm_sec = second;
    out = epochFromUtc(tm);
    return true;
}

} // namespace

// ============================================================
//  construction
// ============================================================

Cookie::Cookie() = default;

Cookie::Cookie(const std::string& name, const std::string& value)
    : name_(name), value_(value)
{
}

Cookie Cookie::create(const std::string& name, const std::string& value)
{
    return Cookie(name, value);
}

Cookie Cookie::expired(const std::string& name)
{
    Cookie c(name, "");
    c.setMaxAge(0);
    c.setExpires(0);
    return c;
}

Cookie Cookie::parse(const std::string& header)
{
    Cookie cookie;
    const std::string text = trimCopy(header);
    if (text.empty()) return cookie;

    // first part: name=value
    std::size_t start = 0;
    bool first = true;
    while (start <= text.size()) {
        const std::size_t semi = text.find(';', start);
        const std::string part = trimCopy((semi == std::string::npos)
                                              ? text.substr(start)
                                              : text.substr(start, semi - start));
        if (!part.empty()) {
            if (first) {
                first = false;
                const std::size_t eq = part.find('=');
                if (eq == std::string::npos) {
                    cookie.name_ = trimCopy(part);
                } else {
                    cookie.name_ = trimCopy(part.substr(0, eq));
                    std::string value = trimCopy(part.substr(eq + 1));
                    // "value" -> value
                    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
                        value = value.substr(1, value.size() - 2);
                    }
                    cookie.value_ = value;
                }
            } else {
                const std::size_t eq = part.find('=');
                const std::string key = lowerCopy(trimCopy(eq == std::string::npos ? part : part.substr(0, eq)));
                const std::string val = (eq == std::string::npos) ? "" : trimCopy(part.substr(eq + 1));
                if (key == "path") {
                    cookie.path_ = val;
                    cookie.hasPath_ = true;
                } else if (key == "domain") {
                    cookie.domain_ = val;
                } else if (key == "max-age") {
                    try {
                        cookie.maxAge_ = std::stoi(val);
                        cookie.hasMaxAge_ = true;
                        // Max-Age relative hai -> ginne ka base yahi parse waqt
                        cookie.created_ = static_cast<std::int64_t>(std::time(nullptr));
                    } catch (...) {
                        // ignore a bad Max-Age
                    }
                } else if (key == "expires") {
                    std::int64_t when = 0;
                    // epoch 0 ("Thu, 01 Jan 1970 00:00:00 GMT") bhi valid date hai
                    if (parseCookieDate(val, when)) {
                        cookie.expires_ = when;
                        cookie.hasExpires_ = true;
                    }
                } else if (key == "secure") {
                    cookie.secure_ = true;
                } else if (key == "httponly") {
                    cookie.httpOnly_ = true;
                } else if (key == "samesite") {
                    cookie.sameSite_ = sameSiteFromString(val);
                    cookie.hasSameSite_ = true;
                }
            }
        }
        if (semi == std::string::npos) break;
        start = semi + 1;
    }
    return cookie;
}

std::vector<Cookie> Cookie::parseAll(const std::string& header)
{
    std::vector<Cookie> out;
    const std::string text = trimCopy(header);
    if (text.empty()) return out;

    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t semi = text.find(';', start);
        const std::string part = trimCopy((semi == std::string::npos)
                                              ? text.substr(start)
                                              : text.substr(start, semi - start));
        if (!part.empty()) {
            const std::size_t eq = part.find('=');
            Cookie cookie;
            if (eq == std::string::npos) {
                cookie.name_ = part;
            } else {
                cookie.name_ = trimCopy(part.substr(0, eq));
                std::string value = trimCopy(part.substr(eq + 1));
                if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
                    value = value.substr(1, value.size() - 2);
                }
                cookie.value_ = value;
            }
            if (!cookie.name_.empty()) out.push_back(cookie);
        }
        if (semi == std::string::npos) break;
        start = semi + 1;
    }
    return out;
}

// ============================================================
//  static helpers
// ============================================================

bool Cookie::isValidName(const std::string& name)
{
    if (name.empty()) return false;
    for (char c : name) {
        if (!isTokenChar(c)) return false;
    }
    return true;
}

std::string Cookie::sameSiteToString(SameSite sameSite)
{
    switch (sameSite) {
        case SameSite::None: return "None";
        case SameSite::Strict: return "Strict";
        case SameSite::Lax: break;
    }
    return "Lax";
}

SameSite Cookie::sameSiteFromString(const std::string& text)
{
    const std::string t = lowerCopy(trimCopy(text));
    if (t == "none") return SameSite::None;
    if (t == "strict") return SameSite::Strict;
    return SameSite::Lax;
}

std::string Cookie::formatDate(std::int64_t epochSeconds)
{
    return formatEpoch(epochSeconds);
}

std::int64_t Cookie::parseDate(const std::string& text)
{
    // "Thu, 01 Jan 1970 00:00:00 GMT" (RFC 7231) — weekday optional
    std::int64_t when = 0;
    return parseCookieDate(text, when) ? when : 0;
}

// ============================================================
//  name / value
// ============================================================

const std::string& Cookie::name() const
{
    return name_;
}

Cookie& Cookie::setName(const std::string& name)
{
    name_ = name;
    return *this;
}

const std::string& Cookie::value() const
{
    return value_;
}

Cookie& Cookie::setValue(const std::string& value)
{
    value_ = value;
    return *this;
}

bool Cookie::isEmpty() const
{
    return name_.empty();
}

bool Cookie::isValid() const
{
    if (!isValidName(name_)) return false;
    for (char c : value_) {
        if (c == ';' || c == '\r' || c == '\n' || c == '\0') return false;
    }
    return true;
}

// ============================================================
//  attributes
// ============================================================

const std::string& Cookie::domain() const
{
    return domain_;
}

Cookie& Cookie::setDomain(const std::string& domain)
{
    domain_ = domain;
    return *this;
}

Cookie& Cookie::clearDomain()
{
    domain_.clear();
    return *this;
}

bool Cookie::hasDomain() const
{
    return !domain_.empty();
}

const std::string& Cookie::path() const
{
    return path_;
}

Cookie& Cookie::setPath(const std::string& path)
{
    path_ = path;
    hasPath_ = !path.empty();
    return *this;
}

Cookie& Cookie::clearPath()
{
    path_.clear();
    hasPath_ = false;
    return *this;
}

bool Cookie::hasPath() const
{
    return hasPath_;
}

Cookie& Cookie::setMaxAge(int seconds)
{
    maxAge_ = seconds;
    hasMaxAge_ = true;
    created_ = static_cast<std::int64_t>(std::time(nullptr));
    return *this;
}

int Cookie::maxAge() const
{
    return maxAge_;
}

bool Cookie::hasMaxAge() const
{
    return hasMaxAge_;
}

Cookie& Cookie::clearMaxAge()
{
    maxAge_ = 0;
    hasMaxAge_ = false;
    return *this;
}

Cookie& Cookie::expireNow()
{
    maxAge_ = 0;
    hasMaxAge_ = true;
    created_ = static_cast<std::int64_t>(std::time(nullptr));
    return *this;
}

Cookie& Cookie::setExpires(std::int64_t epochSeconds)
{
    expires_ = epochSeconds;
    hasExpires_ = true;
    return *this;
}

std::int64_t Cookie::expires() const
{
    return expires_;
}

bool Cookie::hasExpires() const
{
    return hasExpires_;
}

Cookie& Cookie::clearExpires()
{
    expires_ = 0;
    hasExpires_ = false;
    return *this;
}

Cookie& Cookie::setSecure(bool on)
{
    secure_ = on;
    return *this;
}

bool Cookie::isSecure() const
{
    return secure_;
}

Cookie& Cookie::setHttpOnly(bool on)
{
    httpOnly_ = on;
    return *this;
}

bool Cookie::isHttpOnly() const
{
    return httpOnly_;
}

Cookie& Cookie::setSameSite(SameSite sameSite)
{
    sameSite_ = sameSite;
    hasSameSite_ = true;
    return *this;
}

SameSite Cookie::sameSite() const
{
    return sameSite_;
}

bool Cookie::hasSameSite() const
{
    return hasSameSite_;
}

Cookie& Cookie::clearSameSite()
{
    hasSameSite_ = false;
    return *this;
}

// ============================================================
//  state
// ============================================================

bool Cookie::isExpired(std::int64_t now) const
{
    const std::int64_t current = (now == 0) ? static_cast<std::int64_t>(std::time(nullptr)) : now;
    if (hasMaxAge_) {
        // Max-Age relative hota hai: cookie bani us waqt + maxAge_ ke baad hi expired.
        // Pehle sirf maxAge_ <= 0 dekha jata tha (koi creation time hi nahi tha),
        // isliye Max-Age=3600 wali cookie hamesha "zinda" dikhti thi.
        if (maxAge_ <= 0) return true;
        const std::int64_t base = created_ > 0 ? created_ : current;
        return current >= base + static_cast<std::int64_t>(maxAge_);
    }
    if (hasExpires_) return expires_ <= current;
    return false;
}

std::int64_t Cookie::createdAt() const
{
    return created_;
}

bool Cookie::isSession() const
{
    return !hasMaxAge_ && !hasExpires_;
}

bool Cookie::isPersistent() const
{
    return !isSession();
}

// ============================================================
//  serialisation
// ============================================================

// Cookie name/value/attribute me CR/LF/semicolon injection se bachao (Set-Cookie splitting)
namespace {
std::string cleanCookiePart(const std::string& text, bool stripSemicolon)
{
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (uc == '\r' || uc == '\n' || uc == 0) continue;
        if (stripSemicolon && c == ';') continue;
        out += c;
    }
    return out;
}
} // namespace

std::string Cookie::toPair() const
{
    return cleanCookiePart(name_, true) + "=" + cleanCookiePart(value_, true);
}

std::string Cookie::toString() const
{
    std::string out = toPair();
    if (!domain_.empty()) out += "; Domain=" + cleanCookiePart(domain_, true);
    if (hasPath_ && !path_.empty()) out += "; Path=" + cleanCookiePart(path_, true);
    if (hasExpires_) out += "; Expires=" + formatEpoch(expires_);
    if (hasMaxAge_) out += "; Max-Age=" + std::to_string(maxAge_);
    if (secure_) out += "; Secure";
    if (httpOnly_) out += "; HttpOnly";
    if (hasSameSite_) out += "; SameSite=" + sameSiteToString(sameSite_);
    return out;
}

std::string Cookie::toHeaderValue() const
{
    return toString();
}

std::string Cookie::toSetCookieHeader() const
{
    return toString();
}

// ============================================================
//  comparison
// ============================================================

bool Cookie::operator==(const Cookie& other) const
{
    return name_ == other.name_ && value_ == other.value_
        && domain_ == other.domain_ && path_ == other.path_ && hasPath_ == other.hasPath_
        && hasMaxAge_ == other.hasMaxAge_ && maxAge_ == other.maxAge_
        && hasExpires_ == other.hasExpires_ && expires_ == other.expires_
        && secure_ == other.secure_ && httpOnly_ == other.httpOnly_
        && hasSameSite_ == other.hasSameSite_ && sameSite_ == other.sameSite_;
}

bool Cookie::operator!=(const Cookie& other) const
{
    return !(*this == other);
}

} // namespace nova
