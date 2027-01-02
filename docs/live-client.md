# nova::Live — browser runtime (client side)

Header: `#include <nova/Live/Assets.hpp>`

Ye document `resources/live.js` (browser runtime) aur usko serve karne wale
C++ helper `nova::Live::script()` / `scriptTag()` ke baare me hai.

Runtime plain **vanilla ES2020** JavaScript hai — koi build step nahi, koi
external library nahi (na koi reactive framework, na DOM-diff helper, na
bundler). Poora code ek IIFE ke andar band hai aur bahar sirf `window.Live`
(aur inline handlers ke liye `window.$wire`) aata hai.

---

## 1. Runtime kya karta hai

1. **Boot** — page load par (ya `DOMContentLoaded` par) `[wire:id]` elements
   dhoondhta hai, `wire:snapshot` (base64 JSON) decode karta hai aur har root
   ke liye ek component object banata hai.
2. **`$wire`** — har component ke liye ek proxy: prop padho/likho, method call
   karo. Inline scripts me seedha kaam karta hai:
   `<button onclick="$wire.increment()">`.
3. **Directives** — `wire:click`, `wire:model`, `wire:loading`, `wire:poll`,
   `wire:navigate` waqera (neeche poori table).
4. **Transport** — pehle WebSocket (`/live/ws`), socket na ho to `fetch` POST
   (`/live/message`). Ek hi tick ke saare updates **ek hi request** me jaate
   hain (batching), aur request in-flight ho to queue ruki rehti hai.
5. **DOM morph** — server ka `effects.html` (poora naya HTML) apne morph
   algorithm se existing root me diff hota hai: focus/selection/scroll bachte
   hain, `wire:key` se reorder hota hai, `wire:ignore` subtree chhoota nahi.
6. **Effects** — naya snapshot, morph, `dispatches` (DOM CustomEvent + listeners),
   `redirect`, `errors` (`$wire.$errors`, `wire:error`, `Live.on('error')`).
7. **Extras** — `Live.magic()`, `Live.batch()`, request cancel/dedupe,
   `Live.offline()` + auto-retry, `data-live-ignore` alias, debug logging,
   `Live.hook('request', ...) === false` se request cancel.

---

## 2. Page me kaise daalein

```cpp
#include <nova/Live/Assets.hpp>

// (a) inline: poora runtime <script> ke andar
html += nova::Live::scriptTag();            // "<script>...runtime...</script>"

// (b) alag URL se (route: GET /live/live.js -> script())
nova::Live::setScriptUrl("/assets/live.js");
html += nova::Live::scriptSrcTag();         // <script src="/assets/live.js"></script>
```

| Function | Kya deta hai |
|---|---|
| `nova::Live::script()` | poora runtime ka JS text (`std::string`, cached) |
| `nova::Live::scriptSize()` | JS ke kitne bytes |
| `nova::Live::scriptTag()` | `"<script>" + script() + "</script>"` |
| `nova::Live::scriptUrl()` | configured URL, warna default `/live/live.js` |
| `nova::Live::setScriptUrl(url)` | URL configure karo (khali string = default) |
| `nova::Live::scriptSrcTag()` | `<script src="<scriptUrl()>"></script>` |

Embedded JS `src/Live/Assets.cpp` me raw string **chunks** me hai aur
`resources/live.js` ke byte-identical hai (`tests/Live/LiveAssetsTest.cpp`
yahi assert karta hai). Ek hi bada literal nahi rakha kyunki MSVC ka
string-literal limit 65535 bytes hai.

Component root page HTML me aisa hota hai (server side render karta hai):

```html
<div wire:id="c1" wire:name="counter" wire:snapshot="<base64 snapshot JSON>">
  ...component ka html...
</div>
```

CSRF token teen jagah se aa sakta hai: `Live.config({ csrfToken })`,
`<meta name="csrf-token" content="...">` ya `<meta name="live-token" ...>`.
Wo `X-CSRF-Token` header aur body ke `_token` field dono me jaata hai.

---

## 3. `window.Live` API

