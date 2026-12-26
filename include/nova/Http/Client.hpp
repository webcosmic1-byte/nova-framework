#pragma once

#include <cstddef>
#include <map>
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

    Json json() const;                        // body ko Json (throws on bad json)
    bool tryJson(Json& out) const;

private:
    friend class Client;
    int status_ = 0;
    std::string body_;
    std::string error_;
    std::map<std::string, std::string> headers_;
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

private:
    ClientResponse send(const std::string& method, const std::string& path,
                        const std::string& body, const std::string& contentType);

    std::string baseUrl_;
    std::map<std::string, std::string> headers_;
    int timeout_ = 10;
    int connectTimeout_ = 10;
    bool verifyTls_ = true;
    bool followRedirects_ = true;
};

} // namespace Http
} // namespace nova
