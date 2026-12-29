// ============================================================
//  nova::Http::Client — implementation
//
//  Andar cpp-httplib use hota hai (CMake FetchContent se aata hai, sirf is
//  file me include hota hai — public headers me httplib ka koi zikr nahi,
//  isliye user ko wo dikhta/use nahi hota). HTTPS ke liye OpenSSL support
//  on hota hai jab NOVA_ENABLE_TLS=ON ho.
// ============================================================

#include <nova/Http/Client.hpp>

#include <nova/Config.hpp>

#include <nova/Http/Request.hpp>

#include <cctype>
#include <cstring>

#if defined(NOVA_HAS_TLS)
#  define CPPHTTPLIB_OPENSSL_SUPPORT 1
#endif
#include "httplib.h"

namespace nova {
namespace Http {

namespace {

std::string joinUrl(const std::string& base, const std::string& path)
{
    if (path.rfind("http://", 0) == 0 || path.rfind("https://", 0) == 0) return path;
    if (base.empty()) return path;
    std::string out = base;
    while (out.size() > 1 && out.back() == '/') out.pop_back();
    if (path.empty()) return out;
    if (path.front() == '/') return out + path;
    return out + "/" + path;
}

// "http://host:port/path?query" -> origin="http://host:port", target="/path?query"
// (httplib::Client ko sirf origin chahiye, path alag se jaata hai)
void splitUrl(const std::string& url, std::string& origin, std::string& target)
{
    origin = url;
    target = "/";
    const std::size_t scheme = url.find("://");
    if (scheme == std::string::npos) return;
    const std::size_t start = scheme + 3;
    const std::size_t slash = url.find('/', start);
    const std::size_t qmark = url.find('?', start);
    std::size_t cut = std::string::npos;
    if (slash != std::string::npos) cut = slash;
    if (qmark != std::string::npos && (cut == std::string::npos || qmark < cut)) cut = qmark;
    if (cut == std::string::npos) return;
    origin = url.substr(0, cut);
    target = url.substr(cut);
    // fragment client-side hi rehta hai -> wire par nahi jana chahiye
    const std::size_t hash = target.find('#');
    if (hash != std::string::npos) target.erase(hash);
    if (target.empty()) target = "/";
    else if (target.front() == '?') target = "/" + target;
}

std::string buildQuery(const std::map<std::string, std::string>& query)
{
    std::string out;
    for (const auto& item : query) {
        if (!out.empty()) out += '&';
        out += Request::urlEncode(item.first) + "=" + Request::urlEncode(item.second);
    }
    return out;
}

std::string transportErrorText(httplib::Error err)
{
    switch (err) {
        case httplib::Error::Success: return "";
        case httplib::Error::Unknown: return "unknown error";
        case httplib::Error::Connection: return "could not connect";
        case httplib::Error::BindIPAddress: return "could not bind local address";
        case httplib::Error::Read: return "read error";
        case httplib::Error::Write: return "write error";
        case httplib::Error::ExceedRedirectCount: return "too many redirects";
        case httplib::Error::Canceled: return "request cancelled";
        case httplib::Error::SSLConnection: return "SSL connection error";
        case httplib::Error::SSLLoadingCerts: return "SSL certificate loading error";
        case httplib::Error::SSLServerVerification: return "SSL certificate verification failed";
        case httplib::Error::SSLServerHostnameVerification: return "SSL hostname verification failed";
        case httplib::Error::Compression: return "compression error";
        case httplib::Error::ConnectionTimeout: return "connection timeout";
        case httplib::Error::ProxyConnection: return "proxy connection error";
        default: return "transport error";
    }
}

} // namespace

// ============================================================
//  ClientResponse
// ============================================================

int ClientResponse::status() const { return status_; }

bool ClientResponse::ok() const
{
    return status_ >= 200 && status_ < 300;
}

bool ClientResponse::isSuccessful() const
{
    return ok();
}

bool ClientResponse::failed() const
{
    return hasError() || status_ >= 400;
}

bool ClientResponse::hasError() const
{
    return !error_.empty();
}

const std::string& ClientResponse::body() const { return body_; }

const std::string& ClientResponse::error() const { return error_; }

std::string ClientResponse::header(const std::string& name, const std::string& defaultValue) const
{
    for (const auto& item : headers_) {
        if (item.first.size() != name.size()) continue;
        bool same = true;
        for (std::size_t i = 0; i < name.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(item.first[i]))
                != std::tolower(static_cast<unsigned char>(name[i]))) {
                same = false;
                break;
            }
        }
        if (same) return item.second;
    }
    return defaultValue;
}