| Call | Kya karta hai |
|---|---|
| `Live.start(scope?)` | `scope` (default `document`) me `[wire:id]` scan karke components boot karo (idempotent) |
| `Live.stop()` | sab components/timers/socket band, markers hatao |
| `Live.isStarted()` | boot hua hai ya nahi |
| `Live.find(id)` | us id ka component object (ya `null`) |
| `Live.all()` | saare components ka array |
| `Live.on(event, cb)` | Live-level listener; unsubscribe function return karta hai |
| `Live.off(event, cb)` | listener hatao |
| `Live.emit(event, detail)` | `window` par CustomEvent + Live listeners |
| `Live.hook(name, cb)` | hook lagao; unsubscribe function milta hai |
| `Live.directive(name, handler)` | custom `wire:name` directive register karo |
| `Live.magic(name, fn)` | `$wire.$name(...)` -> `fn(component, ...args)` |
| `Live.config({...})` | config merge (neeche list) |
| `Live.upload(component, property, files)` | multipart upload (component id / element / `$wire` / component object) |
| `Live.batch(fn)` | `fn` ke andar ke saare updates/calls ek hi request me |
| `Live.cancel(idOrNothing)` | queued (abhi bheji nahi gayi) updates/calls drop |
| `Live.offline()` | `true` jab aakhri request fail hui ho |
| `Live.navigate(url, {replace})` | SPA jaisa page swap (wahi kaam jo `wire:navigate`) |
| `Live.connect()` / `Live.disconnect()` | WebSocket kholo / band karo |
| `Live.wire(idOrEl)` | `$wire` proxy do (id, element ya khali = pehla component) |
| `Live.version` | runtime ka version string |

### Config keys

| Key | Default | Matlab |
|---|---|---|
| `uri` | `/live/message` | update endpoint (POST JSON) |
| `wsUri` | `null` | `null` = `location` se derive (`ws://host/live/ws`) |
| `uploadUri` | `/live/upload` | multipart upload endpoint |
| `csrfToken` | `null` | CSRF token (meta tag se bhi aa jaata hai) |
| `debug` | `false` | `true` = har round-trip console par |
| `ws` | `true` | WebSocket try karein? |
| `wsTimeout` | `15000` | ws reply ka intezaar (ms), phir fetch fallback |
| `wsMaxAttempts` | `5` | reconnect attempts, uske baad chhod do |
| `retry` | `true` | fail hone par auto-retry |
| `retryBase` / `retryMax` | `500` / `15000` | backoff (ms) |
| `pollDefault` | `2000` | `wire:poll` ka default interval |

`window.LiveConfig = {...}` script se pehle set ho to wo bhi load par merge
ho jaata hai.

### Hooks

| Hook | Kab | Arguments |
|---|---|---|
| `component.init` | component boot hua | `component` |
| `commit` | component ka payload request me gaya | `component, payload` |
| `request` | request bhejne se pehle | `component, payload` — **`false` return karo to wo request cancel** |
| `response` | reply aaya | `components[], response` |
| `error` | request fail | `error, components[]` |
| `morph` | morph shuru | `component, {el, to}` |
| `morph.updated` | morph khatam | `component, {el, changed}` |
| `dispatched` | server dispatch fire hua | `{name, params}` |

```js
Live.hook('request', (component, payload) => {
  if (component.name === 'chat' && !confirm('Bhej dein?')) return false;  // cancel
});
```

### Events (`Live.on` / `window` CustomEvent)

| Naam | Kab |
|---|---|
| `effects.dispatches[].name` | server ne dispatch bheja (detail = `params`) |
| `error` | `effects.errors` aaye (detail = `{id, name, errors}`) |
| `offline` / `online` | request fail / wapas online |
| `live:offline` | (DOM event) request fail |
| `navigate` | `wire:navigate` ka page swap hua |
| `ping`, `post-created`, ... | jo bhi server dispatch kare |

### `$wire` (per component)

| Access | Matlab |
|---|---|
| `$wire.count` | prop padho (dirty value pehle) |
| `$wire.count = 5` | prop likho -> dirty mark (request agle commit par) |
| `$wire.increment(1, 2)` | method call queue (Promise return karta hai, `effects.returns` se resolve) |
| `$wire.$get(name)` / `$wire.$set(name, value, live?)` | prop read/write (`live=false` -> commit nahi) |
| `$wire.$toggle(name)` | boolean ulta karo + commit |
| `$wire.$refresh()` | `$refresh` call (server dobara render kare) |
| `$wire.$commit()` | queued updates/calls bhej do |
| `$wire.$cancel()` | queued updates/calls drop |
| `$wire.$on(event, cb)` | us component ka listener |
| `$wire.$dispatch(event, params)` | local dispatch (window event + listeners) |
| `$wire.$watch(name, cb)` | prop badle to `cb(value, name)` |
| `$wire.$el` / `$wire.$id` / `$wire.$name` / `$wire.$data` | root element / id / component name / saara data |
| `$wire.$errors` | `effects.errors` ka object (`{prop: ['msg']}`) |
| `$wire.$reset(...names)` | props ko server ke aakhri snapshot par wapas |
| `$wire.$upload(property, files)` | file upload |
| `$wire.$myMagic(...)` | `Live.magic('myMagic', fn)` se register kiya magic |

