#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>

namespace nova {

// ============================================================
//  nova::Server — chhota HTTP/1.1 server (POSIX + Winsock)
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
//  start()       -> blocking accept loop
//  startAsync()  -> thread me chala do, turant wapas
//  stop()        -> loop band
//  process(req)  -> bina socket ke ek request ka response (tests ke liye)
//
//  Har connection par: request padhi jati hai, Router ko di jati hai,
//  response wapas bheji jati hai, phir connection band (Connection: close).
// ============================================================
class Server {
public:
    using Handler = std::function<void(const Http::Request&, Http::Response&)>;

    Server();
    explicit Server(Router& router);
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // ---- config (chainable) ----
    Server& setHost(const std::string& host);          // "127.0.0.1" (default), "0.0.0.0" = sab
    Server& setPort(int port);                         // 0 = OS koi khali port de dega
    Server& setBacklog(int backlog);                   // listen queue (default 16)
    Server& setTimeout(int seconds);                   // recv timeout (default 30)
    Server& setMaxBodySize(std::size_t bytes);         // default 8 MB
    Server& setRouter(Router& router);
    Server& onRequest(Handler handler);                // router ki jagah apna handler
    Server& setServerHeader(const std::string& name);  // "Server:" header (default "nova")

    // ---- lifecycle ----
    bool start();                                      // blocking
    bool startAsync();                                 // thread me
    void stop();
    bool isRunning() const;
    void wait();                                       // background thread join

    // ---- info ----
    const std::string& host() const;
    int port() const;                                  // jo config kiya (0 = auto)
    int boundPort() const;                             // asli port bind hone ke baad
    std::string address() const;                       // "http://127.0.0.1:8080"
    std::size_t requestCount() const;
    std::size_t connectionCount() const;
    std::string lastError() const;

    // ---- bina socket ke ----
    Http::Response process(const Http::Request& request) const;
    Http::Response process(Http::Request& request) const;

private:
    void acceptLoop();
    void handleClient(std::intptr_t clientFd);
    void setLastError(const std::string& text);

    std::string host_ = "127.0.0.1";
    int port_ = 8080;
    int backlog_ = 16;
    int timeout_ = 30;
    std::size_t maxBodySize_ = 8u * 1024u * 1024u;
    Router* router_ = nullptr;
    Handler handler_;
    std::string serverHeader_ = "nova";

    std::atomic<bool> running_{false};
    std::atomic<std::intptr_t> listenFd_{-1};
    std::atomic<int> boundPort_{0};
    std::atomic<std::size_t> requestCount_{0};
    std::atomic<std::size_t> connectionCount_{0};
    std::thread thread_;
    mutable std::string lastError_;
};

} // namespace nova
