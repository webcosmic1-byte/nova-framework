// ============================================================
//  nova::Api — versioning (implementation)
// ============================================================

#include <nova/Api/Versioning.hpp>

#include <nova/Api/Envelope.hpp>

#include <cctype>

namespace nova {
namespace Api {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool allDigits(const std::string& text)
{
    if (text.empty()) return false;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

// path ka pehla segment "v1"/"v2" jaisa hai?
bool hasVersionPrefix(const std::string& path)
{
    std::size_t start = 0;
    while (start < path.size() && path[start] == '/') ++start;
    const std::size_t slash = path.find('/', start);
    const std::string first = (slash == std::string::npos) ? path.substr(start)
                                                           : path.substr(start, slash - start);
    if (first.size() < 2) return false;
    if (first[0] != 'v' && first[0] != 'V') return false;
    return allDigits(first.substr(1));
}

Http::Response keepHeaders(const Http::Response& previous, Http::Response fresh)
{
    const auto headers = previous.headers();
    for (const auto& item : headers) fresh.setHeader(item.first, item.second);
    return fresh;
}

} // namespace

std::string normalizeVersion(const std::string& raw)
{
    std::string text = lowerCopy(raw);
    // aage-piche ka space hatao
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    text = text.substr(begin, end - begin);
    if (text.empty()) return "";
    if (text[0] == 'v') text = text.substr(1);
    if (!allDigits(text)) return "";
    return "v" + text;
}

std::string versionFromRequest(const Http::Request& request, const std::string& defaultVersion)
{
    // 1) X-API-Version header
    const std::string header = normalizeVersion(request.header("X-API-Version"));
    if (!header.empty()) return header;

    // 2) Accept: application/vnd.api+json;version=2
    const std::string accept = lowerCopy(request.accept());
    if (!accept.empty()) {
        const std::size_t at = accept.find("version=");
        if (at != std::string::npos) {
            std::string value = accept.substr(at + 8);
            const std::size_t stop = value.find_first_of(";, \t");
            if (stop != std::string::npos) value = value.substr(0, stop);
            const std::string parsed = normalizeVersion(value);
            if (!parsed.empty()) return parsed;
        }
        // 3) Accept: application/vnd.nova.v2+json
        std::size_t pos = accept.find(".v");
        while (pos != std::string::npos) {
            std::size_t end = pos + 2;
            while (end < accept.size() && std::isdigit(static_cast<unsigned char>(accept[end]))) ++end;
            if (end > pos + 2 && accept.compare(end, 5, "+json") == 0) {
                return "v" + accept.substr(pos + 2, end - pos - 2);
            }
            pos = accept.find(".v", pos + 1);
        }
    }

    return defaultVersion;
}

Router& versioned(Router& router, const std::string& version,
                  const std::function<void(Router&)>& callback)
{
    std::string normalized = normalizeVersion(version);
    if (normalized.empty()) normalized = version;      // jo diya wahi use karo
    const std::string prefix = "/" + normalized;
    router.group(prefix, callback);
    return router;
}

Router& versioned(Router& router, const std::vector<std::string>& versions,
                  const std::function<void(Router&)>& callback)
{
    for (const std::string& version : versions) versioned(router, version, callback);
    return router;
}

Router& versioned(Router& router, std::initializer_list<std::string> versions,
                  const std::function<void(Router&)>& callback)
{
    return versioned(router, std::vector<std::string>(versions), callback);
}

RouteMiddleware apiVersion(const std::vector<std::string>& supported,
                           const std::string& defaultVersion)
{
    std::vector<std::string> allowed;
    for (const std::string& item : supported) {
        const std::string normalized = normalizeVersion(item);
        if (!normalized.empty()) allowed.push_back(normalized);
    }

    return [allowed, defaultVersion](const Http::Request& req, Http::Response& res) {
        const std::string version = versionFromRequest(req, defaultVersion);
        bool ok = allowed.empty();
        for (const std::string& item : allowed) {
            if (item == version) ok = true;
        }
        if (!ok) {
            Json errors = Json::object();
            Json list = Json::array();
            list.pushBack("Unsupported API version: " + version);
            errors["version"] = list;
            res = keepHeaders(res, Http::Response::json(
                envelopeError(ErrorCode::BadRequest, "Unsupported API version", errors),
                Http::Status::NotAcceptable));
            return false;
        }
        res.setHeader("X-API-Version", version);
        return true;
    };
}

bool dispatchVersioned(const Router& router, Http::Request& request, Http::Response& response)
{
    const std::string version = versionFromRequest(request, "");
    if (!version.empty() && !hasVersionPrefix(request.path())) {
        const std::string path = request.path();
        request.setPath("/" + version + (path == "/" ? "" : path));
    }
    return router.dispatch(request, response);
}

} // namespace Api
} // namespace nova