`window.$wire` bhi hai: `$wire(idOrEl)` us component ka proxy deta hai, aur
seedha `$wire.count` pehle booted component par jaata hai (single-component
page par `onclick="$wire.increment()"` chal jaata hai).

> Note: nested prop ke liye dotted naam chalta hai (`wire:model="user.name"`,
> `$wire.$set('user.name', 'x')`) — updates map me wahi dotted key jaati hai.
> Deep proxy nahi hai, isliye `$wire.user.name = 'x'` se dirty mark **nahi**
> hota; poora object dobara assign karo (`$wire.user = {...}`).

---

## 4. Directives (`wire:*`)

`wire:name.mod1.mod2="value"` — modifiers `.` se alag hote hain.
`wire:on:event-name` me event ka naam colon ke baad aata hai.

| Directive | Value | Modifiers / notes |
|---|---|---|
| `wire:click` | `method(args)` | `.prevent` `.stop` `.self` `.once` `.ctrl` `.shift` `.alt` `.meta` `.debounce.250ms` `.throttle.250ms` |
| `wire:submit` | `method(args)` | form par; default `preventDefault`, `.prevent` bhi chalega |
| `wire:model` | prop | `.live` (har input par commit) `.blur` `.change` `.debounce.250ms` `.throttle.250ms` `.number` `.boolean` `.fill` (turant commit) — bina modifier = deferred (data turant, request agle commit par) |
| `wire:key` | key | morph me node identity (reorder/insert ke liye) |
| `wire:loading` | — | sirf loading ke dauraan dikhta hai (idle me `display:none`) |
| `wire:loading.class` | `"a b"` | loading me class add |
| `wire:loading.attr` | `"disabled"` | loading me attribute add (value na do to `disabled`) |
| `wire:loading.remove` | — | loading ke dauraan chhup jaata hai |
| `wire:loading.delay.200ms` | — | 200ms baad hi dikhega |
| `wire:target` | `"save,delete"` | sirf in methods ke liye (`$refresh` bare commit ke liye) |
| `wire:dirty` | — | dirty hone par dikhta hai |
| `wire:dirty.class` / `.attr` / `.remove` | | wahi tarah se |
| `wire:poll` | `method(args)` (default `$refresh`) | `.2s` `.500ms` interval, `.keep-alive` (tab hidden ho to bhi chale; default me ruk jaata hai) |
| `wire:ignore` | — | morph is subtree ko chhod deta hai |
| `wire:ignore.self` | — | element ke attributes morph hote hain, children nahi |
| `data-live-ignore` | — | `wire:ignore` ka alias |
| `wire:confirm` | `"Pakka?"` | click/submit se pehle `window.confirm` |
| `wire:navigate` | href (ya `href` attr) | SPA transition: fetch -> body morph -> `history.pushState` -> re-boot; `.replace` |
| `wire:init` | `method(args)` | element bind hone par ek baar |
| `wire:stream` | prop | `effects.streams[prop]` ka text element ke andar append hota hai (chunk-by-chunk streamed output) |
| `wire:show` | prop | prop truthy ho to dikhao, warna `display:none` |
| `wire:hide` | prop | ulta |
| `wire:error` | prop | `effects.errors[prop]` ka pehla message text me (khali ho to hidden) |
| `wire:on:event-name` | `method(args)` | dispatch/event par method call (`params` argument me jaata hai) |

Custom directive:

```js
Live.directive('copy', (el, value, modifiers, component) => {
  const onClick = () => navigator.clipboard.writeText(value);
  el.addEventListener('click', onClick);
  return () => el.removeEventListener('click', onClick);   // cleanup
});
// <button wire:copy="hello">Copy</button>
```

---

## 5. Wire protocol (fixed)

**Snapshot JSON** (root ke `wire:snapshot` me base64):

```json
{ "data": { "count": 5 },
  "memo": { "id": "c1", "name": "counter", "path": "/", "method": "GET", "checksum": "<hex hmac>" } }
```

