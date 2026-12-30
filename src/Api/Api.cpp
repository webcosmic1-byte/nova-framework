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
    std::replace(out.begin(), out.end(), '.', ' ');   // nested path: "user.email" -> "user email"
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

// ---- custom messages / callback rules ----

Validator& Validator::messages(const std::map<std::string, std::string>& messages)
{
    for (const auto& item : messages) messages_[item.first] = item.second;
    return *this;
}

Validator& Validator::message(const std::string& key, const std::string& text)
{
    messages_[key] = text;
    return *this;
}

Validator& Validator::unique(const std::string& field, Check isAvailable)
{
    uniqueChecks_[field] = std::move(isAvailable);
    checked_ = false;
    return *this;
}

Validator& Validator::exists(const std::string& field, Check found)
{
    existsChecks_[field] = std::move(found);
    checked_ = false;
    return *this;
}

namespace {

// "user.email" -> {"user","email"}
std::vector<std::string> splitPath(const std::string& path)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t pos = path.find('.', start);
        const std::string part = (pos == std::string::npos) ? path.substr(start)
                                                            : path.substr(start, pos - start);
        if (!part.empty()) out.push_back(part);
        if (pos == std::string::npos) break;
        start = pos + 1;
    }
    return out;
}

// dot path se value nikalo (object key ya array index)
bool lookupPath(const Json& data, const std::string& path, Json& out)
{
    if (data.isObject() && data.contains(path)) {   // literal key "a.b" bhi ho sakta hai
        out = data[path];
        return true;
    }
    const std::vector<std::string> parts = splitPath(path);
    if (parts.empty()) return false;

    Json node = data;
    for (const std::string& part : parts) {
        if (node.isObject()) {
            if (!node.contains(part)) return false;
            node = node[part];
        } else if (node.isArray()) {
            std::size_t index = 0;
            if (!parseSizeArg(part, index)) return false;
            if (index >= node.size()) return false;
            node = node[index];
        } else {
            return false;
        }
    }
    out = node;
    return true;
}

// "items.*.name" -> {"items.0.name", "items.1.name"}
void expandWildcards(const Json& node, const std::vector<std::string>& parts, std::size_t index,
                     const std::string& prefix, std::vector<std::string>& out)
{
    if (index >= parts.size()) {
        out.push_back(prefix);
        return;
    }
    const std::string& part = parts[index];

    if (part == "*") {
        if (node.isArray()) {
            for (std::size_t i = 0; i < node.size(); ++i) {
                const std::string child =
                    prefix.empty() ? std::to_string(i) : prefix + "." + std::to_string(i);
                expandWildcards(node[i], parts, index + 1, child, out);
            }
        } else if (node.isObject()) {
            for (const std::string& key : node.keys()) {
                const std::string child = prefix.empty() ? key : prefix + "." + key;
                expandWildcards(node[key], parts, index + 1, child, out);
            }
        }
        return;
    }

    const std::string child = prefix.empty() ? part : prefix + "." + part;
    Json next;
    if (lookupPath(node, part, next)) {
        expandWildcards(next, parts, index + 1, child, out);
    }
}

std::vector<std::string> expandPaths(const Json& data, const std::string& field)
{
    if (field.find('*') == std::string::npos) return {field};
    std::vector<std::string> out;
    expandWildcards(data, splitPath(field), 0, "", out);
    return out;
}

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    if (from.empty()) return;
    std::size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
}

struct FileMeta {
    bool isFile = false;
    std::size_t size = 0;
    std::string mime;
    std::string name;
};

// uploaded file: { "name": "a.png", "size": 1234, "mime": "image/png" } ya path string
FileMeta readFileMeta(const Json& value)
{
    FileMeta meta;
    if (value.isObject()) {
        for (const char* key : {"mime", "type", "content_type"}) {
            if (value.contains(key) && value[key].isString()) { meta.mime = value[key].asString(); break; }
        }
        for (const char* key : {"name", "filename", "file_name"}) {
            if (value.contains(key) && value[key].isString()) { meta.name = value[key].asString(); break; }
        }
        for (const char* key : {"size", "bytes", "length"}) {
            if (value.contains(key) && value[key].isNumber()) {
                const double size = value[key].toDouble();
                meta.size = size > 0 ? static_cast<std::size_t>(size) : 0;
                break;
            }
        }
        for (char& c : meta.mime) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        meta.isFile = meta.size > 0 && (!meta.name.empty() || !meta.mime.empty());
        return meta;
    }
    if (value.isString() && !value.asString().empty()) {
        meta.isFile = true;
        meta.name = value.asString();
        meta.size = value.asString().size();
    }
    return meta;
}

std::string extensionOf(const std::string& name)
{
    const std::size_t slash = name.find_last_of("/\\");
    const std::string base = slash == std::string::npos ? name : name.substr(slash + 1);
    const std::size_t dot = base.rfind('.');
    if (dot == std::string::npos || dot + 1 >= base.size()) return "";
    return lowerCopy(base.substr(dot + 1));
}

bool isImageFile(const FileMeta& meta)
{
    if (meta.mime.rfind("image/", 0) == 0) return true;
    const std::string ext = extensionOf(meta.name);
    static const char* const kImages[] = {"jpg", "jpeg", "png", "gif", "webp", "bmp", "svg", "tif", "tiff", "avif"};
    for (const char* image : kImages) {
        if (ext == image) return true;
    }
    return false;
}

