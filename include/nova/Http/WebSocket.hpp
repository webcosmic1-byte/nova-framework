#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <nova/Http/Request.hpp>

namespace nova {

// ============================================================
//  nova::WebSocket — RFC 6455 WebSocket support
//
//  Server side upgrade:
//      nova::Server server(router);
//      server.onWebSocket("/chat", [](nova::WebSocketConnection& ws, const nova::Http::Request& req) {
//          ws.setOnMessage([&ws](const nova::WebSocketMessage& msg) {
//              ws.sendText("echo: " + msg.data);
//          });
//          ws.sendText("welcome!");
//      });
//
//  Protocol helpers (handshake key, frame build/parse) bhi yahin hain,
//  to raw socket par bhi WebSocket banaya ja sakta hai.
// ============================================================

// Frame opcodes (RFC 6455 section 5.2)
enum class WebSocketOpcode : std::uint8_t {
    Continuation = 0x0,
    Text = 0x1,
    Binary = 0x2,
    Close = 0x8,
    Ping = 0x9,
    Pong = 0xA
};

// Ek raw WebSocket frame
struct WebSocketFrame {
    bool fin = true;
    WebSocketOpcode opcode = WebSocketOpcode::Text;
    bool masked = false;
    std::string payload;
};

// Poora message (fragmented frames jod kar)
struct WebSocketMessage {
    WebSocketOpcode opcode = WebSocketOpcode::Text;   // Text ya Binary
    std::string data;
};

class WebSocket;

// ------------------------------------------------------------
//  WebSocketConnection — ek live WebSocket connection
//  (Server::onWebSocket ke handler me milta hai)
// ------------------------------------------------------------
class WebSocketConnection {
public:
    WebSocketConnection();
    ~WebSocketConnection();

    // ---- state ----
    bool valid() const;                 // koi connection hai?
    bool isOpen() const;                // abhi bhi khula hai?

    const std::string& path() const;    // jis path par upgrade hua
    const Http::Request& request() const;
    std::uint64_t id() const;

    // ---- send ----
    bool sendText(const std::string& text);
    bool sendBinary(const std::string& data);
    bool sendPing(const std::string& data = "");
    bool sendPong(const std::string& data = "");
    bool close(int code = 1000, const std::string& reason = "");

    // ---- callbacks (server event loop inhe bulata hai) ----
    // onMessage: client ka poora message (fragments jod kar)
    // onClose: connection band hone par (code/reason, 1006 = abnormal)
    // Thread-safe: setter user thread se call hota hai, event loop thread padhta hai.
    void setOnMessage(std::function<void(const WebSocketMessage&)> fn);
    void setOnClose(std::function<void(int, const std::string&)> fn);
    std::function<void(const WebSocketMessage&)> messageCallback() const;
    std::function<void(int, const std::string&)> closeCallback() const;

    // opaque internal state (server banata hai; user ko isse matlab nahi)
    struct Impl;

private:
    std::shared_ptr<Impl> impl_;
    explicit WebSocketConnection(std::shared_ptr<Impl> impl);

    friend class Server;
};

// ------------------------------------------------------------
//  WebSocket — protocol helpers (static)
// ------------------------------------------------------------
class WebSocket {
public:
    // "258EAFA5-E914-47DA-95CA-C5AB0DC85B11" (RFC 6455 GUID)
    static const char* guid();

    // Request me Upgrade: websocket + Sec-WebSocket-Key hai?
    static bool isUpgradeRequest(const Http::Request& request);

    // Sec-WebSocket-Key -> Sec-WebSocket-Accept (SHA-1 + base64)
    static std::string acceptKey(const std::string& key);

    // Sec-WebSocket-Key valid hai? (base64 of 16 bytes = 24 chars, "==" par khatam)
    static bool isValidKey(const std::string& key);

    // RFC 6455 section 7.4: close code valid range me hai?
    static bool isValidCloseCode(int code);

    // frame -> wire bytes (server bhejta hai to mask = false)
    static std::string buildFrame(WebSocketOpcode opcode, const std::string& payload,
                                  bool fin = true, bool mask = false);

    // wire bytes -> frame. false = aur data chahiye (incomplete),
    // consumed = kitne bytes use hue. protocolError != nullptr: RFC violation par true
    // (RSV bits, invalid opcode, control frame rules, 64-bit length ka MSB).
    static bool parseFrame(const std::string& buffer, WebSocketFrame& out, std::size_t& consumed,
                           bool* protocolError = nullptr);
};

} // namespace nova
