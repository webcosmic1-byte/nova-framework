# nova::Live transport — LiveServer (HTTP + WebSocket) aur server-side HTML diff

Ye page `nova::Live` ke **transport** ka doc hai: HTTP routes, wire envelopes,
CSRF, upload, rate limit, WebSocket aur `nova::Live::HtmlDiff`.
Component core ke liye [live-core.md](live-core.md), client JS ke liye
[live-client.md](live-client.md), directives ke liye [live-directives.md](live-directives.md).

Files:

| File | Kya hai |
|---|---|
| `include/nova/Live/Server.hpp` | `nova::Live::LiveServer` (routes + handlers) |
| `include/nova/Live/Diff.hpp` | `nova::Live::diffHtml()` + `HtmlDiff` / `HtmlChange` |
| `src/Live/Server.cpp` | transport ki implementation |
| `src/Live/Diff.cpp` | diff ki implementation |
| `tests/Live/LiveTransportTest.cpp` | offline self-check (180 checks) |
| `examples/live_server.cpp` | chalta hua demo server |

---

## Routes

`prefix` default `/live` hai (`setPrefix("/x")` se badal jaata hai).

| Method | Path | Kya karta hai |
|---|---|---|
| `POST` | `{prefix}/message` | wire request JSON lo, har component update karo, naye snapshot + HTML ke saath envelope do |
| `POST` | `{prefix}/upload` | `multipart/form-data` upload, file save, property me temp-file descriptor |
| `GET` | `{prefix}/live.js` | `nova::Live::script()` — `Content-Type: application/javascript; charset=utf-8`, `Cache-Control: public, max-age=3600` |
| `WS` | `{prefix}/ws` | har text message = ek wire request JSON, reply = wahi response JSON |

Status codes jo transport khud deta hai:

| Status | Kab |
|---|---|
| `200` | sab theek |
| `400` | body parse nahi hui, JSON galat, `components` array missing, upload me `property`/`file` field missing, body multipart nahi |
| `413` | upload `setMaxUploadBytes()` se bada |
| `419` | CSRF token galat/missing, ya snapshot/checksum invalid |
| `429` | rate limit paar (`Retry-After` header bhi milta hai) |
| `500` | transport me hi kuch unexpected gadbad (JSON body me `error`, crash nahi) |

Component ke andar ka exception **500 nahi** banata — `200` ke saath
`effects.errors.__live` me message aata hai aur purana snapshot waisa hi wapas
jaata hai.

---

## Request envelope (wire shape, fixed)

```json
{
  "_token": "csrf-token",
  "components": [
    {
      "snapshot": "<base64 of snapshot JSON>",
      "updates": { "label": "hello" },
      "calls": [ { "method": "increment", "params": [] } ]
    }
  ]
}
```

* `snapshot` — `base64(snapshotJson().dump())`. Snapshot JSON:
  `{"data":{...props...},"memo":{"id","name","path","method","checksum"}}`.
* `updates` — props jo seedha set karne hain (object, optional).
* `calls` — `[{"method","params"}]` (array, optional).
* `_token` — CSRF token. `X-CSRF-Token` header bhi chalta hai (header jeetta hai
  jab body me `_token` na ho).

### Bina-JS form

`application/x-www-form-urlencoded` body me poora JSON ek `payload` field me
bhej do — wahi process hota hai:

```
payload=%7B%22_token%22%3A%22...%22%2C%22components%22%3A%5B...%5D%7D
```

---

## Response envelope

```json
{
  "components": [
    {
      "snapshot": "<base64 of naya snapshot>",
      "effects": {
        "html": "<div wire:id=\"..\" wire:snapshot=\"..\" wire:name=\"..\">...</div>",
        "dispatches": [],
        "returns": [],
        "redirect": null,
        "errors": {}
      }
    }
  ]
}
```

`effects` ke 4 fixed keys (`dispatches`, `returns`, `redirect`, `errors`) hamesha
hote hain — transport unhe missing hone par bhar deta hai, isliye client ko
`contains` check nahi karna padta.

Effects me transport ke extra keys:

| Key | Kab |
|---|---|
| `html` | hamesha — component ka poora naya HTML (`renderComponentHtml()`) |
| `diff` | jab `diff.toJson().dump().size() < html.size()` ho (dekho neeche) |
| `upload` | sirf `/live/upload` me — `{"property":"avatar","descriptor":{...}}` |

