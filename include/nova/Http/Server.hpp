#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/WebSocket.hpp>

namespace nova {

// ============================================================
//  nova::Server — HTTP/1.1 + HTTPS + WebSocket server
//
//  Usage:
//      nova::Router router;
//      router.get("/hello", [](const nova::Http::Request&, nova::Http::Response& res) {
//          res.setBody("hi");
//      });
//
//      nova::Server server(router);
//      server.setHost("127.0.0.1").setPort(8080);
//      server.startAsync();          // background thread me
//      // ... browser se http://127.0.0.1:8080/hello kholo
//      server.stop();
//
//  start()       -> blocking (event loop)
//  startAsync()  -> thread me chala do, turant wapas
//  stop()        -> loop band
//  process(req)  -> bina socket ke ek request ka response (tests ke liye)
//
//  Concurrency: ek poll()-based event loop + worker thread pool.
//  Hazaron (default 4096) connections ek saath khule reh sakte hain:
//      server.setThreads(8).setMaxConnections(10000);
//
//  HTTPS:
//      server.setCertificate("cert.pem", "key.pem");   // ab https://
//
//  WebSocket:
//      server.onWebSocket("/chat", [](nova::WebSocketConnection& ws,
//                                     const nova::Http::Request& req) {
//          ws.setOnMessage([&ws](const nova::WebSocketMessage& msg) {
//              ws.sendText("echo: " + msg.data);
//          });
//      });
// ============================================================
class Server {
public:
    using Handler = std::function<void(const Http::Request&, Http::Response&)>;
    using WebSocketHandler = std::function<void(WebSocketConnection&, const Http::Request&)>;

    Server();
    explicit Server(Router& router);
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // ---- config (chainable) ----
    Server& setHost(const std::string& host);          // "127.0.0.1" (default), "0.0.0.0" = sab
    Server& setPort(int port);                         // 0 = OS koi khali port de dega
    Server& setBacklog(int backlog);                   // listen queue (default 128)
    Server& setTimeout(int seconds);                   // idle timeout (default 30)
    Server& setMaxBodySize(std::size_t bytes);         // default 8 MB
    Server& setRouter(Router& router);
    Server& onRequest(Handler handler);                // router ki jagah apna handler
    Server& setServerHeader(const std::string& name);  // "Server:" header (default "nova")

    // ---- concurrency (hazaron connections) ----
    Server& setThreads(std::size_t count);             // worker threads (0 = auto: CPU cores, kam se kam 4)
    Server& setMaxConnections(std::size_t count);      // ek saath kitne connections (default 4096)
    std::size_t threadCount() const;
    std::size_t maxConnections() const;

    // ---- HTTP/1.1 keep-alive (persistent connections) ----
    // default ON: HTTP/1.1 request bina `Connection: close` ke aaye to connection
    // khula rehta hai (HTTP/1.0 me sirf tab jab client `Connection: keep-alive` bheje).
    Server& setKeepAlive(bool enabled);                // false = har response ke baad band
    Server& setKeepAliveMaxRequests(std::size_t count); // ek connection par max requests (0 = unlimited, default 100)
    Server& setKeepAliveTimeout(int seconds);          // idle keep-alive timeout (0 = setTimeout() wala)
    bool keepAlive() const;
    std::size_t keepAliveMaxRequests() const;
    int keepAliveTimeout() const;
    std::size_t activeConnections() const;             // abhi kitne khule hain

    // ---- HTTPS (TLS) ----
    Server& setCertificate(const std::string& certFile, const std::string& keyFile);
    bool isTls() const;
    std::string tlsError() const;

    // ---- WebSocket ----
    // path "" ya "*" = har path par websocket upgrade allow
    Server& onWebSocket(const std::string& path, WebSocketHandler handler);

