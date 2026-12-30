#include <nova/Auth/ApiKey.hpp>

#include <nova/Json/Json.hpp>

namespace nova {

ApiKeyAuth& ApiKeyAuth::addKey(const std::string& key, const std::string& name)
{
    if (!key.empty()) {
        keys_.push_back(ApiKeyEntry{name, key});
    }
    return *this;
}

ApiKeyAuth& ApiKeyAuth::addKeys(const std::vector<std::string>& keys)
{
    for (const std::string& key : keys) {
        addKey(key);
    }
    return *this;
}

std::size_t ApiKeyAuth::keyCount() const { return keys_.size(); }

ApiKeyAuth& ApiKeyAuth::setHeader(const std::string& headerName)
{
    if (!headerName.empty()) {
        header_ = headerName;
    }
    return *this;
}

ApiKeyAuth& ApiKeyAuth::setQueryParam(const std::string& paramName)
{
    queryParam_ = paramName;
    return *this;
}

ApiKeyAuth& ApiKeyAuth::allowQuery(bool on)
{
    queryEnabled_ = on;
    return *this;
}

const std::string& ApiKeyAuth::headerName() const { return header_; }
const std::string& ApiKeyAuth::queryParamName() const { return queryParam_; }

bool ApiKeyAuth::secureEquals(const std::string& a, const std::string& b)
{
    // Length bhi constant time me compare hoti hai — pehle hi return mat karo.
    std::size_t diff = a.size() ^ b.size();
    std::size_t n = a.size() > b.size() ? a.size() : b.size();
    for (std::size_t i = 0; i < n; ++i) {
        unsigned char ca = i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
        unsigned char cb = i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
        diff |= static_cast<std::size_t>(ca ^ cb);
    }
    return diff == 0;
}

bool ApiKeyAuth::verify(const std::string& provided) const
{
    return !matchName(provided).empty();
}

std::string ApiKeyAuth::matchName(const std::string& provided) const
{
    if (provided.empty()) {
        return std::string();
    }
    std::string found;
    for (const ApiKeyEntry& entry : keys_) {
        if (secureEquals(entry.key, provided)) {
            found = entry.name.empty() ? std::string("key") : entry.name;
        }
    }
    return found;
}

std::string ApiKeyAuth::extract(const Http::Request& req) const
{
    if (req.hasHeader(header_)) {
        std::string value = req.header(header_);
        if (!value.empty()) {
            return value;
        }
    }
    if (queryEnabled_ && !queryParam_.empty() && req.hasQuery(queryParam_)) {
        return req.queryParam(queryParam_);
    }
    return std::string();
}

bool ApiKeyAuth::authenticate(const Http::Request& req) const
{
    return verify(extract(req));
}

RouteMiddleware ApiKeyAuth::middleware() const
{
    ApiKeyAuth self = *this;
    return [self](const Http::Request& req, Http::Response& res) {
        if (self.authenticate(req)) {
            return true;
        }
        res.setStatus(401);
        res.setHeader("WWW-Authenticate", "ApiKey realm=\"nova\"");
        Json body = Json::object();
        body["success"] = false;
        body["message"] = "Unauthorized: invalid or missing API key";
        res.setJson(body);
        return false;
    };
}

} // namespace nova
