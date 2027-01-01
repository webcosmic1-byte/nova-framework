# DevServer (hot reload)

Header: `#include <nova/DevServer.hpp>`

Dev ke waqt folder watch karo, badlav ko debounce karo, aur browser ko SSE
se "reload" bhejo. Watch ke liye `nova::FileWatcher` hi use hota hai
(mtime + size, koi OS API nahi) — isliye Windows par bhi chalta hai.

```cpp
#include <nova/DevServer.hpp>

nova::Router router;
nova::DevServer dev("public");                 // is folder ko dekho (recursive)
dev.setEndpoint("/__nova/dev")                 // SSE endpoint (default yahi)
   .setDebounceMs(150)                         // 150ms ke andar ke changes = ek event
   .setExtensions({".html", ".css", ".js"})    // khaali = sab files
   .onChange([](const nova::ChangeEvent& e) {  // rebuild / restart yahan
        // e.path, e.kind ("created"|"modified"|"deleted"), e.timeMs
   });
dev.attach(router);                            // SSE + script route add

// page ke HTML ke ant me:
res.setBody(html + nova::DevServer::liveReloadScript());

// poll loop (ya dev.start() se background thread):
while (true) { dev.poll(); }
```

Browser side me kya hota hai: `liveReloadScript()` ek `EventSource` kholta hai
jo `event: reload` aane par `window.location.reload()` kar deta hai.

## API

`nova::DevServer`

| Member | Kya karta hai |
|---|---|
| `DevServer(watchDirectory = "")` | watcher banata hai |
| `setWatchDirectory(dir)` | folder set karo (snapshot dobara) |
| `setEndpoint(path)` | SSE endpoint, default `/__nova/dev` |
| `setScriptPath(path)` | script route, default `/__nova/dev.js` |
| `setDebounceMs(ms)` | itne ms ke andar ke changes ek event; `0` = turant |
| `setExtensions({".html", ...})` | sirf in extensions ki files; khaali = sab |
| `setRecursive(bool)` | andar ke folders bhi dekho (default true) |
| `setRecheckMs(ms)` | background thread ka interval (default 100) |
| `onChange(callback)` | har change par `ChangeEvent` |
| `onReload(callback)` | debounce ke baad, poore batch ke saath |
| `attach(router)` | `GET <endpoint>` (SSE) + `GET <scriptPath>` routes add karo |
| `poll()` | ek scan; jo events fire hue wo return |
| `pollFor(ms)` | jab tak kuch fire na ho ya time khatam |
| `touch(path)` | nakli change (build tool / test) — turant fire |
| `ssePayload(events)` | SSE ka text (`retry:` + `event: reload` + `data: {...}`) |
| `lastPayload()`, `eventCount()`, `hasPending()` | haalat |
| `start()` / `stop()` / `isRunning()` | background polling thread |
| `static liveReloadScript(endpoint = "/__nova/dev")` | `<script>` snippet |

`nova::ChangeEvent`: `path`, `kind` (`"created"` / `"modified"` / `"deleted"`),
`timeMs` (epoch ms).

## SSE endpoint kya bhejta hai

```
retry: 1000
event: reload
data: {"event":"reload","count":1,"files":["public/index.html"],"time":1767225600000}

```

`Content-Type: text/event-stream`, `Cache-Control: no-cache`,
`X-Accel-Buffering: no`. Koi change hua hi nahi to pehla connection
`event: hello` wala payload paata hai.

Endpoint snapshot-style hai: har connection ko latest event milta hai aur
response band ho jata hai; `retry: 1000` ki wajah se browser ka `EventSource`
khud dobara jud jata hai. Isliye ek lambi chal rahi connection ka intezaar
nahi karna padta — aur test bhi deterministic rehta hai.

## Debounce kaise kaam karta hai

1. `poll()` watcher se changes leta hai aur `pending_` me daal deta hai
   (ek hi file ke kai events ek me mil jaate hain).
2. Pehla change aane par `pendingSince` set hota hai.
3. `now - pendingSince >= debounceMs` hone par poora batch fire hota hai —
   `onChange` har event ke liye, `onReload` ek baar poore batch ke liye.
4. `debounceMs == 0` ho to usi `poll()` me fire ho jata hai.

## Kya configure karna padta hai

- Watch directory dev server ke process se readable honi chahiye.
- `attach(router)` ke baad `DevServer` ko `Router` se zyada jeena hai
  (handler `this` pakadta hai) — dev server object ko poore program tak jilao.
- Production build me `DevServer` mat lagao; `liveReloadScript()` bhi sirf
  dev mode me inject karo.
- FileWatcher mtime + size dekhta hai — ek hi tick me hui same-size change
  (mote mtime resolution wale filesystem par) pakdi nahi ja sakti. Build tool
  se aisa change ho to `touch(path)` bula lo.
- `start()` ka background thread `recheckMs` par poll karta hai; `stop()`
  join karta hai — program band karne se pehle `stop()` bulao.