### Error responses

| Haalat | Status | Body |
|---|---|---|
| snapshot invalid / checksum galat | `419` | `{"components":[{"snapshot":null,"effects":{"errors":{"__live":["invalid snapshot"]}}}]}` |
| CSRF galat | `419` | `{"ok":false,"error":"csrf token mismatch"}` |
| body galat | `400` | `{"ok":false,"error":"malformed JSON body"}` (ya `"malformed request body"` / `"components array missing"`) |
| upload bada | `413` | `{"ok":false,"error":"upload too large","max":5242880}` |
| rate limit | `429` | `{"ok":false,"error":"too many requests","retryAfter":12}` + `Retry-After: 12` |
| action ne throw kiya | `200` | `{"components":[{"snapshot":"<purana>","effects":{"errors":{"__live":["boom from action"]}, ...}}]}` |

Ek request me kai components ho sakte hain — agar ek bhi snapshot invalid nikla
to poore response ka status `419` ho jaata hai (baaki valid entries apni jagah
rehti hain).

---

## CSRF

* Default **on** hai (`setCsrf(true)`).
* Token do: `setCsrfToken("...")` (static token — demo ke liye; asli app me
  `nova::Csrf` se session ke saath banao).
* Token aata hai: JSON body ke `_token` se, form ke `_token` field se, multipart
  ke `_token` field se, ya `X-CSRF-Token` header se.
* Compare constant-time hota hai.
* **Fail-closed:** `setCsrf(true)` hai par `setCsrfToken()` nahi diya → har POST
  `419` (`csrf token mismatch`). Chupchap allow nahi hota. CSRF nahi chahiye to
  `setCsrf(false)` karo.
* WebSocket par bhi wahi check chalta hai (token message ke JSON me `_token`).

---

## Upload (`POST {prefix}/upload`)

`multipart/form-data`:

| Field | Zaruri | Kya |
|---|---|---|
| `_token` | haan (CSRF on ho to) | CSRF token (ya `X-CSRF-Token` header) |
| `snapshot` | haan | base64 snapshot |
| `property` | haan | kis prop me descriptor daalna hai |
| `file` | haan | file ka bytes |

Flow:

1. CSRF check → galat to `419`.
2. Snapshot decode → galat to `419` (components envelope).
3. Size check → `setMaxUploadBytes()` (default 5 MB) se bada to `413`.
4. Naam `nova::Storage::sanitiseFilename()` se saaf hota hai
   (`../../etc/passwd` → `passwd`, `my photo.png` → `my-photo.png`).
5. File `nova::Storage::storeUpload()` se `setUploadDir()` (default
   `storage/live-uploads`) me jaati hai — naam unique ban jaata hai.
6. Property me descriptor set hota hai (wahi `handleUpdate` engine use hota hai,
   isliye naya snapshot + checksum dono sahi aate hain):

```json
{
  "name": "my-photo.png",
  "tmp": "storage/live-uploads/my-photo.png-1767225600000000-0.png",
  "size": 2345,
  "mime": "image/png",
  "error": null
}
```

Save fail ho jaye to bhi `200` milta hai, par descriptor me
`"tmp": null, "size": 0, "error": "<reason>"` hota hai (client ise form error ki
tarah dikha sakta hai).

Response wahi components envelope hai, plus `effects.upload = {"property","descriptor"}`.

---

## Rate limit

Per-client-key **fixed window**, memory me (`nova::RateLimiter`, koi disk/Redis
nahi).

* `setRateLimit(120, 60)` → 60 second me 120 request (default). `max <= 0` =
  band.
* Key: request ka `remoteAddress()`; khaali ho to `X-Forwarded-For` ka pehla
  host; wo bhi na ho to `"local"`. WebSocket ke messages key `"ws"` par ginte hain.
* Limit paar → `429`, JSON me `retryAfter` + `Retry-After` header.
* `resetRateLimit()` se counter saaf (tests / ops ke liye).

Ye Livewire me nahi hota — extra hai, taaki ek hi client flood na kar sake.

---

## WebSocket

`Server::onWebSocket()` ke handler me `attachWebSocket()` bula lo:

```cpp
live.mount(server);                       // ye khud /live/ws laga deta hai
// ya haath se:
server.onWebSocket("/live/ws", [&live](nova::WebSocketConnection& ws, const nova::Http::Request& req) {
    live.attachWebSocket(ws, req);
});
```

