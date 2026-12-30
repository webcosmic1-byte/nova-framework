// ============================================================
//  nova::Api — implementation (JSON responses, validation, resource routes, middleware)
// ============================================================

#include <nova/Api/Api.hpp>

#include <nova/Crypto/Hmac.hpp>

#include <algorithm>
#include <cctype>
#include <regex>

namespace nova {

namespace {
// sirf digits, no sign, no trailing junk
bool parseSizeArg(const std::string& text, std::size_t& out)
{
    if (text.empty() || text.size() > 18) return false;
    std::size_t v = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') return false;
        v = v * 10 + static_cast<std::size_t>(ch - '0');
    }
    out = v;
    return true;
}
} // namespace

namespace Api {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::vector<std::string> splitBy(const std::string& text, char sep)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t pos = text.find(sep, start);
        const std::string part = (pos == std::string::npos) ? text.substr(start)
                                                            : text.substr(start, pos - start);
        if (!part.empty()) out.push_back(part);
        if (pos == std::string::npos) break;
        start = pos + 1;
    }
    return out;
}

bool isEmail(const std::string& text)
{
    // simple, RFC-ish check: local@domain.tld, no spaces
    if (text.empty() || text.size() > 254) return false;
    const std::size_t at = text.find('@');
    if (at == std::string::npos || at == 0 || at + 1 >= text.size()) return false;
    if (text.find('@', at + 1) != std::string::npos) return false;
    for (char c : text) {
        if (std::isspace(static_cast<unsigned char>(c))) return false;
    }
    const std::string domain = text.substr(at + 1);
    const std::size_t dot = domain.rfind('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= domain.size()) return false;
    return true;
}

std::string fieldLabel(const std::string& field)
{
    std::string out = field;
    std::replace(out.begin(), out.end(), '_', ' ');
    return out;
}

} // namespace

// ============================================================
//  JSON response helpers
// ============================================================

Http::Response ok(const Json& data, const std::string& message)
{
    Json body = Json::object();
    body["success"] = true;
    body["message"] = message;
    body["data"] = data;
    return Http::Response::json(body, Http::Status::OK);
}

Http::Response created(const Json& data, const std::string& message)
{
    Json body = Json::object();
    body["success"] = true;
    body["message"] = message;
    body["data"] = data;
    return Http::Response::json(body, Http::Status::Created);
}

Http::Response accepted(const Json& data, const std::string& message)
{
    Json body = Json::object();
    body["success"] = true;
    body["message"] = message;
    body["data"] = data;
    return Http::Response::json(body, Http::Status::Accepted);
}

Http::Response noContent()
{
    return Http::Response::noContent();
}

Http::Response message(const std::string& text, int status)
{
    Json body = Json::object();
    body["success"] = status >= 200 && status < 300;
    body["message"] = text;
    return Http::Response::json(body, status);
}

Http::Response error(const std::string& text, int status)
{
    return error(text, status, Json::object());
}

Http::Response error(const std::string& text, int status, const Json& errors)
{
    Json body = Json::object();
    body["success"] = false;
    body["message"] = text;
    if (errors.isObject() && !errors.empty()) body["errors"] = errors;
    return Http::Response::json(body, status);
}

Http::Response notFound(const std::string& text)
{
    return error(text, Http::Status::NotFound);
}

Http::Response unauthorized(const std::string& text)
{
    return error(text, Http::Status::Unauthorized);
}

Http::Response forbidden(const std::string& text)
{
    return error(text, Http::Status::Forbidden);
}

Http::Response validationError(const std::map<std::string, std::vector<std::string>>& errors)
{
    Json body = Json::object();
    for (const auto& item : errors) {
        Json list = Json::array();
        for (const auto& msg : item.second) list.pushBack(msg);
        body[item.first] = list;
    }
    return error("Validation failed", Http::Status::UnprocessableEntity, body);
}

