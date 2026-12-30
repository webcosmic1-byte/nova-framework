// ============================================================
//  nova::Uri — implementation (RFC 3986)
// ============================================================

#include <nova/Format/Uri.hpp>
#include <nova/Format/FormatError.hpp>

#include <nova/Encoding/Url.hpp>

#include <cctype>

namespace nova {

namespace {

bool isSchemeChar(char ch)
{
    return std::isalnum(static_cast<unsigned char>(ch)) || ch == '+' || ch == '-' || ch == '.';
}

bool validScheme(const std::string& scheme)
{
    if (scheme.empty()) return false;
    if (!std::isalpha(static_cast<unsigned char>(scheme[0]))) return false;
    for (char ch : scheme) {
        if (!isSchemeChar(ch)) return false;
    }
    return true;
}

} // namespace

namespace {
// sirf digits, 0..65535 (std::stoi trailing junk / negative leta hai)
bool parsePort(const std::string& text, int& out)
{
    if (text.empty() || text.size() > 5) return false;
    int v = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') return false;
        v = v * 10 + (ch - '0');
    }
    if (v < 0 || v > 65535) return false;
    out = v;
    return true;
}
} // namespace

Uri Uri::parse(std::string_view text)
{
    Uri uri;
    std::string_view rest = text;

    // fragment
    const std::size_t hash = rest.find('#');
    if (hash != std::string_view::npos) {
        uri.fragment = std::string(rest.substr(hash + 1));
        rest = rest.substr(0, hash);
    }

    // query
    const std::size_t question = rest.find('?');
    if (question != std::string_view::npos) {
        uri.query = std::string(rest.substr(question + 1));
        rest = rest.substr(0, question);
    }

    // scheme: "scheme:"
    const std::size_t colon = rest.find(':');
    const std::size_t slash = rest.find('/');
    if (colon != std::string_view::npos && (slash == std::string_view::npos || colon < slash)) {
        const std::string candidate(rest.substr(0, colon));
        if (validScheme(candidate)) {
            uri.scheme = candidate;
            rest = rest.substr(colon + 1);
        }
    }

    // authority: "//..."
    if (rest.size() >= 2 && rest[0] == '/' && rest[1] == '/') {
        rest = rest.substr(2);
        const std::size_t end = rest.find('/');
        std::string_view authority = rest.substr(0, end);
        rest = (end == std::string_view::npos) ? std::string_view() : rest.substr(end);

        // userinfo@
        const std::size_t at = authority.rfind('@');
        if (at != std::string_view::npos) {
            uri.userinfo = std::string(authority.substr(0, at));
            authority = authority.substr(at + 1);
        }

        // host:port  (IPv6 [::1]:80 bhi)
        if (!authority.empty() && authority[0] == '[') {
            const std::size_t close = authority.find(']');
            if (close == std::string_view::npos) throw FormatError("Uri::parse: '[' band nahi hua");
            uri.host = std::string(authority.substr(1, close - 1));
            const std::string_view tail = authority.substr(close + 1);
            if (!tail.empty()) {
                if (tail[0] != ':') throw FormatError("Uri::parse: galat host:port");
                const std::string portText(tail.substr(1));
                if (!parsePort(portText, uri.port)) throw FormatError("Uri::parse: galat port");
            }
        } else {
            const std::size_t portColon = authority.rfind(':');
            if (portColon != std::string_view::npos) {
                const std::string portText(authority.substr(portColon + 1));
                if (!portText.empty()) {
                    if (!parsePort(portText, uri.port)) throw FormatError("Uri::parse: galat port: " + portText);
                }
                uri.host = std::string(authority.substr(0, portColon));
            } else {
                uri.host = std::string(authority);
            }
        }
    }

    uri.path = std::string(rest);
    return uri;
}

bool Uri::tryParse(std::string_view text, Uri& out)
{
    try {
        out = parse(text);
        return true;
    } catch (const FormatError&) {
        return false;
    }
}

std::string Uri::authority() const
{
    std::string out;
    if (!userinfo.empty()) out += userinfo + "@";
    // IPv6 host ke brackets wapas lagao (parse me hata diye the -> "http://::1:8080" jaisa invalid URI banta tha)
    if (host.find(':') != std::string::npos) out += "[" + host + "]";
    else out += host;
    if (port >= 0) out += ":" + std::to_string(port);
    return out;
}

std::string Uri::toString() const
{
    std::string out;
    if (!scheme.empty()) out += scheme + ":";
    if (!host.empty() || port >= 0) out += "//" + authority();
    out += path;
    if (!query.empty()) out += "?" + query;
    if (!fragment.empty()) out += "#" + fragment;
    return out;
}

std::string Uri::encode(std::string_view text) { return Url::encode(text); }

std::string Uri::decode(std::string_view text) { return Url::decode(text); }

} // namespace nova