* Har **text** frame ek wire request JSON hai; reply usi connection par wahi
  response JSON hota hai. Binary frames ignore hote hain.
* `attachWebSocket()` state `shared_ptr` me rakhta hai, isliye connection band
  hone ke baad bhi dangling `this` ka issue nahi.
* Socket par seedha test karna ho to:

```cpp
std::string reply = live.handleSocketMessage(wireRequestJson);
```

* Socket par CSRF: message ke JSON me `_token` chahiye (header nahi hota).
* Rate limit key `"ws"` hai.

---

## Server-side HTML diff (`nova::Live::HtmlDiff`)

Livewire poora HTML bhejta hai. Bade component me ek number badalne par bhi
poora HTML jaata hai — `HtmlDiff` purane aur naye HTML ka tree diff nikalta hai.

```cpp
#include <nova/Live/Diff.hpp>

nova::Live::HtmlDiff diff = nova::Live::diffHtml(oldHtml, newHtml);
diff.changed;                    // false = kuch nahi badla
diff.changes.size();
diff.changes[0].path;            // "0/2/1" (document root se child index, root = "")
diff.changes[0].kind;            // "text" | "attr" | "add" | "remove" | "replace"
diff.changes[0].name;            // sirf kind == "attr" me attribute ka naam
diff.changes[0].oldValue;
diff.changes[0].newValue;
nova::Json json = diff.toJson(); // {"changed":true,"changes":[...]}
nova::Live::HtmlDiff back = nova::Live::HtmlDiff::fromJson(json);
```

`toJson()`:

```json
{
  "changed": true,
  "changes": [
    {"path": "0/0", "kind": "text", "old": "count: 0", "new": "count: 1"},
    {"path": "0", "kind": "attr", "name": "class", "old": "a", "new": "b"},
    {"path": "0/1", "kind": "add", "old": "", "new": "<li>b</li>"},
    {"path": "0/1", "kind": "remove", "old": "<li>b</li>", "new": ""},
    {"path": "0/0", "kind": "replace", "old": "<p>x</p>", "new": "<h1>x</h1>"}
  ]
}
```

Kinds:

| kind | matlab |
|---|---|
| `text` | node ka text badla (`path` = us node ka path) |
| `attr` | attribute badla/juda/hata (`name` = attribute ka naam; hatne par `new` = `""`) |
| `add` | naye HTML me extra child (`new` = naya node ka markup) |
| `remove` | purane HTML me tha, naye me nahi (`old` = hataya gaya markup) |
| `replace` | tag hi badal gaya (andar recurse nahi hota) |

Details / limits:

* Tree `nova::HtmlParser` se banta hai (wahi lenient parser jo View me hai),
  isliye galat HTML par bhi kabhi throw nahi karta.
* `HtmlParser` text ko parent ke `text` me jodta hai — isliye ek node ke andar
  text ka aana-jaana parent ke `text` change ke roop me dikhta hai, exact
  character offset nahi.
* `oldValue`/`newValue` entity-decode hote hain aur markup dobara escape karke
  banta hai — byte-for-byte original nahi, normalized.
* `wire:*` attributes (`wire:id`, `wire:snapshot`, `wire:name`) **default me
  ignore** hote hain, warna `wire:snapshot` har update par badalta hai aur diff
  bekaar ho jaata. `HtmlDiffOptions::ignoreWireAttributes = false` se on.
* `HtmlDiffOptions::maxChanges` (default 200) — usse zyada changes chupchap
  chhod diye jaate hain. `includeMarkup = false` se add/remove/replace me sirf
  tag ka naam aata hai.
* `diffHtml("", "")` → `changed == false`.

### Response me `diff` kab aata hai (rule)

`LiveServer` har component ke liye:

1. naya HTML render karta hai → `effects.html` (hamesha).
2. purane snapshot se purana HTML bhi render karta hai (best-effort).
3. dono ka diff nikalta hai.
4. **agar `diff.toJson().dump().size() < effects.html.size()`** hai, to
   `effects.diff` bhi bhejta hai; warna nahi.

Matlab chhote component me `diff` key aati hi nahi (HTML hi chhota hai), aur bade
component me jahan sirf ek number badla ho, `diff` chhota padta hai aur bhej diya
jaata hai. `effects.html` phir bhi saath jaata hai — client jo samajhta hai wahi
use kare. Band karna ho to `setDiffEnabled(false)`.

