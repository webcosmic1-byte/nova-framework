#pragma once

#include <cstddef>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Http {

// ============================================================
//  nova::Http::Request — one incoming HTTP request
//
//  Usage:
//      auto req = nova::Http::Request::parse(rawText);   // socket se aaya text
//      req.method();            // "GET"
//      req.path();              // "/user/42"
//      req.queryParam("page");  // "2"
//      req.header("Accept");
//      req.json();              // body ko Json me
//      req.param("id");         // route param (Router set karta hai)
//      req.cookie("session");
//
//  raw text ka format (RFC 7230):
//      GET /user/42?page=2 HTTP/1.1\r\n
//      Host: example.com\r\n
//      Accept: application/json\r\n
//      \r\n
//      (body)
// ============================================================

// Bad HTTP text (Request::parse).
class HttpError : public std::runtime_error {
public:
    explicit HttpError(const std::string& what) : std::runtime_error(what) {}
};

class Request {
private:
    std::string method_ = "GET";
    std::string path_ = "/";
    std::string rawPath_ = "/";
    std::string queryString_;
    std::string protocol_ = "HTTP/1.1";
    std::vector<std::pair<std::string, std::string>> headers_;   // original case, order
    std::string body_;
    std::map<std::string, std::string> query_;
    std::map<std::string, std::string> cookies_;
    std::map<std::string, std::string> params_;                  // route params
    std::map<std::string, std::string> attributes_;              // middleware ke liye
    std::string remoteAddress_;
    int remotePort_ = 0;
    bool secure_ = false;

    void parseQueryIntoMap();
    void parseCookies();

public:
    Request();

    // ---- construction / parsing ----
    static Request create(const std::string& method, const std::string& path);
    static Request parse(const std::string& raw);              // throws HttpError
    static bool tryParse(const std::string& raw, Request& out);
    static bool isValid(const std::string& raw);

    // ---- url helpers ----
    static std::string urlEncode(const std::string& text);
    static std::string urlDecode(const std::string& text);
    static std::map<std::string, std::string> parseQueryString(const std::string& text);
    static std::string buildQueryString(const std::map<std::string, std::string>& values);

    // ---- method ----
    const std::string& method() const;
    Request& setMethod(const std::string& method);
    bool isMethod(const std::string& method) const;            // case-insensitive
    bool isGet() const;
    bool isPost() const;
    bool isPut() const;
    bool isPatch() const;
    bool isDelete() const;
    bool isHead() const;
    bool isOptions() const;

    // ---- path / query string ----
    const std::string& path() const;                          // decoded
    Request& setPath(const std::string& path);
    const std::string& rawPath() const;
    const std::string& queryString() const;
    Request& setQueryString(const std::string& text);
    const std::string& uri() const;                           // path + "?" + query
    std::string url() const;                                  // scheme://host + uri
    std::string scheme() const;                               // "http" / "https"
    std::string host() const;                                 // Host header (host:port)
    std::string hostName() const;                             // host without port
    int port() const;                                         // Host header ka port, else 80/443
    const std::string& protocol() const;                      // "HTTP/1.1"
    Request& setProtocol(const std::string& protocol);
    bool isSecure() const;
    Request& setSecure(bool on);
    std::string baseUrl() const;                              // scheme://host

    // ---- query parameters ----
    const std::map<std::string, std::string>& query() const;
    bool hasQuery(const std::string& name) const;
    std::string queryParam(const std::string& name, const std::string& defaultValue = "") const;
    int queryInt(const std::string& name, int defaultValue = 0) const;
    double queryDouble(const std::string& name, double defaultValue = 0.0) const;
    bool queryBool(const std::string& name, bool defaultValue = false) const;
    Request& setQueryParam(const std::string& name, const std::string& value);
    Request& removeQueryParam(const std::string& name);
    std::size_t queryCount() const;

    // ---- headers ----
    bool hasHeader(const std::string& name) const;
    std::string header(const std::string& name, const std::string& defaultValue = "") const;
    int headerInt(const std::string& name, int defaultValue = 0) const;
    Request& setHeader(const std::string& name, const std::string& value);
    Request& addHeader(const std::string& name, const std::string& value);
    Request& removeHeader(const std::string& name);
    std::map<std::string, std::string> headers() const;
    std::vector<std::string> headerNames() const;
    std::size_t headerCount() const;
    std::string contentType() const;
    std::size_t contentLength() const;
    std::string userAgent() const;
    std::string referer() const;
    std::string accept() const;
    std::string authorization() const;
    bool hasAuthorization() const;
    std::string bearerToken() const;
    bool basicAuth(std::string& user, std::string& password) const;

    // ---- body ----
    const std::string& body() const;
    Request& setBody(const std::string& body);
    std::size_t bodySize() const;
    bool hasBody() const;
    bool isJson() const;
    bool isForm() const;
    bool isMultipart() const;
    Json json() const;                                        // throws on bad json
    bool tryJson(Json& out) const;
    std::map<std::string, std::string> form() const;
    std::string formParam(const std::string& name, const std::string& defaultValue = "") const;

    // ---- cookies ----
    bool hasCookie(const std::string& name) const;
    std::string cookie(const std::string& name, const std::string& defaultValue = "") const;
    const std::map<std::string, std::string>& cookies() const;
    Request& setCookie(const std::string& name, const std::string& value);
    Request& removeCookie(const std::string& name);

    // ---- route parameters (Router fills these) ----
    bool hasParam(const std::string& name) const;
    std::string param(const std::string& name, const std::string& defaultValue = "") const;
    int paramInt(const std::string& name, int defaultValue = 0) const;
    Request& setParam(const std::string& name, const std::string& value);
    Request& setParams(const std::map<std::string, std::string>& params);
    const std::map<std::string, std::string>& params() const;

    // ---- attributes (middleware apna data rakh sakta hai) ----
    bool hasAttribute(const std::string& name) const;
    std::string attribute(const std::string& name, const std::string& defaultValue = "") const;
    Request& setAttribute(const std::string& name, const std::string& value);
    Request& removeAttribute(const std::string& name);
    const std::map<std::string, std::string>& attributes() const;

    // ---- client info ----
    const std::string& remoteAddress() const;
    Request& setRemoteAddress(const std::string& address);
    int remotePort() const;
    Request& setRemotePort(int port);

    // ---- misc ----
    bool isAjax() const;                                      // X-Requested-With: XMLHttpRequest
    bool wantsJson() const;                                   // Accept me application/json
    bool accepts(const std::string& type) const;
    std::vector<std::string> segments() const;                // "/a/b" -> {"a", "b"}
    std::string segment(std::size_t index, const std::string& defaultValue = "") const;
    std::size_t segmentCount() const;
    std::string toRaw() const;                                // wapas HTTP text
    std::string toString() const;
    Request& clear();

    bool operator==(const Request& other) const;
    bool operator!=(const Request& other) const;
};

} // namespace Http
} // namespace nova
