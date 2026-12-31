#include <nova/Auth/SessionAuth.hpp>

#include <chrono>

#include <nova/Auth/ApiKey.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Uuid.hpp>

namespace nova {

namespace {

std::string tokenText()
{
    // do UUID = 64+ hex chars, guess karna namumkin
    Uuid a = Uuid::v4();
    Uuid b = Uuid::v4();
    std::string out = a.toString() + b.toString();
    std::string clean;
    clean.reserve(out.size());
    for (char c : out) {
        if (c != '-') {
            clean.push_back(c);
        }
    }
    return clean;
}

} // namespace

SessionAuth::SessionAuth(SessionStore& store, const std::string& cookieName)
    : store_(store),
      cookieName_(cookieName.empty() ? std::string("session") : cookieName),
      remember_(std::make_shared<RememberState>())
{
}

const std::string& SessionAuth::cookieName() const { return cookieName_; }

SessionAuth& SessionAuth::setCookieName(const std::string& name)
{
    if (!name.empty()) {
        cookieName_ = name;
    }
    return *this;
}

SessionAuth& SessionAuth::setRememberCookieName(const std::string& name)
{
    if (!name.empty()) {
        rememberCookie_ = name;
    }
    return *this;
}

const std::string& SessionAuth::rememberCookieName() const { return rememberCookie_; }

SessionAuth& SessionAuth::setRememberDays(int days)
{
    rememberDays_ = days > 0 ? days : 1;
    return *this;
}

int SessionAuth::rememberDays() const { return rememberDays_; }

SessionAuth& SessionAuth::setSessionKey(const std::string& key)
{
    if (!key.empty()) {
        sessionKey_ = key;
    }
    return *this;
}

const std::string& SessionAuth::sessionKey() const { return sessionKey_; }

SessionAuth& SessionAuth::setSecure(bool on)
{
    secure_ = on;
    return *this;
}

SessionAuth& SessionAuth::setSameSite(SameSite sameSite)
{
    sameSite_ = sameSite;
    return *this;
}

SessionAuth& SessionAuth::setPath(const std::string& path)
{
    if (!path.empty()) {
        path_ = path;
    }
    return *this;
}

std::int64_t SessionAuth::nowSeconds()
{
    return static_cast<std::int64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch())
                    .count());
}

std::string SessionAuth::newToken() { return tokenText(); }

std::string SessionAuth::cookieId(const Http::Request& req) const
{
    return req.cookie(cookieName_);
}

Session* SessionAuth::sessionFor(const Http::Request& req)
{
    const std::string id = cookieId(req);
    if (id.empty()) {
        return nullptr;
    }
    return store_.find(id);
}

const Session* SessionAuth::sessionFor(const Http::Request& req) const
{
    const std::string id = cookieId(req);
    if (id.empty()) {
        return nullptr;
    }
    return store_.find(id);
}

Session& SessionAuth::login(const Http::Request& req, Http::Response& res, const std::string& userId)
{
    Session* existing = sessionFor(req);
    Session* session = existing;
    if (session != nullptr) {
        // session fixation se bacho: login par naya id. regenerate() store ko bhi
        // re-key karta hai aur purana id mita deta hai (purane cookie se session nahi milega).
        // regenerate() ke baad purana Session* invalid ho jata hai (entry hatti hai),
        // isliye naya pointer store se dobara lete hain.
        const std::string newId = session->regenerate();
        Session* fresh = store_.find(newId);
        if (fresh != nullptr) {
            session = fresh;
        } else {
            session = &store_.create();
        }
    } else {
        session = &store_.create();
    }
    session->set(sessionKey_, userId);
    session->touch();
    store_.save(*session);

    Cookie cookie(cookieName_, session->id());
    cookie.setPath(path_).setHttpOnly(true).setSecure(secure_).setSameSite(sameSite_);
    res.setCookie(cookie);
    return *session;
}

bool SessionAuth::logout(const Http::Request& req, Http::Response& res)
{
    const std::string id = cookieId(req);
    bool removed = false;
    if (!id.empty()) {
        removed = store_.destroy(id);
    }
    Cookie gone(cookieName_, "");
    gone.setPath(path_).setHttpOnly(true).setSecure(secure_).setSameSite(sameSite_).expireNow();
    res.setCookie(gone);
    forgetRemember(req, res);
    return removed;
}

