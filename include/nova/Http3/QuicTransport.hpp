#pragma once

// ============================================================
//  nova::Http3::QuicServer / QuicClient — asli QUIC transport
//
//  Upar wali layer (Varint / Frame / Qpack / Message) sirf HTTP/3 ka
//  protocol hai. Ye file usi ke neeche ek ASLI QUIC (RFC 9000) transport
//  laga deti hai — picoquic + picotls (dono MIT).
//
//  Kya hota hai:
//      QuicServer  UDP par bind karta hai, TLS 1.3 handshake karta hai,
//                  stream par aayi HEADERS (QPACK) ko decode karke
//                  Http::Request banata hai, handler chalata hai, aur
//                  response ke HEADERS (+ DATA) wapas bhejta hai.
//      QuicClient  host:port par QUIC connection banata hai, request ke
//                  HEADERS (+ DATA) bhejta hai aur response padhta hai.
//
//  Ye dono ek hi chhoti event loop par chalte hain — picoquic
//  non-blocking hai, uska "packet loop" hi select()/socket loop hai.
//
//  Build: CMake option NOVA_ENABLE_HTTP3 (default ON). Wo off ho / picoquic
//  fetch na ho paye to quicAvailable() false rehta hai aur dono classes
//  saaf error deti hain (koi crash nahi). Details docs/http3.md me.
//
//  Usage (loopback):
//      nova::Http3::QuicServer server;
//      server.listen("127.0.0.1", 0, certFile, keyFile,
//                    [](const nova::Http::Request& req) {
//                        return nova::Http::Response().setStatus(200).setBody("hello");
//                    });
//      server.start();                       // background thread
//      nova::Http3::QuicClient client;
//      nova::Http::Response res;
//      client.request("127.0.0.1", server.port(),
//                     nova::Http::Request::create("GET", "/"), res);
//      server.stop();
// ============================================================

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>

namespace nova {
namespace Http3 {

// Is build me asli QUIC transport (picoquic) hai ya nahi.
// NOVA_HAS_HTTP3 -> true. Nahi to QuicServer/QuicClient stubs hain.
bool quicAvailable();

// ============================================================
//  QuicServer — picoquic server, ek UDP port par
// ============================================================
class QuicServer {
public:
    // Handler request leta hai aur response return karta hai.
    using Handler = std::function<nova::Http::Response(const nova::Http::Request&)>;

    QuicServer();
    ~QuicServer();
    QuicServer(const QuicServer&) = delete;
    QuicServer& operator=(const QuicServer&) = delete;

    // address = "127.0.0.1" (ya "::1"). port = 0 -> OS se ephemeral port
    // (test ke liye), production me asli port do. certFile/keyFile PEM me
    // (TLS 1.3 — ECDSA P-256 ya Ed25519, kyunki picotls ka minicrypto
    // backend hai).
    bool listen(const std::string& address, std::uint16_t port,
                const std::string& certFile, const std::string& keyFile,
                Handler handler);

    // Jo port actually bind hua (port=0 dene par ye kaam aata hai).
    std::uint16_t port() const;

    // Packet loop background thread me chalao / roko.
    bool start();
    void stop();
    bool running() const;

    // Kitne request handle hue.
    std::size_t requestsHandled() const;

    // Aakhri error (listen/start fail hone par).
    const std::string& lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ============================================================
//  QuicClient — picoquic client, ek request/response
// ============================================================
class QuicClient {
public:
    QuicClient();
    ~QuicClient();
    QuicClient(const QuicClient&) = delete;
    QuicClient& operator=(const QuicClient&) = delete;

    // Certificate verify karo ya nahi. Loopback test ke liye default false
    // (self-signed cert), production me true kar dena.
    void setVerify(bool verify);

    // Blocking: connect + request bhejo + response lo, timeoutMs ke andar.
    // true = poora response mil gaya. Har call ek naya QUIC connection
    // banati hai (HTTP/3 me har request apne stream par hoti hai).
    bool request(const std::string& host, std::uint16_t port,
                 const nova::Http::Request& req, nova::Http::Response& out,
                 int timeoutMs = 5000);

    // Connection ready hua tha?
    bool connected() const;

    // Aakhri error (resolve/connect/timeout).
    const std::string& lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace Http3
} // namespace nova
