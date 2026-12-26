// ============================================================
//  examples/websocket_echo.cpp — WebSocket echo + broadcast server
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_websocket_echo
//      ./build/example_websocket_echo
//
//  Browser console me:
//      const ws = new WebSocket("ws://127.0.0.1:8080/ws");
//      ws.onmessage = (e) => console.log(e.data);
//      ws.send("hello");
// ============================================================

#include <nova/Http/Server.hpp>
#include <nova/Http/WebSocket.hpp>

#include <iostream>
#include <memory>

int main()
{
    nova::Router router;
    router.get("/", [](const nova::Http::Request&, nova::Http::Response& res) {
        res.setHtml("<h1>Nova WebSocket echo</h1><p>ws://127.0.0.1:8080/ws</p>");
    });

    nova::Server server(router);
    server.setHost("127.0.0.1").setPort(8080).setThreads(4);

    server.onWebSocket("/ws", [](nova::WebSocketConnection& ws, const nova::Http::Request& req) {
        std::cout << "ws connected: id=" << ws.id() << " path=" << req.path() << "\n";

        ws.setOnMessage([&ws](const nova::WebSocketMessage& msg) {
            ws.sendText("echo: " + msg.data);
        });
        ws.setOnClose([](int code, const std::string& reason) {
            std::cout << "ws closed: code=" << code << " reason=" << reason << "\n";
        });
        ws.sendText("welcome to nova websocket");
    });

    if (!server.startAsync()) {
        std::cout << "server start nahi hua: " << server.lastError() << "\n";
        return 1;
    }
    std::cout << "WebSocket server on " << server.address() << "/ws\n";
    server.wait();
    return 0;
}
