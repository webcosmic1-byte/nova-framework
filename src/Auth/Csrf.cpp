#include <nova/Auth/Csrf.hpp>

#include <nova/Auth/ApiKey.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Uuid.hpp>

namespace nova {

Csrf::Csrf(SessionStore& store, const std::string& fieldName, const std::string& headerName)
    : store_(store), field_(fieldName), header_(headerName), cookieName_(store.cookieName())
{
}

Csrf& Csrf::setFieldName(const std::string& name)
{
    if (!name.empty()) {
        field_ = name;
    }
    return *this;
}

Csrf& Csrf::setHeaderName(const std::string& name)
{
    if (!name.empty()) {
        header_ = name;
    }
    return *this;
}

Csrf& Csrf::setSessionKey(const std::string& key)
{
    if (!key.empty()) {
        sessionKey_ = key;
    }
    return *this;
}

Csrf& Csrf::setCookieName(const std::string& name)
{
    if (!name.empty()) {
        cookieName_ = name;
    }
    return *this;
}

Csrf& Csrf::setStatus(int status) { status_ = status; return *this; }

Csrf& Csrf::setExceptPaths(const std::vector<std::string>& paths)
{
    except_ = paths;
    return *this;
}

const std::string& Csrf::fieldName() const { return field_; }
const std::string& Csrf::headerName() const { return header_; }

std::string Csrf::generateToken()
{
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

std::string Csrf::token(Session& session)
{
    std::string existing = session.get(sessionKey_);
    if (existing.empty()) {
        existing = generateToken();
        session.set(sessionKey_, existing);
        store_.save(session);
    }
    return existing;
}

std::string Csrf::peek(const Session& session) const { return session.get(sessionKey_); }

Session* Csrf::sessionFromRequest(const Http::Request& req) const
{
    const std::string id = req.cookie(cookieName_);
    if (id.empty()) {
        return nullptr;
    }
    return store_.find(id);
}

std::string Csrf::tokenFor(const Http::Request& req)
{
    Session* session = sessionFromRequest(req);
    if (session == nullptr) {
        return std::string();
    }
    return token(*session);
}

std::string Csrf::tokenFor(Http::Request& req, Http::Response& res)
{
    if (Session* existing = sessionFromRequest(req)) {
        return token(*existing);
    }
    Session& session = store_.create();
    session.touch();
    store_.save(session);
    Cookie cookie(cookieName_, session.id());
    cookie.setPath("/").setHttpOnly(true).setSameSite(SameSite::Lax);
    res.setCookie(cookie);
    return token(session);
}

bool Csrf::verify(Session& session, const std::string& provided) const
{
    const std::string expected = session.get(sessionKey_);
    if (expected.empty() || provided.empty()) {
        return false;
    }
    return ApiKeyAuth::secureEquals(expected, provided);
}

bool Csrf::verifyRequest(const Http::Request& req) const
{
    Session* session = sessionFromRequest(req);
    if (session == nullptr) {
        return false;
    }
    std::string provided = req.header(header_);
    if (provided.empty()) {
        provided = req.formParam(field_);
    }
    return verify(*session, provided);
}

std::string Csrf::csrfField(Session& session)
{
    return "<input type=\"hidden\" name=\"" + field_ + "\" value=\"" + token(session) + "\">";
}

std::string Csrf::csrfFieldFor(const Http::Request& req)
{
    Session* session = sessionFromRequest(req);
    if (session == nullptr) {
        return std::string();
    }
    return csrfField(*session);
}

bool Csrf::isSafeMethod(const std::string& method)
{
    std::string up;
    for (char c : method) {
        up.push_back(static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c));
    }
    return up == "GET" || up == "HEAD" || up == "OPTIONS";
}

RouteMiddleware Csrf::middleware() const
{
    Csrf self = *this;
    return [self](const Http::Request& req, Http::Response& res) {
        if (Csrf::isSafeMethod(req.method())) {
            return true;
        }
        for (const std::string& path : self.except_) {
            if (path.empty()) continue;
            const std::string& p = req.path();
            if (p == path) {
                return true;
            }
            // Prefix match sirf '/' boundary par: "/api/webhook" exempt hai to
            // "/api/webhook-evil" exempt NAHI hona chahiye.
            if (p.size() > path.size() && p.compare(0, path.size(), path) == 0) {
                const char next = path.back() == '/' ? '/' : p[path.size()];
                if (path.back() == '/' || next == '/') {
                    return true;
                }
            }
        }
        if (self.verifyRequest(req)) {
            return true;
        }
        res.setStatus(self.status_);
        Json body = Json::object();
        body["success"] = false;
        body["message"] = "CSRF token mismatch";
        res.setJson(body);
        return false;
    };
}

} // namespace nova