Http::Response paginated(const std::vector<Json>& items, std::size_t total,
                         std::size_t page, std::size_t perPage)
{
    Json data = Json::array();
    for (const auto& item : items) data.pushBack(item);

    Json body = Json::object();
    body["success"] = true;
    body["data"] = data;

    Json meta = Json::object();
    meta["total"] = static_cast<unsigned long long>(total);
    meta["page"] = static_cast<unsigned long long>(page);
    meta["perPage"] = static_cast<unsigned long long>(perPage);
    const std::size_t lastPage = perPage == 0 ? 1 : (total + perPage - 1) / perPage;
    meta["lastPage"] = static_cast<unsigned long long>(lastPage == 0 ? 1 : lastPage);
    body["meta"] = meta;

    return Http::Response::json(body, Http::Status::OK);
}

// ============================================================
//  Validator
// ============================================================

Validator::Validator(const Json& data) : data_(data) {}

Validator Validator::make(const Json& data, const std::map<std::string, std::string>& rules)
{
    Validator v(data);
    v.rules(rules);
    return v;
}

Validator& Validator::rule(const std::string& field, const std::string& ruleText)
{
    rules_[field] = ruleText;
    checked_ = false;
    return *this;
}

Validator& Validator::rules(const std::map<std::string, std::string>& rules)
{
    for (const auto& item : rules) rules_[item.first] = item.second;
    checked_ = false;
    return *this;
}

void Validator::check() const
{
    if (checked_) return;
    checked_ = true;
    errors_.clear();

    if (!data_.isObject()) {
        errors_["_"] = {"Request body must be a JSON object."};
        return;
    }

    for (const auto& item : rules_) {
        const std::string& field = item.first;
        const std::vector<std::string> parts = splitBy(item.second, '|');
        const std::string label = fieldLabel(field);
        const bool present = data_.contains(field);

        bool required = false;
        bool nullable = false;
        for (const auto& p : parts) {
            if (p == "required") required = true;
            if (p == "nullable") nullable = true;
        }

        if (!present) {
            if (required) {
                errors_[field].push_back("The " + label + " field is required.");
            }
            continue;
        }
        const Json value = data_[field];
        if (nullable && value.isNull()) continue;
        // null ek present value hai: required hai to missing jaisa hi fail,
        // warna aage type rules (string/numeric/...) null par hi fail karte hain.
        if (required && value.isNull()) {
            errors_[field].push_back("The " + label + " field is required.");
            continue;
        }

        for (const auto& rawRule : parts) {
            if (rawRule.empty() || rawRule == "required" || rawRule == "nullable") continue;

            std::string ruleName = rawRule;
            std::string arg;
            const std::size_t colon = rawRule.find(':');
            if (colon != std::string::npos) {
                ruleName = rawRule.substr(0, colon);
                arg = rawRule.substr(colon + 1);
            }

            auto fail = [&](const std::string& msg) { errors_[field].push_back(msg); };

            if (ruleName == "string") {
                if (!value.isString()) fail("The " + label + " field must be a string.");
            } else if (ruleName == "integer") {
                if (!value.isNumberInteger()) fail("The " + label + " field must be an integer.");
            } else if (ruleName == "numeric") {
                if (!value.isNumber()) fail("The " + label + " field must be a number.");
            } else if (ruleName == "boolean") {
                if (!value.isBoolean()) fail("The " + label + " field must be true or false.");
            } else if (ruleName == "array") {
                if (!value.isArray()) fail("The " + label + " field must be an array.");
            } else if (ruleName == "email") {
                if (!value.isString() || !isEmail(value.asString())) {
                    fail("The " + label + " field must be a valid email address.");
                }
            } else if (ruleName == "min" || ruleName == "max" || ruleName == "size") {
                std::size_t limit = 0;
                if (!parseSizeArg(arg, limit)) continue;   // stoul "-1" ko SIZE_MAX bana deta tha

                // number ko double me compare karo: size_t me cast karne se
                // negative pe UB hota tha aur 5.9 -> 5 truncate ho jata tha.
                if (value.isNumber()) {
                    const double actual = value.toDouble();
                    const double lim = static_cast<double>(limit);
                    if (ruleName == "min" && actual < lim) {
                        fail("The " + label + " field must be at least " + std::to_string(limit) + ".");
                    } else if (ruleName == "max" && actual > lim) {
                        fail("The " + label + " field must not be greater than " + std::to_string(limit) + ".");
                    } else if (ruleName == "size" && actual != lim) {
                        fail("The " + label + " field must be " + std::to_string(limit) + ".");
                    }
                    continue;
                }

                std::size_t actual = 0;
                bool comparable = true;
                if (value.isString()) actual = value.asString().size();
                else if (value.isArray()) actual = value.size();
                else comparable = false;
                if (!comparable) continue;

                if (ruleName == "min" && actual < limit) {
                    fail("The " + label + " field must be at least " + std::to_string(limit) + ".");
                } else if (ruleName == "max" && actual > limit) {
                    fail("The " + label + " field must not be greater than " + std::to_string(limit) + ".");
                } else if (ruleName == "size" && actual != limit) {
                    fail("The " + label + " field must be " + std::to_string(limit) + ".");
                }
            } else if (ruleName == "between") {
                const std::size_t comma = arg.find(',');
                if (comma == std::string::npos) continue;
                std::size_t low = 0, high = 0;
                if (!parseSizeArg(arg.substr(0, comma), low)) continue;
                if (!parseSizeArg(arg.substr(comma + 1), high)) continue;
                if (value.isNumber()) {
                    const double actual = value.toDouble();
                    if (actual < static_cast<double>(low) || actual > static_cast<double>(high)) {
                        fail("The " + label + " field must be between " + std::to_string(low)
                             + " and " + std::to_string(high) + ".");
                    }
                    continue;
                }
                std::size_t actual = 0;
                bool comparable = true;
                if (value.isString()) actual = value.asString().size();
                else if (value.isArray()) actual = value.size();
                else comparable = false;
                if (!comparable) continue;
                if (actual < low || actual > high) {
                    fail("The " + label + " field must be between " + std::to_string(low)
                         + " and " + std::to_string(high) + ".");
                }
            } else if (ruleName == "in") {
                const std::vector<std::string> allowed = splitBy(arg, ',');
                bool found = false;
                if (value.isString()) {
                    found = std::find(allowed.begin(), allowed.end(), value.asString()) != allowed.end();
                } else if (value.isNumber()) {
                    found = std::find(allowed.begin(), allowed.end(), value.dump()) != allowed.end();
                }
                if (!found) fail("The selected " + label + " is invalid.");
            } else if (ruleName == "regex") {
                if (!value.isString()) continue;
                try {
                    std::regex re(arg);
                    if (!std::regex_search(value.asString(), re)) {
                        fail("The " + label + " field format is invalid.");
                    }
                } catch (...) {
                    // galat regex rule ko ignore karo
                }
            }
        }
    }
}

