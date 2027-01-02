#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/WebSocket.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
class Server;
}

namespace nova {
namespace Live {

// ============================================================
//  nova::Live::LiveServer — nova::Live ka HTTP + WebSocket transport
//
//  Routes (prefix default "/live"):
//      POST /live/message   -> wire request JSON -> components envelope
//      POST /live/upload    -> multipart upload -> temp-file descriptor
//      GET  /live/live.js   -> nova::Live::script()
//      WS   /live/ws        -> har text message = wire request JSON
//
//  Usage:
//      nova::Router router;
//      nova::Live::LiveServer live;
//      live.setCsrfToken("csrf-token-here").setUploadDir("storage/live-uploads");
//      live.registerRoutes(router);
//
//      nova::Server server(router);
//      server.onWebSocket("/live/ws", [&live](nova::WebSocketConnection& ws,
//                                             const nova::Http::Request& req) {
//          live.attachWebSocket(ws, req);
//      });
//      server.setPort(8080).startAsync();
//
//  Ya seedha:
//      nova::Server server;
//      live.mount(server);        // routes + websocket dono lag jaate hain
//      server.setPort(8080).startAsync();
//
//  Request (wire shape, fixed):
//      {"_token":"...","components":[{"snapshot":"<base64>","updates":{...},
//        "calls":[{"method":"increment","params":[]}]}]}
//
//  Response:
//      {"components":[{"snapshot":"<base64 naya>","effects":{"html":"...",
//        "dispatches":[],"returns":[],"redirect":null,"errors":{}}}]}
//
//  Effects me extra keys:
//      "diff"   -> {"changed":true,"changes":[...]} (jab diff chhota ho)
//      "upload" -> {"property":"avatar","descriptor":{...}} (upload me)
//
//  Config chainable hai. State shared_ptr me hai, isliye LiveServer ki
//  copy (ya WebSocket callback) original ke saath state share karti hai.
// ============================================================
class LiveServer {
public:
    // Ek component ka update engine. false = snapshot invalid (419).
    //   outSnapshot : naya snapshot JSON
    //   outEffects  : handleUpdate ka effects object (dispatches/returns/redirect/errors)
    // Default: nova::Live::handleUpdate() — tests me apna bhi laga sakte ho.
    using UpdateHandler = std::function<bool(const Json& snapshotJson, const Json& updates,
                                             const Json& calls, Json& outSnapshot,
                                             Json& outEffects)>;

    // Snapshot JSON -> component ka poora HTML ("" = render nahi hua).
    // Default: LiveRegistry::instance().create(memo.name) + renderComponentHtml().
    using RenderHandler = std::function<std::string(const Json& snapshotJson)>;

    LiveServer();
    ~LiveServer();
    LiveServer(const LiveServer& other);              // state share hoti hai
    LiveServer& operator=(const LiveServer& other);

    // ---- config (chainable) ----
    LiveServer& setPrefix(const std::string& prefix);          // default "/live"
    LiveServer& setCsrf(bool enabled);                         // default true
    LiveServer& setCsrfToken(const std::string& token);        // static token (session na ho to)
    LiveServer& setUploadDir(const std::string& dir);          // default "storage/live-uploads"
    LiveServer& setMaxUploadBytes(std::size_t bytes);          // default 5 MB
    LiveServer& setRateLimit(int maxRequests, int perSeconds); // default 120 / 60 (0 = band)
    LiveServer& setDiffEnabled(bool enabled);                  // default true
    LiveServer& setUpdateHandler(UpdateHandler handler);
    LiveServer& setRenderHandler(RenderHandler handler);

    // ---- config padho ----
    const std::string& prefix() const;
    bool csrfEnabled() const;
    std::string uploadDir() const;
    std::size_t maxUploadBytes() const;
    int rateLimitMax() const;
    int rateLimitWindow() const;
    bool diffEnabled() const;

    // ---- paths ----
    std::string messagePath() const;   // "/live/message"
    std::string uploadPath() const;    // "/live/upload"
    std::string scriptPath() const;    // "/live/live.js"
    std::string socketPath() const;    // "/live/ws"

    // ---- wiring ----
    void registerRoutes(Router& router);
    void mount(Server& server);        // apna Router + WebSocket, dono server par lag jaate hain

    // ---- handlers (seedha bhi call kar sakte ho — tests isi use karte hain) ----
    void handleMessage(const Http::Request& request, Http::Response& response);
    void handleUpload(const Http::Request& request, Http::Response& response);
    void handleScript(const Http::Request& request, Http::Response& response);

    // WebSocket: ek text message (wire request JSON) -> reply JSON (wire response)
    std::string handleSocketMessage(const std::string& message);

    // Server::onWebSocket ke handler me bula lo
    void attachWebSocket(WebSocketConnection& socket, const Http::Request& request);

    // ---- rate limit (memory) ----
    void resetRateLimit();

    // Internal state (public sirf isliye ki Server.cpp ke helpers ise use karte
    // hain — aapko ise chhune ki zarurat nahi).
    struct State;

private:
    std::shared_ptr<State> state_;
};

} // namespace Live
} // namespace nova