**Update request** — `POST <uri>` (default `/live/message`), JSON:

```json
{ "_token": "<csrf>",
  "components": [
    { "snapshot": "<base64>", "updates": { "count": 6 },
      "calls": [ { "method": "increment", "params": [1] } ] }
  ] }
```

Headers: `Content-Type: application/json`, `X-CSRF-Token: <csrf>`, `X-Live: 1`,
aur `credentials: 'same-origin'`.

**Update response**:

```json
{ "components": [
    { "snapshot": "<base64 naya>",
      "effects": { "html": "<poora naya component HTML>",
                   "dispatches": [ { "name": "toast", "params": { "message": "hi" } } ],
                   "returns": [ 42 ],
                   "redirect": null,
                   "errors": { "email": ["Email galat hai"] } } }
  ] }
```

`effects.html` root element ke saath aata hai (`<div wire:id=... >...</div>`);
agar root na ho to runtime usko children ki tarah treat karta hai.

**WebSocket** — wahi JSON envelope `ws://host/live/ws` (ya `wsUri`) par.
Socket khula ho to request usi se jaati hai, reply usi message me aata hai
(ek time par ek request in-flight, isliye correlation ki zaroorat nahi).
Socket band/timeout ho to wahi body `fetch` POST se chali jaati hai.

**File upload** — `POST /live/upload`, `multipart/form-data`, fields:
`_token`, `snapshot` (base64), `property` (naam), `file`. Reply wahi response
envelope.

Runtime ki taraf se ek extra (optional) field: `effects.streams` —
`{ "log": "chunk of text" }` — `wire:stream="log"` wale element me append
hota hai.

---

## 6. Behaviour ki baareeki

- **Batching** — ek hi microtask me jitne updates/calls hue, sab ek request me.
  `Live.batch(fn)` se group karo (sync ya promise-returning `fn`).
- **Queue** — ek request in-flight ho to naya kaam ruka rehta hai aur uske
  baad agle round me chala jaata hai. `updates` map hai, isliye ek hi prop ki
  kai values me se sirf aakhri jaati hai (dedupe).
- **Superseded morph** — agar response aane se pehle us component ka naya
  commit queue me aa gaya, to snapshot/effects lag jaate hain par purana
  HTML wapas nahi thopa jaata (flicker nahi).
- **Offline / retry** — request fail hone par pending updates/calls wapas
  queue me jaate hain, `Live.offline()` `true` ho jaata hai aur backoff
  (`retryBase` * 2^n, `retryMax` tak) se dobara try hota hai. `window` ka
  `online` event aane par turant flush.
- **Morph** — attributes aur text update hote hain, naye nodes insert, hataye
  gaye nodes remove; `wire:key` se matching; `wire:ignore` subtree skip;
  `value` attribute focus wale input par nahi cheena jaata; focus/selection/
  scroll restore; morph ke baad `wire:loading`/`wire:dirty`/`wire:show`/
  `wire:hide`/`wire:error` dobara apply hote hain.
- **No globals** — sab kuch ek IIFE me; bahar sirf `window.Live` aur
  `window.$wire`.

---

## 7. Tests

| File | Kya |
|---|---|
| `tests/Live/LiveAssetsTest.cpp` | C++ (CI isko chalata hai): embedded JS non-empty, markers, `scriptTag()`, `script()` == `resources/live.js` (byte compare, file na mile to size + FNV-1a hash), `scriptUrl()` |
| `tests/js/live.test.mjs` | Node script (CI me nahi): fake DOM par boot, `wire:click`, request body ka shape, morph, dispatches, `$wire`, batching, model, loading, errors, hooks, WS + fetch fallback, poll, offline/retry |

```bash
node tests/js/live.test.mjs        # "ALL CHECKS PASSED" print karta hai
```

---

## 8. Browser support

Runtime **ES2020** hai: `Proxy`, optional chaining jaisa syntax nahi bhi
chahiye, `const/let`, arrow functions, `Map`, `Promise`, `async`-free
promise chains, `TextEncoder`/`TextDecoder` (na ho to `escape`/`unescape`
fallback), `queueMicrotask` (na ho to `Promise.resolve().then`).

Chalne wale browsers: Chrome/Edge 80+, Firefox 74+, Safari 13.1+ (aur unke
mobile versions). IE11 support nahi hai. `wire:navigate` ke liye `DOMParser`
aur `history.pushState` chahiye (na ho to poora page load ho jaata hai).
