# Nova examples

Chhote chalne wale programs. Build karne ke liye:

```bash
cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
cmake --build build
```

Ya ek hi target:

```bash
cmake --build build --target example_hello_server
```

| File | Kya dikhata hai | Run |
|---|---|---|
| `hello_server.cpp` | HTTP server + router basics | `./build/example_hello_server` |
| `api_server.cpp` | Laravel-jaisa API: JSON responses, Validator, resource routes, middleware | `./build/example_api_server` |
| `websocket_echo.cpp` | WebSocket echo server | `./build/example_websocket_echo` |
| `https_server.cpp` | HTTPS (TLS) server | `./build/example_https_server cert.pem key.pem` |
| `api_client.cpp` | `nova::Http::Client` se API call | `./build/example_api_client http://127.0.0.1:8080` |

## Try karo

```bash
# terminal 1
./build/example_api_server

# terminal 2
curl http://127.0.0.1:8080/api/users
curl http://127.0.0.1:8080/api/users/7
curl -X POST http://127.0.0.1:8080/api/users \
     -H "Content-Type: application/json" \
     -d '{"name":"nova","email":"a@b.com"}'
```

WebSocket ke liye browser console me:

```js
const ws = new WebSocket("ws://127.0.0.1:8080/ws");
ws.onmessage = (e) => console.log(e.data);
ws.send("hello");
```
