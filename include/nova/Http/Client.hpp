#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Http {

// ============================================================
//  nova::Http::Client — bahar ki API ko call karne ka client
//  (Laravel ke Http facade jaisa)
//
//  Usage:
//      nova::Http::Client client("https://api.example.com");
//      client.withToken("abc123").timeout(5);
//
//      nova::Http::ClientResponse res = client.get("/users/42");
//      if (res.ok()) {
//          nova::Json user = res.json();
//      }
//
//      client.post("/users", {{"name", "nova"}});
//
//  https + TLS verification default ON hai (verifyTls(false) se band).
//  Andar ki HTTP library user ko dikhti nahi (private implementation).
// ============================================================

// ============================================================
//  CookieJar — requests ke beech cookies yaad rakhta hai
// ============================================================
class CookieJar {
public:
    CookieJar();

    void set(const std::string& name, const std::string& value);
    // response ke Set-Cookie headers se cookies chuno
    void storeFromResponse(const std::map<std::string, std::string>& headers);
    // ek hi naam ke kai headers (jaise kai Set-Cookie) — order/duplicate bane rehte hain
    void storeFromResponse(const std::vector<std::pair<std::string, std::string>>& headers);
    // "a=1; b=2" (khali = koi cookie nahi)
    std::string header() const;
    bool has(const std::string& name) const;
    std::string get(const std::string& name, const std::string& defaultValue = "") const;
    std::size_t size() const;
    const std::map<std::string, std::string>& cookies() const;
    void clear();

private:
    void storeCookieText(const std::string& value);   // ek Set-Cookie value parse karo
    std::map<std::string, std::string> cookies_;
};

// multipart upload ka ek part
struct MultipartPart {
    std::string name;
    std::string filename;      // khali = normal form field (file nahi)
    std::string contentType;
    std::string data;
};

class ClientResponse {
public:
    ClientResponse() = default;

    int status() const;                       // HTTP status (0 = transport error)
    bool ok() const;                          // 200..299
    bool isSuccessful() const;
    bool failed() const;                      // transport error ya 4xx/5xx
    bool hasError() const;                    // transport level error (connection, timeout...)

    const std::string& body() const;
    const std::string& error() const;         // error text (khali = koi error nahi)

    std::string header(const std::string& name, const std::string& defaultValue = "") const;
    const std::map<std::string, std::string>& headers() const;
    // original headers (duplicates ke saath, jaise do Set-Cookie)
    const std::vector<std::pair<std::string, std::string>>& rawHeaders() const;
    // ek naam ke saare values (multi-value headers ke liye)
    std::vector<std::string> headerValues(const std::string& name) const;

    Json json() const;                        // body ko Json (throws on bad json)
    bool tryJson(Json& out) const;

private:
    friend class Client;
    int status_ = 0;
    std::string body_;
    std::string error_;
    std::map<std::string, std::string> headers_;
    std::vector<std::pair<std::string, std::string>> rawHeaders_;
};

class Client {
public:
    explicit Client(const std::string& baseUrl = "");

    Client& setBaseUrl(const std::string& url);
    const std::string& baseUrl() const;

    Client& withHeader(const std::string& name, const std::string& value);
    Client& withToken(const std::string& token);                     // Authorization: Bearer <token>
    Client& withBasicAuth(const std::string& user, const std::string& password);

    Client& timeout(int seconds);                                    // read timeout
    // 5xx / connection error par retry: kitni baar + backoff (ms, linear)
    Client& retry(int count, int backoffMs = 100);
    Client& proxy(const std::string& host, int port = 8080);
    Client& keepAlive(bool on);                                      // connection reuse
    Client& cookieJar(CookieJar* jar);                               // cookies persist
    Client& connectTimeout(int seconds);
    Client& verifyTls(bool on);                                      // default true
    Client& followRedirects(bool on);                                // default true

    // ---- requests ----
    ClientResponse get(const std::string& path,
                       const std::map<std::string, std::string>& query = {});
    ClientResponse head(const std::string& path);
    ClientResponse post(const std::string& path, const Json& body);
    ClientResponse put(const std::string& path, const Json& body);
    ClientResponse patch(const std::string& path, const Json& body);
    ClientResponse del(const std::string& path);

    ClientResponse request(const std::string& method, const std::string& path,
                           const std::string& body = "", const std::string& contentType = "");

    // ---- multipart/form-data upload ----
    ClientResponse postMultipart(const std::string& path, const std::vector<MultipartPart>& parts);
    // boundary ke saath poora multipart body banao (boundary bahar milta hai)
    static std::string buildMultipartBody(const std::vector<MultipartPart>& parts,
                                          const std::string& boundary);

    // ---- streaming download: har tukda sink me jaata hai ----
    // sink false return kare to download rok do
    ClientResponse download(const std::string& path,
                            const std::function<bool(const char*, std::size_t)>& sink);

    // ---- streaming POST: jawab ka body aate-aate sink me jaata hai ----
    // SSE (chatStream) isi ke upar chalta hai. `headers` is call ke extra
    // headers hain (Content-Type na do to application/json laga jata hai).
    // sink false bole to transfer wahin band — status/headers phir bhi bhar
    // jate hain aur error() khali rehta hai (aadha padha jawab error nahi hai).
    ClientResponse postStream(const std::string& path, const std::string& body,
                              const std::map<std::string, std::string>& headers,
                              const std::function<bool(const char*, std::size_t)>& sink);

    // wahi streaming kisi bhi method ke liye (GET/POST/PUT/PATCH/DELETE)
    ClientResponse requestStream(const std::string& method, const std::string& path,
                                 const std::string& body,
                                 const std::map<std::string, std::string>& headers,
                                 const std::function<bool(const char*, std::size_t)>& sink);

private:
    ClientResponse send(const std::string& method, const std::string& path,
                        const std::string& body, const std::string& contentType);
    ClientResponse sendOnce(const std::string& method, const std::string& path,
                            const std::string& body, const std::string& contentType);

    std::string baseUrl_;
    std::map<std::string, std::string> headers_;
    int timeout_ = 10;
    int connectTimeout_ = 10;
    bool verifyTls_ = true;
    bool followRedirects_ = true;
    int retryCount_ = 0;
    int retryBackoffMs_ = 100;
    std::string proxyHost_;
    int proxyPort_ = 8080;
    bool keepAlive_ = false;
    std::string keepAliveOrigin_;
    std::shared_ptr<void> keepAliveClient_;      // httplib::Client (chhupa hua)
    CookieJar* cookieJar_ = nullptr;
};

} // namespace Http
} // namespace nova