bool Validator::passes() const
{
    check();
    return errors_.empty();
}

bool Validator::fails() const
{
    return !passes();
}

const std::map<std::string, std::vector<std::string>>& Validator::errors() const
{
    check();
    return errors_;
}

std::string Validator::firstError() const
{
    check();
    if (errors_.empty()) return "";
    return errors_.begin()->second.empty() ? "" : errors_.begin()->second.front();
}

Json Validator::validated() const
{
    check();
    Json out = Json::object();
    if (!data_.isObject()) return out;
    for (const auto& item : rules_) {
        if (data_.contains(item.first)) out[item.first] = data_[item.first];
    }
    return out;
}

// ============================================================
//  RESTful resource routes
// ============================================================

Router& resource(Router& router, const std::string& base, const ResourceHandlers& handlers,
                 const std::string& name)
{
    std::string prefix = base;
    while (prefix.size() > 1 && prefix.back() == '/') prefix.pop_back();

    auto withName = [&name](const std::string& suffix) -> std::string {
        return name.empty() ? std::string() : name + "." + suffix;
    };

    if (handlers.index) {
        router.get(prefix, handlers.index);
        if (!name.empty()) router.name(withName("index"));
    }
    if (handlers.store) {
        router.post(prefix, handlers.store);
        if (!name.empty()) router.name(withName("store"));
    }
    if (handlers.show) {
        router.get(prefix + "/{id}", handlers.show);
        if (!name.empty()) router.name(withName("show"));
    }
    if (handlers.update) {
        router.put(prefix + "/{id}", handlers.update);
        if (!name.empty()) router.name(withName("update"));
        router.patch(prefix + "/{id}", handlers.update);
        // PATCH ko alag naam do taaki duplicate "update" na ho (warna
        // Router::route("update") sirf PUT wala deta, PATCH URL generate na hota).
        if (!name.empty()) router.name(withName("update.patch"));
    }
    if (handlers.destroy) {
        router.del(prefix + "/{id}", handlers.destroy);
        if (!name.empty()) router.name(withName("destroy"));
    }
    return router;
}

