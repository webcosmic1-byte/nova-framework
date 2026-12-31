#pragma once

// ============================================================
//  nova::Ai::Transport — network layer ka chhota interface
//
//  Client isi ke through baat karta hai. Default HttpTransport
//  nova::Http::Client (cpp-httplib) use karta hai. Tests (ya koi bhi
//  offline/ mock setup) apna Transport laga sakta hai:
//
//      class FakeTransport : public nova::Ai::Transport {
//          nova::Ai::TransportResponse send(const nova::Ai::TransportRequest& req) override;
//      };
//      client.setTransport(std::make_shared<FakeTransport>());
//
//  Isi wajah se poora AI module bina internet ke test ho jaata hai.
// ============================================================

#include <cstddef>
#include <functional>
#include <map>
#include <string>

namespace nova {
namespace Ai {

// ============================================================
//  TransportRequest — ek HTTP call (full URL ke saath)
// ============================================================
struct TransportRequest {
    std::string method = "POST";
    std::string url;                                 // poora URL (base + path)
    std::map<std::string, std::string> headers;
    std::string body;
    int timeoutSeconds = 60;

    std::string header(const std::string& name, const std::string& defaultValue = "") const;
};

// ============================================================
//  TransportResponse — jawab (status 0 = transport hi fail)
// ============================================================
struct TransportResponse {
    int status = 0;
    std::string body;
    std::map<std::string, std::string> headers;
    std::string error;                               // network/transport error text

    bool ok() const { return status >= 200 && status < 300; }
    bool transportFailed() const { return status == 0; }
    std::string header(const std::string& name, const std::string& defaultValue = "") const;
};

// ============================================================
//  Transport — base class
//
//  send()        -> poora jawab ek saath
//  sendStream()  -> body ke tukde sink me; sink false bole to rok do
//                   (default: send() karke poora body ek tukde ki tarah)
// ============================================================
class Transport {
public:
    using ChunkSink = std::function<bool(const char* data, std::size_t length)>;

    virtual ~Transport() = default;

    virtual TransportResponse send(const TransportRequest& request) = 0;

    virtual TransportResponse sendStream(const TransportRequest& request, const ChunkSink& sink);
};

// ============================================================
//  HttpTransport — asli network (nova::Http::Client ke upar)
// ============================================================
class HttpTransport : public Transport {
public:
    explicit HttpTransport(bool verifyTls = true) : verifyTls_(verifyTls) {}

    TransportResponse send(const TransportRequest& request) override;

    // POST par asli streaming: jawab ke tukde aate-aate sink me jate hain
    // (SSE deltas turant). Baaki methods ke liye purana fallback chalta hai.
    TransportResponse sendStream(const TransportRequest& request, const ChunkSink& sink) override;

    bool verifyTls() const { return verifyTls_; }
    void setVerifyTls(bool on) { verifyTls_ = on; }

private:
    bool verifyTls_ = true;
};

} // namespace Ai
} // namespace nova
