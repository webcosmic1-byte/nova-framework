# WebSocket

RFC 6455 WebSocket server, HTTP server ke saath hi chalta hai (wahi port).

```cpp
#include <nova/Http/Server.hpp>
#include <nova/Http/WebSocket.hpp>

nova::Server server(router);
server.onWebSocket("/chat", [](nova::WebSocketConnection& ws, const nova::Http::Request& req) {
    ws.setOnMessage([&ws](const nova::WebSocketMessage& msg) {
        ws.sendText("echo: " + msg.data);
    });
    ws.setOnClose([](int code, const std::string& reason) {
        // connection band hua
    });
    ws.sendText("welcome!");
});
```

- Path `""` ya `"*"` = har path par upgrade allow
- `ws.sendText(text)`, `ws.sendBinary(data)`, `ws.sendPing()`, `ws.sendPong()`,
  `ws.close(code, reason)`
- `ws.isOpen()`, `ws.id()`, `ws.path()`, `ws.request()`
- Handler thread pool me chalta hai; `onMessage`/`onClose` event loop thread par call hote hain

## Protocol rules jo server enforce karta hai

| Rule | Kya hota hai galat hone par |
|---|---|
| `Sec-WebSocket-Version: 13` | 426 Upgrade Required |
| `Sec-WebSocket-Key` valid base64 (16 bytes) | 400 Bad Request |
| Client frames **masked** hone chahiye | close 1002 (protocol error) |
| RSV bits 0, valid opcode | close 1002 |
| Control frames: FIN=1 aur payload ≤ 125 | close 1002 |
| 64-bit length ka MSB 0 | close 1002 |
| Fragmented message ka size `maxBodySize` se kam | close 1009 (message too big) |
| Close code valid range (1000-4999, reserved chhod ke) | close 1002 |

Server bhejta hua frame masked nahi hota (RFC ke hisaab se), client ka frame hamesha
masked hota hai aur server usko verify karta hai.

## Protocol helpers (bina server ke bhi)

```cpp
nova::WebSocket::isUpgradeRequest(req);
nova::WebSocket::acceptKey(key);                 // Sec-WebSocket-Accept
nova::WebSocket::buildFrame(opcode, payload, fin, mask);
nova::WebSocket::parseFrame(buffer, frame, consumed, &protocolError);
nova::WebSocket::isValidKey(key);
nova::WebSocket::isValidCloseCode(code);
```

`parseFrame` false deta hai jab aur data chahiye (incomplete). `protocolError` pointer
diya ho to RFC violation par true set hota hai.
