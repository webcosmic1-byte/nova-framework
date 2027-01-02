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
| `setThreads` | worker thread pool (0 = auto: CPU cores, kam se kam 4) |
| `setMaxConnections` | ek saath kitne connections |
| `setTimeout` | idle connection timeout |
| `setMaxBodySize` | request body limit (bada -> 413) |
| `setRouter` / `onRequest` | routing (Router ya apna handler) |
| `setServerHeader` | `Server:` header (default `nova`) |
| `setKeepAlive(bool)` | HTTP/1.1 persistent connection on/off (default on) |
| `setKeepAliveMaxRequests(n)` | ek connection par max requests (default 100, 0 = unlimited) |
| `setKeepAliveTimeout(seconds)` | idle keep-alive timeout (default 5, 0 = `setTimeout()` wala) |
| `setCertificate(cert, key)` | HTTPS on (dekho [https.md](https.md)) |
| `onWebSocket(path, handler)` | WebSocket (dekho [websocket.md](websocket.md)) |
| `start` / `startAsync` / `stop` / `wait` / `isRunning` | lifecycle |
| `boundPort` / `address` / `requestCount` / `activeConnections` / `lastError` | info |
| `process(request)` | bina socket ke response (tests ke liye) |

Server ek poll()-based event loop + thread pool chalata hai. HTTP/1.1 par connection
**keep-alive** rehta hai (dekho [Keep-alive](#keep-alive-http11-persistent-connection)).

### Threads — `threadCount()` ka minimum

`setThreads(0)` (ya `.env` me `NOVA_THREADS=0`) ka matlab **"auto"** hai: server
`std::thread::hardware_concurrency()` utne worker threads banata hai, par **kam se kam 4**
(aur zyada se zyada 64). Yaani 1-2 core wale box par bhi 4 worker threads chalte hain —
`NOVA_THREADS=0` ko "CPU cores" mat samjho. Chhote box par exactly CPU count chahiye to
`setThreads(std::max(1u, std::thread::hardware_concurrency()))` khud pass karo.

### Keep-alive (HTTP/1.1 persistent connection)

Ek hi TCP connection par kai requests chalti hain (RFC 7230 §6.3).

| Request | Response ke baad socket |
|---|---|
| HTTP/1.1, koi `Connection` header nahi | **khula** (`Connection: keep-alive`) |
| HTTP/1.1 + `Connection: close` | band (`Connection: close`) |
| HTTP/1.0 + `Connection: keep-alive` | khula |
| HTTP/1.0 (bina keep-alive) | band |

Khule connection par response me `Connection: keep-alive` aur
`Keep-Alive: timeout=5, max=99` (jo bacha hai) jata hai.

```cpp
server.setKeepAlive(true)            // default true; false = purana behaviour (har response ke baad band)
      .setKeepAliveMaxRequests(100)  // ek connection par max requests (0 = unlimited)
      .setKeepAliveTimeout(5);       // idle keep-alive timeout, seconds (0 = setTimeout() wala)
```

Pipelined requests bhi chalte hain: ek hi read me aaye do requests ka jawab
kram se milta hai (pehla request handler me jata hai, doosra buffer me pada rehta hai
aur pehle ka response nikalte hi process ho jata hai).

Connection **band** ho jata hai jab: client `Connection: close` bheje, HTTP/1.0 ho
(keep-alive ke bina), request cap poora ho (`setKeepAliveMaxRequests`), idle
timeout nikal jaye, peer ne write side band kar di ho (half-close), ya request
reject hoti hai (400/413/431/501 — `rejectRequest` hamesha band karta hai),
parse error ho, response streaming/SSE ho, WebSocket upgrade ho, ya connection
HTTP/2 ka ho.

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

---

# HTTP Upgrade (Section C)

Neeche wale sab `nova/Http/*` me hain. Har cheez ke apne headers hain — jo chahiye wahi include karo.

| File | Kya deta hai |
|---|---|
| `<nova/Http/Middleware.hpp>` | middleware pipeline, ETag/cache, content negotiation, gzip |
| `<nova/Http/Multipart.hpp>` | `multipart/form-data` parser |
| `<nova/Http/Stream.hpp>` | chunked response + SSE |
| `<nova/Http/Signals.hpp>` | SIGINT/SIGTERM graceful shutdown |
| `<nova/Http/Bench.hpp>` | chhota benchmark helper |

## 1. Middleware pipeline

Middleware = `bool(const Request&, Response&)` — `true` = aage badho, `false` = yahin rok do
(response tum bhar chuke ho). **Before** phase handler se pehle chalta hai.

```cpp
nova::Router router;
router.use([](const nova::Http::Request& req, nova::Http::Response& res) {
    res.setHeader("X-Powered-By", "nova");
    return true;                       // aage badho
});
router.use("auth", [](const nova::Http::Request& req, nova::Http::Response& res) {
    if (req.header("Authorization").empty()) {
        res = nova::Http::Response::unauthorized();
        return false;                  // short-circuit — handler nahi chalega
    }
    return true;
});
router.get("/me", handler).middleware("auth");     // per-route (naam se)
router.get("/open", handler).middlewareFn([](const nova::Http::Request&, nova::Http::Response&) {
    return true;                                   // per-route, anonymous
});
router.useAfter([](const nova::Http::Request&, nova::Http::Response& res) {
    res.setHeader("X-Done", "1");                  // handler ke BAAD
});
```

- **Global before**: `use(fn)` / `use(name, fn)` — sabse pehle, registration order me.
- **Group middleware**: `group("/api", {"auth"}, [](Router& r){ ... })`.
- **Per-route**: `.middleware("auth")`, `.middlewareFn(fn)`.
- **After hooks**: `useAfter(fn)` — handler ke baad, registration order me.
- Short-circuit hone par baaki before hooks aur handler nahi chalte.

`nova::Http::MiddlewarePipeline` alag se bhi use ho sakta hai (Router ke bahar):

```cpp
nova::Http::MiddlewarePipeline pipeline;
pipeline.add("timing",
             [](const nova::Http::Request&, nova::Http::Response&) { return true; },   // before
             [](const nova::Http::Request&, nova::Http::Response& res) {                // after
                 res.setHeader("X-Timing", "1");
             });
pipeline.runAll(req, res, [&]{ router.handle(req, res); });   // before -> handler -> after
nova::Http::MiddlewarePipeline::runOnion(layers, req, res, [&]{ handler(); });  // onion style (next())
```

Onion style me `next()` call karna zaroori hai — na karo to wahi short-circuit hai.

### Before + after wala MiddlewareDef

`responseCache`, `gzipCompression`, `contentNegotiation` `MiddlewareDef` dete hain
(`{name, before, after}`) — `router.use(def)` dono phase chalata hai.

## 2. Router upgrade

```cpp
router.get("/user/{id:\\d+}", handler);        // regex constraint (poora segment match)
router.get("/user/{slug}", handler);           // sirf non-numeric
router.get("/post/{id}/comment/{cid?}", handler).name("post.comment");  // optional param
router.group("/api", {"auth"}, [](nova::Router& r) { r.get("/health", handler); });

router.route("post.comment", {{"id", "7"}, {"cid", "9"}});   // "/post/7/comment/9"
router.url("post.comment", {{"id", "7"}});                  // "/post/7/comment"  (alias)
router.route("post.comment", {{"id", "7"}, {"cid", ""}});   // optional khali -> "/post/7/comment"
```

Regex constraint `std::regex` (ECMAScript) se match hota hai — poora segment. Galat regex =
kabhi match nahi (crash nahi).

### Route cache (dump / load)

```cpp
std::string cache = router.dumpRoutes();     // JSON: method, pattern, name, middleware, where
nova::Router cached;
cached.loadRoutes(cache);                    // handlers khali — sirf matching/url ke liye
cached.has("GET", "/user/42");               // true
```

Handlers serialize nahi hote (wo C++ lambdas hain) — dump sirf route table ka
*shape* hai: patterns, names, middleware names, `where` constraints.

## 3. Multipart file upload

```cpp
nova::Http::MultipartForm form;
std::string error;
if (!nova::Http::MultipartForm::parseRequest(req, form, &error)) {
    res.setStatus(400).setBody(error);
    return;
}
std::string title = form.field("title");                 // form field
const nova::UploadedFile* f = form.file("avatar");       // pehli file
if (f) { f->filename; f->contentType; f->size(); f->data; }
form.filesFor("photo");                                  // ek field ki saari files
```

- Boundary `Content-Type: multipart/form-data; boundary=...` se (quoted bhi chalega).
- Part headers: `Content-Disposition` ka `name`/`filename`, `Content-Type` (default
  `application/octet-stream`).
- **Binary safe** — file data me `\0`, `\r\n\r\n` kuch bhi ho, waisa hi milta hai.
  Part headers ka end dono me se jo terminator **pehle** aaye (`\r\n\r\n` ya `\n\n`)
  wahi mana jata hai — LF-terminated headers wale part me content ka `\r\n\r\n`
  header ka end nahi banega.
- `parse(body, contentType, form, &error)` — body pehle se string me ho to.

## 4. Chunked / streaming response + SSE

```cpp
router.get("/stream", [](const nova::Http::Request&, nova::Http::Response& res) {
    res.setChunked([](nova::Http::ChunkWriter& out) {
        out.write("pehla");            // "<hex>\r\npehla\r\n"
        out.write("dusra");
    });
});
```

Server `Transfer-Encoding: chunked` bhejta hai (Content-Length nahi), aur ant me
`0\r\n\r\n`. Handler ke andar kuch bhi exception aaye to jo likha gaya wo bhej kar
stream terminate ho jata hai. `out.writeRaw(...)` framing ke bina likhta hai (SSE ke liye).

```cpp
router.get("/events", [](const nova::Http::Request&, nova::Http::Response& res) {
    res.setSseHeaders();               // text/event-stream + no-cache + X-Accel-Buffering: no
    res.setChunked([](nova::Http::ChunkWriter& out) {
        out.writeRaw(nova::Http::Sse::event("namaste", "greet", "1"));
        out.writeRaw(nova::Http::Sse::comment("ping"));
    });
});
```

`Sse::event(data, event, id, retryMs)` ka format:

```
event: greet
id: 1
data: namaste

```

Multi-line data har line ka apna `data:` line deta hai. `Sse::comment("ping")` -> `: ping\n\n`,
`Sse::retry(3000)` -> `retry: 3000\n\n`.

Helpers: `Stream::chunk(data)`, `Stream::last()`, `Stream::encode(chunks)`,
`Stream::decode(body, out)` (tests/debug ke liye).

> Note: is round me chunks handler ke khatam hone par ek saath socket par jaate hain
> (framing poori chunked hai, isliye client ko streaming response milta hai). Live
> incremental flush ek follow-up hai.

## 5. Response caching + ETag + Last-Modified

```cpp
nova::Http::CacheOptions cache;
cache.lastModified = true;
cache.lastModifiedEpoch = 1700000000;     // time_t
router.use(nova::Http::responseCache(cache));
```

- Body ka FNV-1a 64-bit hash -> `ETag: "<hex>"` (quoted, deterministic).
- `If-None-Match` match (weak `W/` aur `*` bhi) -> **304**, body khali, ETag rehta hai.
- `If-Modified-Since >= lastModifiedEpoch` -> **304**.
- `Cache-Control` set hota hai (default `public, max-age=60`).
- Sirf GET/HEAD par (POST par cache headers nahi lagte).
- Helpers: `makeEtag(body)`, `etagMatches(ifNoneMatch, etag)`, `fnv1a64Hex(data)`,
  `httpDate(epoch)`, `parseHttpDate(text, out)`.

## 6. Content negotiation

```cpp
router.use(nova::Http::contentNegotiation({
    {"application/json", "application/xml", "text/html"},   // offers
    "format",                                              // ?format=xml shortcut
    true, true                                             // Vary, 406
}));
```

- `Accept` header q-values ke saath parse (`ContentNegotiator::parse`), exact match >
  `type/*` > `*/*`.
- `ContentNegotiator::best(accept, offers)` -> best type ya `""`.
- `qualityFor(accept, mime)` -> 0.0 .. 1.0.
- Kuch bhi match na ho to **406 Not Acceptable** (short-circuit).
- Handler ke baad `Content-Type` negotiated type par set hota hai (agar handler ne
  kuch offer-list wala hi set kiya tha), `X-Negotiated-Type` header bhi lagta hai.
- `?format=json` se seedha select ho jata hai.

## 7. Gzip compression

```cpp
nova::Http::CompressionOptions gzip;
gzip.minSize = 256;                          // isse chhota body compress nahi
router.use(nova::Http::gzipCompression(gzip));
```

- `Accept-Encoding: gzip` (q > 0) -> body `nova::Gzip` se compress, `Content-Encoding: gzip`,
  `Content-Length` update, `Vary: Accept-Encoding`.
- Compress karne se bada nikla / chhota body / galat content-type / pehle se
  `Content-Encoding` set -> plain body hi jaata hai (Vary phir bhi lagta hai).
- Purana `ETag` hata diya jata hai (body badal gaya).
- Registration order: **etag pehle, gzip baad me** — after hooks usi order me chalte hain.

## 8. Graceful shutdown

```cpp
nova::Server server(router);
nova::Http::GracefulShutdown::install(&server);   // SIGINT / SIGTERM (POSIX), Ctrl+C (Windows)
server.start();                                   // Ctrl+C -> stop()
nova::Http::GracefulShutdown::uninstall();
```

- `server.shutdown(2000)` — accept band karta hai, in-flight connections ko max
  2000 ms tak drain karta hai, phir `wait()`. `true` = sab drain ho gaye.
- `GracefulShutdown::triggered()` flag, `reset()`, `trigger()` (tests ke liye).
- Windows par `SetConsoleCtrlHandler` (CTRL_C / CTRL_BREAK / CTRL_CLOSE).

## 9. HTTP client upgrade

```cpp
nova::Http::Client client("http://127.0.0.1:8080");
nova::Http::CookieJar jar;

client.retry(3, 100)        // 5xx / connection error par 3 retry, linear backoff (ms)
      .timeout(5)           // per-request read timeout (seconds)
      .proxy("10.0.0.1", 3128)
      .keepAlive(true)      // usi origin ke liye connection reuse
      .cookieJar(&jar);     // cookies requests ke beech yaad

auto res = client.get("/users");
res = client.postMultipart("/upload", {
    {"title", "", "", "mera document"},                    // field
    {"doc", "note.txt", "text/plain", "file ka data"},     // file
});
client.download("/big", [](const char* data, std::size_t len) {
    // har tukda yahan aata hai; false return karo to download band
    return true;
});
```

- `postMultipart(path, parts)` — `MultipartPart{name, filename, contentType, data}`;
  boundary data ke hash se deterministic banti hai. Server side par
  `MultipartForm::parseRequest` se seedha parse ho jata hai.
- `CookieJar`: `storeFromResponse(headers)`, `header()`, `set`, `get`, `has`, `size`, `clear`.
- `download(path, sink)` — streaming (content receiver), body tukdon me aati hai.
- Retry sirf tab jab response fail ho (`hasError()` ya status >= 500).

## 10. Benchmark

```cpp
nova::Http::BenchResult r = nova::Http::Bench::httpGet("127.0.0.1", server.boundPort(), "/ping", 200);
r.completed; r.failed; r.elapsedMs; r.requestsPerSecond; r.bytesRead;

double ops = nova::Http::Bench::micro("hash", 10000, []{ /* kaam */ });
```

Ek keep-alive connection par sequential GET; server connection band kare to
dobara connect kar leta hai. CI me chhota rakhne ke liye requests kam (20-200) rakho.

---

## HTTP/2 (h2c) + HPACK

`nova::Server` ab **HTTP/2** (RFC 7540) bhi bolta hai — **h2c prior-knowledge**
ke saath, yaani plain TCP par (TLS/ALPN ke bina). Iske liye koi nayi third-party
library nahi chahiye; HPACK (RFC 7541) aur frame codec dono framework ke andar hain.

### Kaise pehchaanta hai

Ek connection ka **pehla data** agar `PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n` (24 bytes)
hai to wo connection HTTP/2 hai. Warna purana HTTP/1.1 path bilkul waise hi chalta
hai jaisa pehle chalta tha — WebSocket, keep-alive, `100 Continue`, sab kuch.
Ek hi `nova::Server` port par dono protocol handle karta hai.

Server par koi extra config nahi: `router` wahi, handler wahi.

```cpp
nova::Router router;
router.get("/hello", [](const nova::Http::Request&, nova::Http::Response& res) {
    res.setBody("hello h2c");
});

nova::Server server(router);
server.setHost("127.0.0.1").setPort(8080);
server.startAsync();
// curl --http2-prior-knowledge http://127.0.0.1:8080/hello
```

### Kya kya support hai

| Cheez | Status |
|---|---|
| Connection preface + SETTINGS exchange + ACK | haan |
| DATA (padding ke saath) | haan |
| HEADERS (padding + priority ke saath) | haan |
| CONTINUATION (bada header block) | haan |
| PRIORITY | parse hota hai, ignore (RFC 7540 me deprecated) |
| RST_STREAM | stream drop |
| PING / PING ACK | haan (wahi 8 bytes wapas) |
| GOAWAY | shutdown par bhejta hai, peer ka GOAWAY samajhta hai |
| WINDOW_UPDATE | DATA aane par connection + stream window wapas |
| SETTINGS: HEADER_TABLE_SIZE, ENABLE_PUSH, MAX_CONCURRENT_STREAMS, MAX_FRAME_SIZE | bheje/maane jate hain |
| Server push (PUSH_PROMISE) | nahi (ENABLE_PUSH = 0 bhejte hain) |
| TLS + ALPN h2 | nahi (abhi sirf h2c) |

Default max frame size 16384 bytes hai; bada response kai DATA frames me toot kar
jata hai, aur bada header block HEADERS + CONTINUATION me.

Server side ke limits (aur unka behaviour):

| Limit | Value | Limit tootne par |
|---|---|---|
| Header block (HEADERS + CONTINUATION) | `kMaxHeaderBlockSize` = 64 KB | GOAWAY `ENHANCE_YOUR_CALM` |
| Ek stream ka request body | `kMaxRequestBodySize` = 8 MiB (HTTP/1 ka `NOVA_MAX_BODY` default jaisa hi) | us stream par RST_STREAM `ENHANCE_YOUR_CALM`, connection zinda |
| Khule streams | `kMaxConcurrentStreams` = 100 | naya stream RST_STREAM `REFUSED_STREAM` |
| Header field ka text | khaali naam / CR / LF / NUL / naam me `:` | us stream par RST_STREAM `PROTOCOL_ERROR` |

Do baatein khaas dhyan rakhne wali hain:

- **Idle stream par DATA** (jis stream ka HEADERS hi nahi aaya, ya jo band ho chuka)
  RFC 7540 §5.1 ke hisaab se connection error hai — GOAWAY `PROTOCOL_ERROR`. Server
  aise DATA ke liye koi stream state nahi banata aur WINDOW_UPDATE bhi nahi bhejta.
- **Decoded header field** ko `Request::addHeader()` tak bhejne se pehle validate
  kiya jata hai. HPACK decoder khaali naam ya CR/LF wali value khushi se decode kar
  leta hai, par `Request::addHeader()` unhi par `HttpError` throw karta hai — aur
  `feed()` event-loop thread se chalta hai, isliye waha escape hua exception poore
  process ko gira deta tha. Ab aisa stream `PROTOCOL_ERROR` se band hota hai, aur
  `Server::processInput()` ne h2 `feed()` ko try/catch me bhi rakha hai (defence in
  depth — koi bhi exception event-loop thread se bahar nahi jati).

Har stream ka `:method`, `:path`, `:scheme`, `:authority` pseudo-header normal
`nova::Http::Request` ban jata hai (`req.method()`, `req.path()`, `req.header(...)`,
`req.body()`), phir wahi `Router::handle()` chalta hai jo HTTP/1.1 me chalta hai, aur
`nova::Http::Response` wapas HPACK HEADERS + DATA frames me badal jata hai.
Hop-by-hop headers (`connection`, `transfer-encoding`, `keep-alive`, `upgrade`)
HTTP/2 me nahi jate.

### Flow control (outbound)

* Outbound flow control (RFC 7540 §6.9) ab enforce hota hai: server har stream ka
  send window (peer ke `SETTINGS_INITIAL_WINDOW_SIZE` se shuru, default 65535) aur
  connection ka window (65535) dono maanta hai, aur DATA frames peer ke
  `SETTINGS_MAX_FRAME_SIZE` (default 16384) se bade nahi jaate. Window khatam hone
  par bacha hua body stream par queue rehta hai aur `WINDOW_UPDATE` (ya badli hui
  `INITIAL_WINDOW_SIZE`) aane par hi flush hota hai — pehle poora response ek shot
  me chala jata tha, jise nghttp2/curl jaisa client FLOW_CONTROL_ERROR deta tha.
* `WINDOW_UPDATE` me increment 0 ab PROTOCOL_ERROR hai (stream 0 -> GOAWAY, stream
  par -> RST_STREAM); window 2^31-1 se aage badhne par FLOW_CONTROL_ERROR; band ya
  unknown stream ka `WINDOW_UPDATE` chup-chaap ignore hota hai.


### HPACK — `include/nova/Http/Hpack.hpp`

```cpp
#include <nova/Http.hpp>

nova::Http::Hpack::Encoder enc;
std::string block = enc.encode({
    {":method", "GET"}, {":scheme", "http"},
    {":path", "/api/users"}, {":authority", "example.com"},
});

nova::Http::Hpack::Decoder dec;
std::vector<nova::Http::Hpack::HeaderField> fields;
if (!dec.decode(block, fields)) { /* corrupt block */ }
```

- **Static table**: 61 entries (RFC 7541 Appendix A) — `staticTable()`,
  `staticEntry(index, field)`, `staticTableSize()`.
- **Dynamic table**: FIFO, size limit (`name + value + 32` bytes per entry),
  limit badalne par purani entries evict. `setMaxTableSize()`, `tableSize()`,
  `entryCount()`, `clearTable()`.
- **Integer**: `encodeInteger(value, prefixBits, firstByteHighBits)` aur
  `decodeInteger(data, pos, prefixBits, out)` — N-bit prefix, 5/6/7/8 sab.
- **String literal**: `encodeString(value, huffman)` / `decodeString(...)`.
  Decode raw aur Huffman dono; encode default **raw** (Huffman optional,
  `setHuffman(true)`).
- **Huffman**: RFC 7541 Appendix B ka poora 257-symbol table
  (`src/Http/HpackHuffmanTable.inc`), `huffmanEncode`, `huffmanDecode`,
  `huffmanEncodedLength`. Galat padding / EOS stream ke andar -> `false`.
- **Field representations**: indexed field, literal with incremental indexing
  (default), literal without indexing, literal never indexed, aur dynamic table
  size update (`encodeSizeUpdate`). Decoder size update ko sirf block ke shuru me
  leta hai, warna block reject.

```cpp
// table me daale bina bhejna
std::string s = enc.encodeField("x-secret", "hunter2",
                                nova::Http::Hpack::Indexing::NeverIndexed);
```

### Frame codec — `include/nova/Http/Http2.hpp`

```cpp
using namespace nova::Http::Http2;

Frame f = makeHeaders(1, block, /*endStream=*/false);
std::string wire = f.serialize();               // 9-byte header + payload

Frame parsed; std::size_t consumed = 0;
int rc = parseFrame(buffer, parsed, consumed);  // 1 = mila, 0 = aur chahiye, -1 = frame size error
```

- `encodeFrameHeader(length, type, flags, streamId)` /
  `decodeFrameHeader(data, len, out)` — 9-byte header, R bit ignore.
- `parseFrame(buffer, frame, consumed, maxFrameSize = 16384)` — partial buffer
  par 0, `maxFrameSize` se bada frame -1 (`FRAME_SIZE_ERROR`).
- `parseDataPayload` (padding), `parseHeadersPayload` (padding + priority, dependency,
  weight, exclusive), `parseSettingsPayload`, `parsePingPayload`,
  `parseGoawayPayload`, `parseWindowUpdatePayload`, `parseRstStreamPayload`,
  `parsePriorityPayload`.
- Factories: `makeSettings`, `makeSettingsAck`, `makePing`, `makeGoaway`,
  `makeRstStream`, `makeWindowUpdate`, `makeData`, `makeHeaders`, `makePriority`.
- `preface()` / `kPrefaceSize` / `kDefaultMaxFrameSize` / `kDefaultWindowSize`,
  `FrameType`, `FrameFlags`, `ErrorCode`, `SettingId` enums.

### ServerSession (transport se azaad)

```cpp
nova::Http::Http2::ServerSession session(
    [&](const std::string& bytes) { /* socket par bhejo */ },
    [&](nova::Http::Request& req, nova::Http::Response& res) { router.handle(req, res); });

session.start();            // apne SETTINGS
session.feed(bytes);        // peer se aaye bytes (preface ke saath)
session.shutdown();         // GOAWAY
session.failed();           // protocol error?
```

`Server::processInput()` isi ko call karta hai; isliye session ko alag se test karna
aasan hai (emit callback ko buffer me jama kar lo).

### Client — chhota blocking h2c client

```cpp
#include <nova/Http.hpp>

nova::Http::Http2::Client client;
client.setHost("127.0.0.1").setPort(8080).setTimeout(5000);

nova::Http::Http2::ClientResponse res;
if (client.request("GET", "/hello", "", res)) {
    res.status;                     // 200
    res.body;                       // "hello h2c"
    res.header("content-type");     // case-insensitive
}
```

Ek call = ek connection: preface + SETTINGS + HEADERS (+ DATA), phir response ke
HEADERS/DATA padh kar status/headers/body return. SETTINGS aur PING ka ACK bhi
bhej deta hai, GOAWAY/RST_STREAM par fail karta hai.

### Tests

`tests/Http/Http2Test.cpp` — 284 checks:

- HPACK integers (RFC 7541 §5.1 + Appendix C.1 vectors: 10, 1337, 42)
- Huffman decode (`www.example.com`, `no-cache`), round-trip, galat padding
- Static table (61 entries, index 2/16/38/61)
- RFC 7541 Appendix C.2.1 / C.2.2 / C.4.1 / C.4.2 / C.4.3 vectors
- Encoder/Decoder round-trip, dynamic table, eviction, size 0, size update
- Frame codec: header bytes, round-trip, partial buffer, frame size error,
  DATA padding, HEADERS padding + priority, SETTINGS/PING/GOAWAY/WINDOW_UPDATE/
  RST_STREAM/PRIORITY payloads
- `ServerSession`: SETTINGS ACK, PING ACK, POST request -> HEADERS + DATA,
  WINDOW_UPDATE, dusri stream usi connection par, GOAWAY, galat preface,
  bada frame, CONTINUATION
- Asli socket par (`127.0.0.1`, port 0): raw HTTP/2 client socket se preface +
  SETTINGS + HEADERS + DATA, router ka body, PING ACK, 40 KB response kai DATA
  frames me, aur **usi server par HTTP/1.1** abhi bhi chalta hai
- Built-in `Http2::Client` se GET/POST/404
