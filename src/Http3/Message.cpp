#include <nova/Http3/Message.hpp>

#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include <nova/Http/Cookie.hpp>

namespace nova {
namespace Http3 {
namespace Message {

std::string lowerName(const std::string& name)
{
    std::string out;
    out.reserve(name.size());
    for (char c : name) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

// RFC 9114 §4.2: connection-specific headers HTTP/3 me allowed nahi.
bool isForbiddenHeader(const std::string& lowerName)
{
    static const char* const kForbidden[] = {
        "connection", "keep-alive", "proxy-connection", "transfer-encoding", "upgrade"
    };
    for (const char* name : kForbidden) {
        if (lowerName == name) {
            return true;
        }
    }
    return false;
}

std::vector<Qpack::Field> requestToFields(const nova::Http::Request& request)
{
    std::vector<Qpack::Field> fields;
    fields.emplace_back(":method", request.method());
    fields.emplace_back(":scheme", request.scheme());
    fields.emplace_back(":path", request.uri());
    fields.emplace_back(":authority", request.host());

    const std::map<std::string, std::string> headers = request.headers();
    for (const auto& kv : headers) {
        const std::string name = lowerName(kv.first);
        if (name == "host" || isForbiddenHeader(name)) {
            continue;      // Host ki jagah :authority ja chuka hai
        }
        fields.emplace_back(name, kv.second);
    }
    return fields;
}

bool fieldsToRequest(const std::vector<Qpack::Field>& fields, nova::Http::Request& out)
{
    std::string method;
    std::string scheme;
    std::string path;
    std::string authority;
    bool hasMethod = false;
    bool hasPath = false;

    std::vector<Qpack::Field> regular;
    for (const Qpack::Field& field : fields) {
        if (isPseudo(field.name)) {
            if (field.name == ":method") {
                method = field.value;
                hasMethod = true;
            } else if (field.name == ":scheme") {
                scheme = field.value;
            } else if (field.name == ":path") {
                path = field.value;
                hasPath = true;
            } else if (field.name == ":authority") {
                authority = field.value;
            }
            continue;
        }
        regular.push_back(field);
    }

    if (!hasMethod || !hasPath) {
        return false;
    }

    nova::Http::Request request;
    request.clear();
    request.setMethod(method);
    request.setProtocol("HTTP/3");
    request.setSecure(scheme == "https");

    std::string rawPath = path;
    const std::size_t queryAt = path.find('?');
    if (queryAt != std::string::npos) {
        rawPath = path.substr(0, queryAt);
        request.setQueryString(path.substr(queryAt + 1));
    }
    request.setPath(rawPath);

    if (!authority.empty()) {
        request.setHeader("Host", authority);
    }
    for (const Qpack::Field& field : regular) {
        request.addHeader(field.name, field.value);
    }
    out = request;
    return true;
}

std::vector<Qpack::Field> responseToFields(const nova::Http::Response& response)
{
    std::vector<Qpack::Field> fields;
    fields.emplace_back(":status", std::to_string(response.status()));

    const std::map<std::string, std::string> headers = response.headers();
    for (const auto& kv : headers) {
        const std::string name = lowerName(kv.first);
        if (isForbiddenHeader(name)) {
            continue;
        }
        fields.emplace_back(name, kv.second);
    }
    // Response::setCookie() cookies ko alag cookies_ vector me rakhta hai (headers()
    // me nahi), isliye HTTP/2 ki tarah yahan bhi ek-ek "set-cookie" field banti hai.
    // Pehle HTTP/3 par Set-Cookie bilkul hi nahi jati thi.
    for (const std::string& cookie : response.cookieHeaders()) {
        std::string value = cookie;
        if (value.size() >= 11 && lowerName(value.substr(0, 11)) == "set-cookie:") {
            value.erase(0, 11);
        }
        while (!value.empty() && value[0] == ' ') {
            value.erase(0, 1);
        }
        if (value.empty()) {
            continue;
        }
        fields.emplace_back("set-cookie", value);
    }
    return fields;
}

bool fieldsToResponse(const std::vector<Qpack::Field>& fields, nova::Http::Response& out)
{
    int status = 0;
    bool hasStatus = false;
    std::vector<Qpack::Field> regular;
    std::vector<std::string> setCookies;

    for (const Qpack::Field& field : fields) {
        if (isPseudo(field.name)) {
            if (field.name == ":status") {
                try {
                    status = std::stoi(field.value);
                } catch (...) {
                    return false;
                }
                hasStatus = true;
            }
            continue;
        }
        // set-cookie ko headers me mat daalo — addHeader() duplicate naam ko
        // ", " se jod deta hai, to do cookies ek hi unparseable line ban jati thin.
        if (lowerName(field.name) == "set-cookie") {
            setCookies.push_back(field.value);
            continue;
        }
        regular.push_back(field);
    }

    if (!hasStatus || !nova::Http::Response::isValidStatus(status)) {
        return false;
    }

    nova::Http::Response response(status);
    response.setProtocol("HTTP/3");
    for (const Qpack::Field& field : regular) {
        response.addHeader(field.name, field.value);
    }
    for (const std::string& cookie : setCookies) {
        const nova::Cookie parsed = nova::Cookie::parse(cookie);
        if (parsed.name().empty()) {
            continue;          // khaali naam wali cookie bekaar hai
        }
        response.setCookie(parsed);
    }
    out = response;
    return true;
}

} // namespace Message

// ============================================================
//  Alt-Svc (RFC 7838)
// ============================================================

std::string altSvc(std::uint16_t port, std::uint32_t maxAge)
{
    // h3=":443"; ma=86400
    return "h3=\":" + std::to_string(static_cast<unsigned>(port)) + "\"; ma="
           + std::to_string(static_cast<unsigned long>(maxAge));
}

nova::Http::Response& setAltSvc(nova::Http::Response& response, std::uint16_t port,
                                std::uint32_t maxAge)
{
    response.setHeader("Alt-Svc", altSvc(port, maxAge));
    return response;
}

bool parseAltSvc(const std::string& value, std::uint16_t& port, std::uint32_t& maxAge)
{
    // "h3=\":443\"; ma=86400" — pehle h3 dhoondho, phir port aur ma.
    const std::size_t h3 = value.find("h3=");
    if (h3 == std::string::npos) {
        return false;
    }
    const std::size_t quoteOpen = value.find('"', h3);
    if (quoteOpen == std::string::npos) {
        return false;
    }
    const std::size_t quoteClose = value.find('"', quoteOpen + 1);
    if (quoteClose == std::string::npos) {
        return false;
    }
    const std::string authority = value.substr(quoteOpen + 1, quoteClose - quoteOpen - 1);
    const std::size_t colon = authority.find(':');
    if (colon == std::string::npos) {
        return false;
    }
    try {
        const unsigned long parsed = std::stoul(authority.substr(colon + 1));
        if (parsed == 0 || parsed > 65535) {
            return false;
        }
        port = static_cast<std::uint16_t>(parsed);
    } catch (...) {
        return false;
    }

    const std::size_t ma = value.find("ma=", quoteClose);
    if (ma != std::string::npos) {
        try {
            maxAge = static_cast<std::uint32_t>(std::stoul(value.substr(ma + 3)));
        } catch (...) {
            maxAge = 0;
        }
    }
    return true;
}

} // namespace Http3
} // namespace nova