const std::map<std::string, std::string>& ClientResponse::headers() const { return headers_; }

Json ClientResponse::json() const
{
    return Json::parse(body_);
}

bool ClientResponse::tryJson(Json& out) const
{
    return Json::tryParse(body_, out);
}

// ============================================================
//  Client
// ============================================================

Client::Client(const std::string& baseUrl) : baseUrl_(baseUrl)
{
    timeout_ = Config::envInt("NOVA_CLIENT_TIMEOUT", timeout_);
    connectTimeout_ = Config::envInt("NOVA_CLIENT_CONNECT_TIMEOUT", connectTimeout_);
}

Client& Client::setBaseUrl(const std::string& url)
{
    baseUrl_ = url;
    return *this;
}

const std::string& Client::baseUrl() const { return baseUrl_; }

Client& Client::withHeader(const std::string& name, const std::string& value)
{
    headers_[name] = value;
    return *this;
}

Client& Client::withToken(const std::string& token)
{
    return withHeader("Authorization", "Bearer " + token);
}

Client& Client::withBasicAuth(const std::string& user, const std::string& password)
{
    // base64(user:password)
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const std::string raw = user + ":" + password;
    std::string encoded;
    std::size_t i = 0;
    while (i + 2 < raw.size()) {
        const unsigned int v = (static_cast<unsigned char>(raw[i]) << 16)
                             | (static_cast<unsigned char>(raw[i + 1]) << 8)
                             | static_cast<unsigned char>(raw[i + 2]);
        encoded += table[(v >> 18) & 0x3F];
        encoded += table[(v >> 12) & 0x3F];
        encoded += table[(v >> 6) & 0x3F];
        encoded += table[v & 0x3F];
        i += 3;
    }
    if (i < raw.size()) {
        unsigned int v = static_cast<unsigned char>(raw[i]) << 16;
        if (i + 1 < raw.size()) v |= static_cast<unsigned char>(raw[i + 1]) << 8;
        encoded += table[(v >> 18) & 0x3F];
        encoded += table[(v >> 12) & 0x3F];
        encoded += (i + 1 < raw.size()) ? table[(v >> 6) & 0x3F] : '=';
        encoded += '=';
    }
    return withHeader("Authorization", "Basic " + encoded);
}

Client& Client::timeout(int seconds)
{
    timeout_ = seconds;
    return *this;
}

Client& Client::connectTimeout(int seconds)
{
    connectTimeout_ = seconds;
    return *this;
}

Client& Client::verifyTls(bool on)
{
    verifyTls_ = on;
    return *this;
}

Client& Client::followRedirects(bool on)
{
    followRedirects_ = on;
    return *this;
}