// ============================================================
//  Middleware
// ============================================================

namespace {

// Error response naya object banata hai; `res = error(...)` karne se pehle ki
// middleware (jaise cors()) ke lagaye headers mit jaate the. Isliye purane
// response ke headers naye par copy kar dete hain.
Http::Response keepHeaders(const Http::Response& previous, Http::Response fresh)
{
    const auto headers = previous.headers();
    for (const auto& item : headers) fresh.setHeader(item.first, item.second);
    return fresh;
}

} // namespace

RouteMiddleware cors(const std::string& allowOrigin, const std::string& allowMethods,
                     const std::string& allowHeaders)
{
    return [allowOrigin, allowMethods, allowHeaders](const Http::Request& req, Http::Response& res) {
        res.setHeader("Access-Control-Allow-Origin", allowOrigin);
        res.setHeader("Access-Control-Allow-Methods", allowMethods);
        res.setHeader("Access-Control-Allow-Headers", allowHeaders);
        res.setHeader("Vary", "Origin");
        if (req.isOptions()) {
            res.setStatus(Http::Status::NoContent);
            res.setHeader("Access-Control-Max-Age", "86400");
            res.setBody("");
            return false;   // preflight yahin khatam
        }
        return true;
    };
}

RouteMiddleware requireJson()
{
    return [](const Http::Request& req, Http::Response& res) {
        if (req.isPost() || req.isPut() || req.isPatch()) {
            const std::string type = lowerCopy(req.contentType());
            const bool isJson = type == "application/json"
                             || (type.size() > 5 && type.compare(type.size() - 5, 5, "+json") == 0);
            if (!isJson) {
                res = keepHeaders(res, error("Content-Type must be application/json",
                                             Http::Status::UnsupportedMediaType));
                return false;
            }
        }
        return true;
    };
}

RouteMiddleware bearerAuth(const std::string& token)
{
    return [token](const Http::Request& req, Http::Response& res) {
        // timing-safe compare (pehle != short-circuit karta tha)
        if (token.empty() || !Hmac::equals(req.bearerToken(), token)) {
            res = keepHeaders(res, unauthorized("Invalid or missing bearer token"));
            return false;
        }
        return true;
    };
}

RouteMiddleware apiKey(const std::string& headerName, const std::string& key)
{
    return [headerName, key](const Http::Request& req, Http::Response& res) {
        if (key.empty() || !Hmac::equals(req.header(headerName), key)) {
            res = keepHeaders(res, unauthorized("Invalid or missing API key"));
            return false;
        }
        return true;
    };
}

RouteMiddleware rateLimit(int maxAttempts, int decaySeconds, std::shared_ptr<RateLimiter> limiter)
{
    if (!limiter) {
        static const std::shared_ptr<RateLimiter> shared = std::make_shared<RateLimiter>();
        limiter = shared;
    }

    return [maxAttempts, decaySeconds, limiter](const Http::Request& req, Http::Response& res) {
        const std::string ip = req.remoteAddress().empty() ? "global" : req.remoteAddress();
        const RateLimitResult result = limiter->attempt(ip, maxAttempts, decaySeconds);

        res.setHeader("X-RateLimit-Limit", std::to_string(result.limit));
        res.setHeader("X-RateLimit-Remaining", std::to_string(result.remaining));

        if (!result.allowed) {
            res = keepHeaders(res, error("Too many requests", 429));
            res.setHeader("Retry-After", std::to_string(result.retryAfter));
            res.setHeader("X-RateLimit-Limit", std::to_string(result.limit));
            res.setHeader("X-RateLimit-Remaining", "0");
            return false;
        }
        return true;
    };
}

} // namespace Api
} // namespace nova
