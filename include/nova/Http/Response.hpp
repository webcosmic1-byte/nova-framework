#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <nova/Http/Cookie.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Http {

// ============================================================
//  nova::Http::Response — one outgoing HTTP response
//
//  Usage:
//      nova::Http::Response res = nova::Http::Response::json({{"ok", true}});
//      res.setCookie("session", "abc").setHeader("X-Powered-By", "nova");
//      res.toString();   // "HTTP/1.1 200 OK\r\nContent-Type: application/json...\r\n\r\n{...}"
//
//  Factories: ok, created, noContent, redirect, notFound, badRequest,
//             unauthorized, forbidden, serverError, json, html, text, ...
// ============================================================

// Common status codes — Http::Status::OK, Http::Status::NotFound, ...
namespace Status {
constexpr int Continue = 100;
constexpr int SwitchingProtocols = 101;
constexpr int OK = 200;
constexpr int Created = 201;
constexpr int Accepted = 202;
constexpr int NoContent = 204;
constexpr int PartialContent = 206;
constexpr int MovedPermanently = 301;
constexpr int Found = 302;
constexpr int SeeOther = 303;
constexpr int NotModified = 304;
constexpr int TemporaryRedirect = 307;
constexpr int PermanentRedirect = 308;
constexpr int BadRequest = 400;
constexpr int Unauthorized = 401;
constexpr int Forbidden = 403;
constexpr int NotFound = 404;
constexpr int MethodNotAllowed = 405;
constexpr int NotAcceptable = 406;
constexpr int Conflict = 409;
constexpr int UnsupportedMediaType = 415;
constexpr int Gone = 410;
constexpr int UnprocessableEntity = 422;
constexpr int TooManyRequests = 429;
constexpr int InternalServerError = 500;
constexpr int NotImplemented = 501;
constexpr int BadGateway = 502;
constexpr int ServiceUnavailable = 503;
constexpr int GatewayTimeout = 504;
} // namespace Status

class ChunkWriter;

class Response {
private:
    int status_ = 200;
    std::string protocol_ = "HTTP/1.1";
    std::vector<std::pair<std::string, std::string>> headers_;
    std::string body_;
    std::vector<Cookie> cookies_;
    using ChunkCallback = std::function<void(ChunkWriter&)>;
    ChunkCallback chunkCallback_;          // streaming response ka writer

public:
    // ---- construction ----
    Response();
    explicit Response(int status);
    Response(int status, const std::string& body);

    // ---- factories: 2xx ----
    static Response ok(const std::string& body = "");
    static Response created(const std::string& body = "");
    static Response accepted(const std::string& body = "");
    static Response noContent();
    static Response empty(int status);

    // ---- factories: 3xx ----
    static Response redirect(const std::string& url, int status = 302);
    static Response movedPermanently(const std::string& url);
    static Response found(const std::string& url);
    static Response seeOther(const std::string& url);
    static Response temporaryRedirect(const std::string& url);
    static Response permanentRedirect(const std::string& url);
    static Response notModified();

    // ---- factories: 4xx ----
    static Response badRequest(const std::string& message = "Bad Request");
    static Response unauthorized(const std::string& message = "Unauthorized");
    static Response forbidden(const std::string& message = "Forbidden");
    static Response notFound(const std::string& message = "Not Found");
    static Response methodNotAllowed(const std::string& message = "Method Not Allowed");
    static Response conflict(const std::string& message = "Conflict");
    static Response unprocessable(const std::string& message = "Unprocessable Entity");
    static Response tooManyRequests(const std::string& message = "Too Many Requests");

    // ---- factories: 5xx ----
    static Response serverError(const std::string& message = "Internal Server Error");
    static Response notImplemented(const std::string& message = "Not Implemented");
    static Response badGateway(const std::string& message = "Bad Gateway");
    static Response serviceUnavailable(const std::string& message = "Service Unavailable");
    static Response gatewayTimeout(const std::string& message = "Gateway Timeout");

    // ---- factories: any status / content type ----
    static Response error(int status, const std::string& message = "");
    static Response html(const std::string& body, int status = 200);
    static Response text(const std::string& body, int status = 200);
    static Response json(const Json& data, int status = 200);
    static Response jsonError(int status, const std::string& message);

    // ---- status ----
    int status() const;
    Response& setStatus(int status);
    std::string statusText() const;
    std::string statusLine() const;                       // "HTTP/1.1 200 OK"
    static std::string statusTextFor(int status);         // "Not Found"
    static bool isValidStatus(int status);                // 100..599
    bool isOk() const;
    bool isInformational() const;                         // 1xx
    bool isSuccessful() const;                            // 2xx
    bool isRedirection() const;                           // 3xx
    bool isClientError() const;                           // 4xx
    bool isServerError() const;                           // 5xx
    bool isError() const;                                 // 4xx / 5xx
    int statusClass() const;                              // 2 for 2xx

    // ---- protocol ----
    const std::string& protocol() const;
    Response& setProtocol(const std::string& protocol);

    // ---- headers ----
    Response& setHeader(const std::string& name, const std::string& value);
    Response& addHeader(const std::string& name, const std::string& value);
    Response& removeHeader(const std::string& name);
    bool hasHeader(const std::string& name) const;
    std::string header(const std::string& name, const std::string& defaultValue = "") const;
    std::map<std::string, std::string> headers() const;
    std::vector<std::string> headerNames() const;
    std::size_t headerCount() const;

    Response& setContentType(const std::string& type);
    std::string contentType() const;
    Response& setContentLength(std::size_t length);
    Response& setLocation(const std::string& url);
    std::string location() const;
    Response& setAllow(const std::vector<std::string>& methods);
    Response& setCacheControl(const std::string& value);
    std::string cacheControl() const;
    Response& setEtag(const std::string& etag);
    std::string etag() const;
    Response& setServer(const std::string& name);
    Response& setConnection(const std::string& value);
    Response& setDateNow();                               // aaj ki Date header

    // ---- body ----
    const std::string& body() const;
    Response& setBody(const std::string& body);
    Response& appendBody(const std::string& text);
    Response& clearBody();
    std::size_t bodySize() const;
    bool hasBody() const;
    Response& setHtml(const std::string& html);
    Response& setText(const std::string& text);
    Response& setJson(const Json& data);
    Json json() const;                                    // body ko Json me (throws)
    bool isJson() const;                                  // Content-Type application/json

    // ---- cookies ----
    Response& setCookie(const Cookie& cookie);
    Response& setCookie(const std::string& name, const std::string& value);
    Response& removeCookie(const std::string& name);      // expired Set-Cookie (Path=/)
    Response& removeCookie(const std::string& name, const std::string& path,
                           const std::string& domain = "");
    bool hasCookie(const std::string& name) const;
    bool hasCookie(const std::string& name, const std::string& path,
                   const std::string& domain = "") const;
    const std::vector<Cookie>& cookies() const;
    Response& clearCookies();
    std::vector<std::string> cookieHeaders() const;       // har cookie ka Set-Cookie line

    // ---- streaming / chunked ----
    // handler body tukdon me likh sakta hai; Server Transfer-Encoding: chunked ke saath bhejta hai
    Response& setChunked(ChunkCallback callback);
    bool isChunked() const;
    const ChunkCallback& chunkCallback() const;
    // SSE ke headers: text/event-stream + no-cache + X-Accel-Buffering: no
    Response& setSseHeaders();

    // ---- serialisation ----
    std::string toRaw() const;                            // poora HTTP response text
    std::string toString() const;
    Response& clear();

    bool operator==(const Response& other) const;
    bool operator!=(const Response& other) const;
};

} // namespace Http
} // namespace nova