    // ---- lifecycle ----
    bool start();                                      // blocking
    bool startAsync();                                 // thread me
    void stop();
    // accept band karke in-flight requests ko drain karo (max drainTimeoutMs), phir wait()
    // return true = sab connections drain ho gaye
    bool shutdown(int drainTimeoutMs = 2000);
    bool isRunning() const;
    void wait();                                       // background thread join

    // ---- info ----
    const std::string& host() const;
    int port() const;                                  // jo config kiya (0 = auto)
    int boundPort() const;                             // asli port bind hone ke baad
    std::string address() const;                       // "http://127.0.0.1:8080" ya https://...
    std::size_t requestCount() const;
    std::size_t connectionCount() const;
    std::string lastError() const;

    // ---- bina socket ke ----
    Http::Response process(const Http::Request& request) const;
    Http::Response process(Http::Request& request) const;

private:
    struct Conn;                                        // ek connection (Server.cpp me)
    struct Loop;                                        // event loop state (Server.cpp me)
    struct TlsState;                                    // OpenSSL context (Server.cpp me)

    void acceptLoop();
    void acceptNew(std::intptr_t listenFd);
    void onReadable(const std::shared_ptr<Conn>& c);
    void onWritable(const std::shared_ptr<Conn>& c);
    void processInput(const std::shared_ptr<Conn>& c);
    void maybeProcessPendingInput(const std::shared_ptr<Conn>& c);
    void handleRequest(const std::shared_ptr<Conn>& c, const std::string& raw);
    void handleUpgrade(const std::shared_ptr<Conn>& c, const Http::Request& request,
                       const WebSocketHandler& handler);
    void processWebSocketFrames(const std::shared_ptr<Conn>& c);
    void dispatchWsMessage(const std::shared_ptr<Conn>& c, const WebSocketMessage& msg);
    void notifyWsClose(const std::shared_ptr<Conn>& c, int code, const std::string& reason);
    void closeConn(const std::shared_ptr<Conn>& c);
    void checkTimeouts();
    void queueOutput(const std::shared_ptr<Conn>& c, const std::string& bytes);
    void rejectRequest(const std::shared_ptr<Conn>& c, int status, const std::string& message);
    bool wantWrite(const Conn& c) const;
    WebSocketHandler* findWsHandler(const std::string& path);
    void setLastError(const std::string& text);

    std::string host_ = "127.0.0.1";
    int port_ = 8080;
    int backlog_ = 1024;
    int timeout_ = 30;
    std::size_t maxBodySize_ = 8u * 1024u * 1024u;
    std::size_t threads_ = 0;                          // 0 = auto
    std::size_t maxConnections_ = 4096;
    bool keepAlive_ = true;                            // HTTP/1.1 persistent connections
    std::size_t keepAliveMaxRequests_ = 100;           // 0 = unlimited
    int keepAliveTimeout_ = 5;                         // seconds (0 = timeout_ hi lagu)
    Router* router_ = nullptr;
    Handler handler_;
    std::string serverHeader_ = "nova";

    void applyEnvDefaults();   // NOVA_HOST / NOVA_PORT / ... (.env) se defaults

    std::string certFile_;
    std::string keyFile_;
    bool tlsRequired_ = false;   // NOVA_TLS_MODE=on -> certificate ke bina start() fail
    std::string tlsError_;
    std::unique_ptr<TlsState> tls_;
    std::vector<std::pair<std::string, WebSocketHandler>> wsHandlers_;

    std::atomic<bool> running_{false};
    std::atomic<bool> starting_{false};   // startAsync() ka race guard
    std::atomic<std::intptr_t> listenFd_{-1};
    std::atomic<int> boundPort_{0};
    std::atomic<std::size_t> requestCount_{0};
    std::atomic<std::size_t> connectionCount_{0};
    std::atomic<std::size_t> activeConnections_{0};
    std::thread thread_;
    mutable std::string lastError_;
    mutable std::mutex errorMutex_;
    std::unique_ptr<Loop> loop_;
};

} // namespace nova
