#pragma once

// Internal header — sirf nova ke andar (Server.cpp, WebSocket.cpp) use hota hai.
// Public header me Impl sirf forward-declared hai.

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include <nova/Http/WebSocket.hpp>

namespace nova {

struct WebSocketConnection::Impl {
    // raw bytes socket par bhejne ka tarika (Server deta hai)
    std::function<bool(const std::string&)> writer;
    // connection band karne ka tarika (Server deta hai)
    std::function<void()> closer;

    std::atomic<bool> open{true};
    std::atomic<bool> ready{false};   // handler chal chuka hai, ab frames process karo

    std::uint64_t id = 0;
    std::string path;
    Http::Request request;

    // fragment assembly (RFC 6455 continuation frames)
    bool fragmented = false;
    WebSocketOpcode fragmentOpcode = WebSocketOpcode::Text;
    std::string fragmentData;

    std::mutex sendMutex;

    // callbacks: user thread inhe set karta hai aur event-loop thread padhta hai
    // -> ek mutex ke andar (pehle public std::function tha -> data race)
    mutable std::mutex callbackMutex;
    std::function<void(const WebSocketMessage&)> onMessage;
    std::function<void(int, const std::string&)> onClose;
};

} // namespace nova
