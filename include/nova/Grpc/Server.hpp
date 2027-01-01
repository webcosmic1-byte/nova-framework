#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <nova/Grpc/Service.hpp>
#include <nova/Http/Http2.hpp>

namespace nova {
namespace Grpc {

// ============================================================
//  nova::Grpc::ServerConnection — ek HTTP/2 connection ka gRPC side
//
//  Transport se azaad: bytes `feed()` me do, jo bhejna hai wo `emit`
//  callback se bahar aata hai (bilkul Http2::ServerSession jaisa).
//
//  HTTP/2 layer wahi hai jo nova::Http::Http2 deta hai — frame codec,
//  HPACK, SETTINGS/PING/WINDOW_UPDATE ka handling. gRPC ka apna hissa
//  sirf ye hai:
//
//      client -> HEADERS (:path=/pkg.Service/Method) + DATA (framed bytes)
//      server -> HEADERS (:status 200, content-type: application/grpc)
//                DATA    (framed response, sirf tab jab status OK ho)
//                HEADERS (grpc-status, grpc-message) + END_STREAM  <- trailers
//
//  Http2::ServerSession se seedha kyun nahi? Kyunki wo response ko ek hi
//  Http::Response me bhejta hai (body + content-length), trailers ke liye
//  jagah nahi hoti. gRPC ko trailers chahiye, isliye yaha frames seedhe
//  banaye jaate hain.
//
//  Usage (socket ke bina, test me):
//      nova::Grpc::ServerConnection conn(registry, [&](const std::string& b) {
//          wire += b;
//      });
//      conn.start();
//      conn.feed(preface + settingsFrame + headersFrame + dataFrame);
// ============================================================
class ServerConnection {
public:
    using Emit = std::function<void(const std::string&)>;

    ServerConnection(const Registry& registry, Emit emit);

    // apna SETTINGS bhejo (client ke preface ke baad)
    void start();

    // client se aaye bytes (24-byte preface ke saath)
    void feed(const std::string& bytes);

    bool prefaceSeen() const { return prefaceDone_; }
    bool failed() const { return failed_; }
    std::size_t requestCount() const { return requestCount_; }

    // GOAWAY bhejo (connection band)
    void shutdown();

private:
    struct StreamState {
        std::string headerBlock;
        std::string body;
        // header block jis order me aaya usi order me decode hote hi yahan rakha jata hai
        std::vector<Http::Hpack::HeaderField> fields;
        bool gotHeaders = false;
        bool decoded = false;      // HPACK block decode ho chuka (arrival order me)
        bool endStream = false;
        bool responded = false;
        bool refused = false;      // MAX_CONCURRENT_STREAMS se zyada -> RST_STREAM
    };

    const Registry& registry_;
    Emit emit_;
    Http::Hpack::Decoder decoder_;
    Http::Hpack::Encoder encoder_;

    std::string in_;
    std::map<std::uint32_t, StreamState> streams_;

    std::uint32_t pendingContinuationStream_ = 0;
    std::uint32_t lastStreamId_ = 0;
    std::size_t requestCount_ = 0;
    bool prefaceDone_ = false;
    bool started_ = false;
    bool failed_ = false;
    bool goawaySent_ = false;

    void onFrame(const Http::Http2::Frame& f);
    void onHeaders(const Http::Http2::Frame& f);
    void onData(const Http::Http2::Frame& f);
    void onContinuation(const Http::Http2::Frame& f);
    void onSettings(const Http::Http2::Frame& f);
    void onPing(const Http::Http2::Frame& f);

    void dispatch(std::uint32_t streamId);
    // header block poora aaya (END_HEADERS) — turant, arrival order me decode karo
    void finishHeaderBlock(std::uint32_t streamId);
    void sendStatus(std::uint32_t streamId, const Status& status, const std::string& payload);
    void send(std::uint32_t streamId, std::uint8_t type, std::uint8_t flags, const std::string& payload);
    void fail(std::uint32_t errorCode, const std::string& debug);
};

// ============================================================
//  nova::Grpc::Server — TCP par sunta hai, har connection ko
//                        ServerConnection se chalata hai
//
//  Usage:
//      nova::Grpc::Server server;
//      server.registry().addMethod("/nova.echo.Echo/Say", handler);
//      if (!server.listen("127.0.0.1", 0)) return 1;   // port 0 = OS se
//      const int port = server.port();                  // ephemeral port
//      ...
//      server.stop();
//
//  Blocking socket + thread per connection. TLS nahi (h2c, prior knowledge)
//  — wahi jo nova::Http::Http2 karta hai.
// ============================================================
class Server {
public:
    Server();
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    Registry& registry() { return registry_; }
    const Registry& registry() const { return registry_; }

    // bind + listen + accept thread shuru. port 0 = ephemeral.
    // fail par false aur lastError() me wajah.
    bool listen(const std::string& host = "127.0.0.1", int port = 0);

    int port() const { return port_; }
    bool running() const { return running_.load(); }
    std::size_t connectionCount() const { return connections_.load(); }
    const std::string& lastError() const { return lastError_; }

    // accept thread + saare connection threads band karo
    void stop();

private:
    Registry registry_;
    std::string lastError_;

    long long listenFd_ = -1;
    int port_ = 0;
    std::atomic<bool> running_{false};
    std::atomic<std::size_t> connections_{0};
    std::vector<long long> clientFds_;
    std::vector<std::thread> threads_;
    std::thread acceptThread_;
    std::mutex mutex_;

    void acceptLoop();
    void serveClient(long long fd);
};

} // namespace Grpc
} // namespace nova