---

## Kaise jodo

```cpp
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Live/Server.hpp>

nova::Router router;
router.get("/", homeHandler);

nova::Live::LiveServer live;
live.setPrefix("/live")
    .setCsrfToken("session-se-bana-token")
    .setUploadDir("storage/live-uploads")
    .setMaxUploadBytes(5u * 1024u * 1024u)
    .setRateLimit(120, 60);

live.registerRoutes(router);        // POST /live/message, POST /live/upload, GET /live/live.js

nova::Server server(router);
server.setHost("0.0.0.0").setPort(8080);
live.mount(server);                 // WebSocket /live/ws bhi (mount khud router set karta hai)
server.startAsync();
```

Ya WebSocket haath se:

```cpp
server.onWebSocket("/live/ws", [&live](nova::WebSocketConnection& ws,
                                       const nova::Http::Request& req) {
    live.attachWebSocket(ws, req);
});
```

Page me:

```html
<div wire:id="counter-1" wire:snapshot="<base64>" wire:name="counter">
  <span class="count">count: 0</span>
  <button wire:click="increment">+1</button>
</div>
<script src="/live/live.js"></script>
```

### LiveServer API ek nazar me

| Method | Default | Kya |
|---|---|---|
| `setPrefix(p)` | `"/live"` | routes ka prefix |
| `setCsrf(bool)` | `true` | CSRF check on/off |
| `setCsrfToken(t)` | khaali | static token (khaali + csrf on = fail-closed 419) |
| `setUploadDir(dir)` | `"storage/live-uploads"` | uploads kahan |
| `setMaxUploadBytes(n)` | 5 MB | isse bada → 413 |
| `setRateLimit(n, sec)` | `120 / 60` | fixed window; `n <= 0` = band |
| `setDiffEnabled(bool)` | `true` | `effects.diff` bheje ya nahi |
| `setUpdateHandler(fn)` | core ka `handleUpdate` | `fn(snapshot, updates, calls, outSnapshot, outEffects) -> bool` (`false` = 419) |
| `setRenderHandler(fn)` | registry + `renderComponentHtml` | `fn(snapshot) -> html` |
| `registerRoutes(router)` | — | teen HTTP routes |
| `mount(server)` | — | apna Router + WebSocket, dono server par |
| `handleMessage(req, res)` / `handleUpload(req, res)` / `handleScript(req, res)` | — | seedha call (tests / custom routing) |
| `handleSocketMessage(text)` | — | ek WS message → reply JSON |
| `attachWebSocket(ws, req)` | — | `Server::onWebSocket` ke handler me |
| `messagePath()` / `uploadPath()` / `scriptPath()` / `socketPath()` | — | poore paths |
| `resetRateLimit()` | — | rate limit counters saaf |

`setUpdateHandler` / `setRenderHandler` **testing seam** hai (transport ka apna
kaam test karne ke liye) — asli app me inhe lagane ki zarurat nahi, default
handlers `nova::Live::handleUpdate()` + `LiveRegistry::create(memo.name)` +
`renderComponentHtml()` use karte hain.

`LiveServer` ki copy state (`shared_ptr`) share karti hai — `registerRoutes()`
ke lambdas isliye hi `*this` ki copy rakhte hain, aur `mount()` ke baad original
object destroy ho jaye to bhi routes kaam karte rehte hain.

---

## Test

```cpp
// tests/Live/LiveTransportTest.cpp — offline, deterministic
NOVA_TEST_MAIN("nova::Live transport (LiveServer + HtmlDiff)") { ... }
NOVA_TEST_END();
```

Kya cover hota hai: message round-trip (update + call), do components ek
request me, galat base64/JSON/checksum → 419, galat body → 400, form
`payload` field, CSRF on/off/header/fail-closed, action ka exception → 200 +
error, `effects.diff` rule, upload happy path + 413 + 419 + 400, `/live/live.js`
ke headers, rate limit → 429 + reset, `handleSocketMessage`, prefix/paths,
`diffHtml` (text/attr/add/remove/replace/unchanged/JSON round-trip), aur asli
loopback socket par Router + Server ke through teen routes.

Component engine test me fake hai (`setUpdateHandler`/`setRenderHandler`) —
isliye ye test component core par depend nahi karta aur offline deterministic
rehta hai.