bool mimeAllowed(const FileMeta& meta, const std::vector<std::string>& allowed)
{
    const std::string ext = extensionOf(meta.name);
    for (const std::string& item : allowed) {
        const std::string token = lowerCopy(item);
        if (token.find('/') != std::string::npos) {
            if (meta.mime == token) return true;
            // "image/*" jaisa wildcard
            if (token.size() > 2 && token.compare(token.size() - 2, 2, "/*") == 0) {
                const std::string prefix = token.substr(0, token.size() - 1);
                if (meta.mime.rfind(prefix, 0) == 0) return true;
            }
        } else if (ext == token) {
            return true;
        } else if (meta.mime == token) {
            return true;
        }
    }
    return false;
}

} // namespace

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

        if (field.find('*') == std::string::npos) {
            Json value;
            const bool present = lookupPath(data_, field, value);
            validateField(field, field, parts, present, value);
            continue;
        }

        // wildcard: har matching path par rule lagao
        const std::vector<std::string> paths = expandPaths(data_, field);
        for (const std::string& path : paths) {
            Json value;
            const bool present = lookupPath(data_, path, value);
            validateField(field, path, parts, present, value);
        }
    }
}

void Validator::validateField(const std::string& ruleField, const std::string& path,
                              const std::vector<std::string>& parts, bool present,
                              const Json& value) const
{
    const std::string label = fieldLabel(path);

    // custom message: path.rule -> ruleField.rule -> rule -> default
    auto resolve = [&](const std::string& rule, const std::string& fallback) -> std::string {
        const std::string keys[] = {path + "." + rule, ruleField + "." + rule, rule};
        for (const std::string& key : keys) {
            auto it = messages_.find(key);
            if (it == messages_.end()) continue;
            std::string text = it->second;
            replaceAll(text, ":attribute", label);
            std::string valueText;
            if (value.isString()) valueText = value.asString();
            else if (value.isPrimitive()) valueText = value.dump();
            replaceAll(text, ":value", valueText);
            return text;
        }
        return fallback;
    };

    bool required = false;
    bool nullable = false;
    for (const auto& p : parts) {
        if (p == "required") required = true;
        if (p == "nullable") nullable = true;
    }

    if (!present) {
        if (required) {
            errors_[path].push_back(resolve("required", "The " + label + " field is required."));
        }
        return;
    }
    if (nullable && value.isNull()) return;
    // null ek present value hai: required hai to missing jaisa hi fail,
    // warna aage type rules (string/numeric/...) null par hi fail karte hain.
    if (required && value.isNull()) {
        errors_[path].push_back(resolve("required", "The " + label + " field is required."));
        return;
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

        auto fail = [&](const std::string& fallback) {
            errors_[path].push_back(resolve(ruleName, fallback));
        };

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
        } else if (ruleName == "file") {
            const FileMeta meta = readFileMeta(value);
            if (!meta.isFile) fail("The " + label + " field must be a file.");
        } else if (ruleName == "image") {
            const FileMeta meta = readFileMeta(value);
            if (!meta.isFile) fail("The " + label + " field must be an image.");
            else if (!isImageFile(meta)) fail("The " + label + " field must be an image.");
        } else if (ruleName == "mimes") {
            const FileMeta meta = readFileMeta(value);
            const std::vector<std::string> allowed = splitBy(arg, ',');
            if (!meta.isFile) fail("The " + label + " field must be a file.");
            else if (!mimeAllowed(meta, allowed)) {
                fail("The " + label + " field must be a file of type: " + arg + ".");
            }
        } else if (ruleName == "unique" || ruleName == "exists") {
            const std::map<std::string, Check>& checks =
                (ruleName == "unique") ? uniqueChecks_ : existsChecks_;
            auto it = checks.find(ruleField);
            if (it == checks.end()) it = checks.find(path);
            if (it == checks.end() || !it->second) continue;   // callback nahi diya -> rule skip
            const bool ok = it->second(value);
            if (ruleName == "unique" && !ok) fail("The " + label + " has already been taken.");
            if (ruleName == "exists" && !ok) fail("The selected " + label + " is invalid.");
        } else if (ruleName == "min" || ruleName == "max" || ruleName == "size") {
            std::size_t limit = 0;
            if (!parseSizeArg(arg, limit)) continue;   // stoul "-1" ko SIZE_MAX bana deta tha

            // uploaded file object {"size": 2048, ...} ho to size par compare karo
            const bool fileSize = value.isObject() && value.contains("size")
                                  && value["size"].isNumber();

            // number ko double me compare karo: size_t me cast karne se
            // negative pe UB hota tha aur 5.9 -> 5 truncate ho jata tha.
            if (value.isNumber() || fileSize) {
                const double actual = fileSize ? value["size"].toDouble() : value.toDouble();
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

namespace {

// "user.email" -> {"user":{"email": ...}} (copy-and-write-back, JsonRef se bachne ke liye)
void setNested(Json& target, const std::vector<std::string>& parts, std::size_t index,
               const Json& value)
{
    if (index + 1 >= parts.size()) {
        target[parts[index]] = value;
        return;
    }
    Json child = target.contains(parts[index]) ? target[parts[index]] : Json::object();
    if (!child.isObject()) child = Json::object();
    setNested(child, parts, index + 1, value);
    target[parts[index]] = child;
}

} // namespace

Json Validator::validated() const
{
    check();
    Json out = Json::object();
    if (!data_.isObject()) return out;
    for (const auto& item : rules_) {
        if (item.first.find('*') != std::string::npos) continue;   // wildcard: skip
        Json value;
        if (!lookupPath(data_, item.first, value)) continue;
        if (item.first.find('.') == std::string::npos) {
            out[item.first] = value;
            continue;
        }
        setNested(out, splitPath(item.first), 0, value);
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
