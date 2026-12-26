# HTTP server, Router, Request, Response, Cookie, Session

## Server

```cpp
#include <nova/Http/Server.hpp>

nova::Router router;
router.get("/hello", [](const nova::Http::Request&, nova::Http::Response& res) {
    res.setText("hi");
});

nova::Server server(router);
server.setHost("127.0.0.1")      // "0.0.0.0" = sab interfaces
      .setPort(8080)             // 0 = OS koi khali port dega
      .setThreads(8)             // worker threads (0 = auto)
      .setMaxConnections(4096)
      .setTimeout(30)            // idle timeout (seconds)
      .setMaxBodySize(8 * 1024 * 1024);

server.startAsync();             // background thread, turant wapas
// server.start();               // blocking
server.stop();
server.wait();
```

| Method | Kya karta hai |
|---|---|
| `setHost` / `setPort` / `setBacklog` | bind address |
| `setThreads` | worker thread pool |
| `setMaxConnections` | ek saath kitne connections |
| `setTimeout` | idle connection timeout |
| `setMaxBodySize` | request body limit (bada -> 413) |
| `setRouter` / `onRequest` | routing (Router ya apna handler) |
| `setServerHeader` | `Server:` header (default `nova`) |
| `setCertificate(cert, key)` | HTTPS on (dekho [https.md](https.md)) |
| `onWebSocket(path, handler)` | WebSocket (dekho [websocket.md](websocket.md)) |
| `start` / `startAsync` / `stop` / `wait` / `isRunning` | lifecycle |
| `boundPort` / `address` / `requestCount` / `activeConnections` / `lastError` | info |
| `process(request)` | bina socket ke response (tests ke liye) |

Server ek poll()-based event loop + thread pool chalata hai. Response ke baad connection
`Connection: close` ke saath band hota hai.

## Router

```cpp
nova::Router router;

router.get("/user/{id}", handler).name("user.show");
router.post("/users", handler).middleware("auth");
router.get("/item/{id}", handler).where("id", "[0-9]*");   // glob constraint (* = koi bhi run, ? = ek char)
// where() glob pattern leta hai (nova::Wildcard), regex nahi:
//   "*"  -> koi bhi sequence      "?" -> exactly ek character
//   "[0-9]*" literal "[0-9]" + kuch bhi hota hai (digit class nahi).
//   Digits-only chahiye to: .where("id", "*") + handler me check, ya
//   .where("id", "???") jaisa glob (3 char). Regex ke liye nova::Regex use karo.
router.any("/any", handler);                                 // har method
router.view("/about", "about", {{"title", "About"}});        // seedha view

router.use("auth", [](const nova::Http::Request& req, nova::Http::Response& res) {
    if (req.header("Authorization").empty()) {
        res = nova::Http::Response::unauthorized();
        return false;     // yahin rok do
    }
    return true;          // aage badho
});

router.group("/api", [](nova::Router& r) {
    r.get("/health", handler);                    // -> /api/health
});

router.group("/admin", {"auth"}, [](nova::Router& r) { /* ... */ });

router.url("user.show", {{"id", "42"}});          // "/user/42"
```

Pattern rules: `/user/{id}` (segment param), `/user/{id?}` (optional), `/files/{path*}`
(baaki path, sirf last token), `/static/*` (glob).

`router.handle(req, res)` 404/405 bhi khud deta hai. `router.dispatch(req, res)` false
deta hai jab koi route na mile. `setNotFound` / `setMethodNotAllowed` se custom handler.

## Request

```cpp
req.method();              // "GET"
req.path();                // "/user/42" (decoded)
req.rawPath();             // "/user/42" (raw)
req.queryParam("page");    // "2"
req.queryInt("page", 1);
req.header("Accept");
req.cookie("session");
req.param("id");           // route param
req.json();                // body -> Json (throws)
req.tryJson(json);         // safe version
req.form();                // x-www-form-urlencoded
req.bearerToken();
req.basicAuth(user, pass);
req.isGet() / isPost() / ... ;
req.wantsJson(); req.isAjax();
req.segments(); req.segment(0);
req.remoteAddress(); req.isSecure();
req.setAttribute("user", "42"); req.attribute("user");
```

## Response

```cpp
res.setStatus(201).setJson({{"ok", true}});
res.setText("hi"); res.setHtml("<h1>hi</h1>");
res.setHeader("X-Powered-By", "nova");
res.setCookie(nova::Cookie("session", "abc").setHttpOnly(true).setSameSite(SameSite::Lax));
res.removeCookie("session");
res.setEtag("\"v1\"").setCacheControl("public, max-age=60");
```

Factories: `Response::ok/created/accepted/noContent`, `redirect/found/seeOther/...`,
`badRequest/unauthorized/forbidden/notFound/methodNotAllowed/conflict/unprocessable/
tooManyRequests`, `serverError/notImplemented/badGateway/serviceUnavailable/gatewayTimeout`,
`json(data, status)`, `jsonError(status, message)`, `html`, `text`.

Security: header names/values me CR/LF/NUL strip ho jate hain (response splitting se bachao),
aur cookie name/value/domain/path me bhi.

## Cookie

```cpp
nova::Cookie c("session", "abc123");
c.setPath("/").setHttpOnly(true).setSecure(true).setSameSite(SameSite::Lax)
 .setMaxAge(3600).setExpires(epochSeconds);
c.toString();     // "session=abc123; Path=/; ..."

nova::Cookie::parse(setCookieHeader);     // ek Set-Cookie header
nova::Cookie::parseAll(cookieHeader);     // "a=1; b=2"
nova::Cookie::expired("session");         // delete cookie
```

## Session

```cpp
nova::SessionStore store;
nova::Session& s = store.create();          // naya random id
s.set("user_id", "42").setInt("visits", 1);
s.flash("notice", "Saved!");                // sirf agle request tak
s.increment("visits");
s.regenerate();                             // naya id, data wahi (login ke baad)
s.toJson(); / s.serialize();
nova::Session::tryDeserialize(text, out);
store.find(id); store.destroy(id); store.purgeExpired();
```

`SessionStore::create(id)` invalid id par naya random id bana deta hai (session fixation se bachao).