bool SessionAuth::check(const Http::Request& req) const
{
    const Session* session = sessionFor(req);
    if (session == nullptr) {
        return false;
    }
    return !session->get(sessionKey_).empty();
}

std::string SessionAuth::userId(const Http::Request& req) const
{
    const Session* session = sessionFor(req);
    if (session == nullptr) {
        return std::string();
    }
    return session->get(sessionKey_);
}

bool SessionAuth::guest(const Http::Request& req) const { return !check(req); }

Session& SessionAuth::session(Http::Request& req)
{
    Session* existing = sessionFor(req);
    if (existing != nullptr) {
        return *existing;
    }
    return store_.create();
}

std::string SessionAuth::remember(const Http::Request& /*req*/, Http::Response& res,
                                  const std::string& userId, int days)
{
    const int span = days > 0 ? days : rememberDays_;
    const std::string token = newToken();
    const std::int64_t expiresAt = nowSeconds() + static_cast<std::int64_t>(span) * 86400;

    {
        std::lock_guard<std::mutex> lock(remember_->mutex);
        remember_->entries[token] = RememberEntry{userId, expiresAt};
    }

    Cookie cookie(rememberCookie_, token + "|" + std::to_string(expiresAt));
    cookie.setPath(path_)
            .setHttpOnly(true)
            .setSecure(secure_)
            .setSameSite(sameSite_)
            .setMaxAge(span * 86400)
            .setExpires(expiresAt);
    res.setCookie(cookie);
    return token;
}

bool SessionAuth::rememberTokenValid(const std::string& token, std::int64_t now) const
{
    return !userIdForToken(token, now).empty();
}

std::string SessionAuth::userIdForToken(const std::string& token, std::int64_t now) const
{
    if (token.empty()) {
        return std::string();
    }
    const std::int64_t at = now > 0 ? now : nowSeconds();
    std::lock_guard<std::mutex> lock(remember_->mutex);
    auto it = remember_->entries.find(token);
    if (it == remember_->entries.end()) {
        return std::string();
    }
    if (it->second.expiresAt <= at) {
        remember_->entries.erase(it);
        return std::string();
    }
    return it->second.userId;
}

std::string SessionAuth::attemptRemember(const Http::Request& req)
{
    const std::string value = req.cookie(rememberCookie_);
    if (value.empty()) {
        return std::string();
    }
    const std::size_t bar = value.find('|');
    const std::string token = bar == std::string::npos ? value : value.substr(0, bar);
    std::int64_t expiry = 0;
    if (bar != std::string::npos) {
        try {
            expiry = std::stoll(value.substr(bar + 1));
        } catch (...) {
            return std::string();
        }
    }
    const std::int64_t now = nowSeconds();
    if (expiry > 0 && expiry <= now) {
        return std::string();
    }
    return userIdForToken(token, now);
}

std::string SessionAuth::attemptRemember(const Http::Request& req, Http::Response& res)
{
    const std::string userId = attemptRemember(req);
    if (!userId.empty() && !check(req)) {
        // session cookie gayab thi — naya session bana kar cookie wapas do
        login(req, res, userId);
    }
    return userId;
}

bool SessionAuth::forgetRemember(const Http::Request& req, Http::Response& res)
{
    const std::string value = req.cookie(rememberCookie_);
    bool removed = false;
    if (!value.empty()) {
        const std::size_t bar = value.find('|');
        const std::string token = bar == std::string::npos ? value : value.substr(0, bar);
        std::lock_guard<std::mutex> lock(remember_->mutex);
        removed = remember_->entries.erase(token) > 0;
    }
    Cookie gone(rememberCookie_, "");
    gone.setPath(path_).setHttpOnly(true).setSecure(secure_).setSameSite(sameSite_).expireNow();
    res.setCookie(gone);
    return removed;
}

RouteMiddleware SessionAuth::requireLogin(const std::string& message) const
{
    SessionAuth self = *this;
    return [self, message](const Http::Request& req, Http::Response& res) {
        if (self.check(req)) {
            return true;
        }
        res.setStatus(401);
        Json body = Json::object();
        body["success"] = false;
        body["message"] = message;
        res.setJson(body);
        return false;
    };
}

} // namespace nova