ClientResponse Client::send(const std::string& method, const std::string& path,
                            const std::string& body, const std::string& contentType)
{
    ClientResponse out;

    const std::string url = joinUrl(baseUrl_, path);
    if (url.empty()) {
        out.error_ = "empty url";
        return out;
    }

    std::string origin;
    std::string target;
    splitUrl(url, origin, target);

#if !defined(NOVA_HAS_TLS)
    // OpenSSL ke bina httplib "https" scheme par exception phenkta hai
    if (origin.rfind("https://", 0) == 0) {
        out.error_ = "https support off hai (build NOVA_ENABLE_TLS=OFF ke saath hua hai)";
        return out;
    }
#endif

    httplib::Client cli(origin);   // "http://host:port" / "https://host:port"
    if (!cli.is_valid()) {
        out.error_ = "invalid url";
        return out;
    }

    cli.set_connection_timeout(connectTimeout_, 0);
    cli.set_read_timeout(timeout_, 0);
    cli.set_write_timeout(timeout_, 0);
    // Authorization ho to redirect khud follow mat karo (dusre host par credential jata hai).
    // Header naam case-insensitive hota hai (RFC 7230) — "AUTHORIZATION" bhi pakdo,
    // pehle sirf do exact spelling check hoti thi aur credential redirect par chala jata tha.
    bool hasAuth = false;
    for (const auto& item : headers_) {
        if (item.first.size() != 13) continue;
        bool same = true;
        for (std::size_t i = 0; i < 13; ++i) {
            if (std::tolower(static_cast<unsigned char>(item.first[i]))
                != std::tolower(static_cast<unsigned char>("Authorization"[i]))) {
                same = false;
                break;
            }
        }
        if (same) hasAuth = true;
    }
    cli.set_follow_location(followRedirects_ && !hasAuth);
#if defined(NOVA_HAS_TLS)
    cli.enable_server_certificate_verification(verifyTls_);
#endif

    httplib::Headers headers;
    for (const auto& item : headers_) headers.emplace(item.first, item.second);

    const std::string upper = [&] {
        std::string m = method;
        for (char& c : m) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return m;
    }();

    httplib::Result res;
    if (upper == "GET") {
        res = cli.Get(target, headers);
    } else if (upper == "HEAD") {
        res = cli.Head(target, headers);
    } else if (upper == "POST") {
        res = cli.Post(target, headers, body, contentType.empty() ? "application/json" : contentType);
    } else if (upper == "PUT") {
        res = cli.Put(target, headers, body, contentType.empty() ? "application/json" : contentType);
    } else if (upper == "PATCH") {
        res = cli.Patch(target, headers, body, contentType.empty() ? "application/json" : contentType);
    } else if (upper == "DELETE") {
        if (body.empty()) res = cli.Delete(target, headers);
        else res = cli.Delete(target, headers, body, contentType.empty() ? "application/json" : contentType);
    } else {
        out.error_ = "unsupported method: " + method;
        return out;
    }

    if (!res) {
        out.error_ = transportErrorText(res.error());
        return out;
    }

    out.status_ = res->status;
    out.body_ = res->body;
    for (const auto& item : res->headers) {
        // same header multiple baar aaye to comma se jodo
        auto it = out.headers_.find(item.first);
        if (it == out.headers_.end()) out.headers_[item.first] = item.second;
        else it->second += ", " + item.second;
    }
    return out;
}

ClientResponse Client::get(const std::string& path, const std::map<std::string, std::string>& query)
{
    std::string full = path;
    if (!query.empty()) {
        // fragment (#...) ke pehle query lagao, warna query fragment ke andar chali jati hai
        const std::size_t hash = full.find('#');
        const std::string frag = (hash == std::string::npos) ? std::string() : full.substr(hash);
        if (hash != std::string::npos) full = full.substr(0, hash);
        full += (full.find('?') == std::string::npos) ? "?" : "&";
        full += buildQuery(query);
        full += frag;
    }
    return send("GET", full, "", "");
}

ClientResponse Client::head(const std::string& path)
{
    return send("HEAD", path, "", "");
}

ClientResponse Client::post(const std::string& path, const Json& body)
{
    return send("POST", path, body.dump(), "application/json");
}

ClientResponse Client::put(const std::string& path, const Json& body)
{
    return send("PUT", path, body.dump(), "application/json");
}

ClientResponse Client::patch(const std::string& path, const Json& body)
{
    return send("PATCH", path, body.dump(), "application/json");
}

ClientResponse Client::del(const std::string& path)
{
    return send("DELETE", path, "", "");
}

ClientResponse Client::request(const std::string& method, const std::string& path,
                               const std::string& body, const std::string& contentType)
{
    return send(method, path, body, contentType);
}

} // namespace Http
} // namespace nova
