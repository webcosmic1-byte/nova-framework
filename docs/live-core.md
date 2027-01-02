# nova::Live — component core (wave 1)

Header: `#include <nova/Live.hpp>` (ya alag-alag `nova/Live/Component.hpp`,
`nova/Live/LiveRegistry.hpp`, `nova/Live/LiveEnvelope.hpp`)

`nova::Live` = nova ka **server-driven reactive component layer** (Livewire jaisa).
Component ka state server par rehta hai; client sirf chhote-chhote update
bhejta hai (property changes + action calls), server naya HTML + naya snapshot
wapas deta hai. Client JS ko state khud nahi rakhni padti.

**Wave 1 (ye document) = component core.** Isme hai: properties, lifecycle
hooks, actions, computed properties, validation, events, snapshot + HMAC
checksum, children (nested components), ek chhota registry aur update
envelope helper. Template directives, HTTP/WebSocket transport aur client JS
agle waves me isi API ke upar bante hain.

Koi socket, koi network, koi file — sab kuch in-process hai. Transport agent
sirf `renderComponentHtml()` aur `handleUpdate()` bulata hai.

```cpp
#include <nova/Live.hpp>

class Counter : public nova::Live::Component {
public:
    Counter() {
        setName("counter");                       // registry me yahi naam
        addProperty("count", nova::Json(0));      // property + default
        addProperty("label", nova::Json("Nova Live"));
        lockProperty("label");                    // client badal nahi sakta
        addRule("label", "required|string|min:3"); // validation

        addComputed("doubled", [this] {           // lazy + per-request cache
            return nova::Json(get("count").toInt() * 2);
        });

        addAction("increment", [this](const std::vector<nova::Json>& args) {
            const int by = args.empty() ? 1 : args[0].toInt();
            set("count", nova::Json(get("count").toInt() + by));
            dispatch("counter-changed", nova::Json::object({{"count", get("count")}}));
            return nova::Json(get("count"));      // response ke returns me jaata hai
        });
    }

    void mount() override    { /* pehli baar */ }
    void hydrate() override  { /* snapshot load hone ke baad */ }
    void dehydrate() override{ /* snapshot likhne se pehle */ }

    std::string render() override {
        return "<button wire:click=\"increment\">+1</button>"
               "<span>" + get("count").dump() + "</span>"
               "<span>" + computedValue("doubled").dump() + "</span>";
    }
};
```

## Poora flow (transport agent kya karta hai)

```cpp
// 1. registry — startup par ek baar
nova::Live::LiveRegistry::instance().add("counter", [] {
    return std::make_shared<Counter>();
});

// 2. pehla render (GET request)
auto c = nova::Live::LiveRegistry::instance().create("counter");
c->mount();
std::string html = nova::Live::renderComponentHtml(*c);   // <div wire:id=.. wire:snapshot=.. wire:name=..>..</div>

// 3. update (POST/WebSocket)
nova::Json snapshot = nova::Live::decodeSnapshot(base64FromClient);
nova::Json newSnapshot;
nova::Json result = nova::Live::handleUpdate(snapshot, updates, calls, newSnapshot);
// result = {"ok":true,"effects":{"html":...,"dispatches":[...],"returns":[...],"redirect":null,"errors":{...}}}
// client ko bhejo: {"snapshot": nova::Live::encodeSnapshot(newSnapshot), "effects": result["effects"]}

// ya seedha request ke ek "components[i]" element se:
nova::Json wireElement = nova::Live::handleComponentRequest(componentEntry);
```

## API table — `nova::Live::Component`

### Properties

| Method | Kya karta hai |
|---|---|
| `addProperty(name, default = null)` | property declare karo (constructor me) |
| `hasProperty(name)` / `propertyNames()` | hai? / declaration order me naam |
| `get(name)` | value; property na ho to computed property try karta hai, warna `null` |
| `set(name, value)` | server-side set — `updating` → assign → cache saaf → `updated`. `false` = veto |
| `setFromClient(name, value)` | client se aayi value: locked check → validation → `set()`. reject par value apply nahi hoti |
| `data()` | saari properties ka JSON object |
| `loadData(json)` | bina hook/validation ke props bhar do (nayi key property ban jaati hai) |
| `lockProperty(name, locked = true)` / `isLocked(name)` / `lockedProperties()` | client ke liye property band |
| `urlSync(name, alias = "", replaceHistory = false)` / `isUrlSynced(name)` / `urlSynced()` | query-string binding ka metadata (`UrlSync{name, alias, defaultValue, replaceHistory}`) |

`set()` ka hook order: `updating(name, value)` → assign → computed cache clear →
`updated(name)`. `updating` `false` return kare ya exception throw kare to value
lagti nahi aur (exception wale case me) `errors()["component"]` me message aata hai.

### Lifecycle hooks (sab default khaali, `render()` pure virtual)

| Hook | Kab chalta hai |
|---|---|
| `mount()` | registry se create hone ke baad (transport bulata hai) |
| `hydrate()` | `fromSnapshot()` ke andar, data load hone ke **baad** |
| `dehydrate()` | `handleUpdate()` ke andar, snapshot likhne se **pehle** |
| `updating(name, value)` → `bool` | property badalne se pehle; `false`/throw = veto |
| `updated(name)` | property badal jaane ke baad |
| `rendering()` / `rendered()` | `renderComponentHtml()` me `render()` ke aas-paas |
| `render()` → `std::string` | pure virtual — component ka andar ka HTML |

### Actions

| Method | Kya karta hai |
|---|---|
| `addAction(name, fn)` | `fn(args) -> Json`; same naam dobara = replace |
| `hasAction(name)` / `actionNames()` | |
| `callAction(name, args = {})` → `ActionResult{ok, value, error}` | kabhi throw nahi; unknown action / exception = `ok:false` + component error |

### Computed properties

| Method | Kya karta hai |
|---|---|
| `addComputed(name, fn)` | lazily compute hoti hai |
| `computedValue(name)` | pehli baar `fn()`, phir cache se. unknown = `LiveError` |
| `isComputedCached(name)` | cache me hai? |
| `unsetComputed(name)` / `unsetComputed()` | cache saaf |

**Invalidation rule (simple, documented):** koi bhi property set
(`set`/`setFromClient`/`loadData`) aur `fromSnapshot()` **poora** computed cache
saaf kar deta hai. Per-dependency tracking nahi hai — ek request me cache
utni hi der zinda rehti hai jitni der me koi property na badle.

### Validation

| Method | Kya karta hai |
|---|---|
| `addRule(prop, "required\|min:3\|email")` / `setRules(map)` / `rules()` | rules |
| `validate()` | saari rules current data par; `errors()` bhar jaata hai; `true` = pass |
| `validateOnly({props})` | sirf di gayi properties (baaki errors saaf) |
| `validateValue(prop, value, outMessages)` | ek value ko rules par tol do (data chhua bina) |
| `resetValidation()` | error bag saaf |
| `errors()` | `prop -> [messages]`; component-level errors key `"component"` me |
| `hasErrors()` | |
| `setMessages(map)` | custom messages: key `"field.rule"` ya `"rule"`, text me `:attribute`, `:value`, `:param` |
| `addError(prop, msg)` / `addComponentError(msg)` | haath se error |

Supported rules: `required`, `nullable`, `string`, `integer`, `numeric`,
`boolean`, `array`, `min:N`, `max:N`, `size:N`, `between:A,B`, `in:a,b,c`,
`regex:PATTERN`, `email`, `url`, `date`, `confirmed` (field `_confirmation` se
match), `same:otherField`.

- `min`/`max`/`size`/`between`: string par **characters** (UTF-8 code points),
  array par **count**, number par **value**.
- Laravel jaisa: khaali value (`null`, `""`, `[]`, `{}`) par sirf `required`
  lagta hai, baaki rules skip ho jaate hain.
- **Failed validation ka change apply NAHI hota** — `setFromClient()` false
  deta hai, purani value bani rehti hai, error bag me message aata hai.

### Events

| Method | Kya karta hai |
|---|---|
| `dispatch(name, payload = null)` | client ko bhejne ke liye record (`dispatchedEvents()` me) |
| `dispatchLocal(name, payload)` | record + apne listeners turant chalao |
| `listen(eventName, actionName)` | client event → action (ek event par kai action) |
| `listeners()` | `event -> [actions]` |
| `fireListeners(eventName, payload)` | registered listeners abhi chalao (record nahi karta); return = kitne chale |
| `dispatchedEvents()` / `clearDispatchedEvents()` | `[{"name":..,"params":{..}}]` |

`params` = payload agar wo object hai; payload `null` ho to `{}`; warna
`{"value": payload}`. Listener ka action payload ko **ek hi arg** ke roop me paata hai.

### Identity + snapshot

| Method | Kya karta hai |
|---|---|
| `id()` / `setId(id)` | random id (32 hex, OS CSPRNG), pehli render par |
| `name()` / `setName(name)` | registry naam, e.g. `"counter"` |
| `path()` / `setPath(p)` , `method()` / `setMethod(m)` | page ka path/method (memo me) |
| `snapshotJson()` | `{"data":{..},"memo":{id,name,path,method,checksum[,children]}}` |
| `memoJson()` | memo checksum ke bina |
| `fromSnapshot(json)` | checksum verify → state load → `hydrate()`; tamper par `LiveError` |
| `Component::setChecksumSecret(secret)` / `checksumSecret()` | process-wide HMAC secret |
| `Component::checksumOf(data, memo, secret = "")` | canonical JSON par HMAC-SHA256 (hex) |
| `redirectTo(url, replace = false)` / `redirectUrl()` / `clearRedirect()` | `effects.redirect` me jaata hai |

### Children

| Method | Kya karta hai |
|---|---|
| `addChild(childId, snapshotJson)` | bacche ka snapshot `memo.children[childId]` me |
| `hasChild(id)` / `children()` / `childSnapshots()` / `clearChildren()` | |

`children` key memo me sirf tab aati hai jab koi child ho.

## `nova::Live::LiveRegistry`

| Method | Kya karta hai |
|---|---|
| `LiveRegistry::instance()` | process-wide registry (`handleUpdate` ise use karta hai) |
| `add(name, factory)` | `factory = [] { return std::make_shared<Counter>(); }`; same naam = replace |
| `create(name)` | naya component, ya `nullptr` (throw nahi) |
| `createOrThrow(name)` | wahi, par naam na mile to `LiveError` |
| `has(name)` / `names()` / `remove(name)` / `clear()` / `size()` | |

## Envelope helpers (`nova/Live/LiveEnvelope.hpp`)

| Function | Kya karta hai |
|---|---|
| `encodeSnapshot(json)` | snapshot → standard base64 (padded) |
| `decodeSnapshot(base64)` | base64 → snapshot Json; galat input = `LiveError` |
| `renderComponentHtml(component, outSnapshot = nullptr)` | `rendering()` → `render()` → `rendered()` → snapshot → wrapper `<div wire:...>` |
| `handleUpdate(component, snapshotJson, updates, calls, outSnapshot)` | ek component ka update chalata hai |
| `handleUpdate(snapshotJson, updates, calls, outSnapshot, registry = nullptr)` | memo.name se component banata hai (`nullptr` = `LiveRegistry::instance()`) |
| `handleComponentRequest(entry, registry = nullptr)` | request ke ek `components[i]` element → `{"snapshot": "<base64 new>", "effects": {...}}` |
| `generateComponentId()` | naya 32-hex id |

`handleUpdate` ka order: **snapshot verify + hydrate → updates (locked →
validation → hooks) → calls (array ke order me) → dehydrate → render → naya
snapshot**. JSON object ke keys sorted order me aate hain (nova::Json object
`std::map` hai), isliye update ka order deterministic hai.

## Wire shape (sab agents isi par agree karte hain)

Component root element (HTML):

```html
<div wire:id="<id>" wire:snapshot="<base64>" wire:name="<name>"> ...render()... </div>
```

Base64: **standard alphabet (RFC 4648 section 4), `+` `/` aur `=` padding ke
saath** — yani `nova::Base64::encode()` ka seedha output. Attribute values
`nova::Html::escapeAttribute()` se escape hote hain.

Snapshot JSON:

```json
{"data": {"count": 0, "label": "Nova Live"},
 "memo": {"id": "…", "name": "counter", "path": "/", "method": "GET",
          "checksum": "<hex hmac>",
          "children": {"<childId>": {"data": {…}, "memo": {…}}}}}
```

Update request body:

```json
{"_token": "<csrf>",
 "components": [{"snapshot": "<base64>",
                 "updates": {"count": 5},
                 "calls": [{"method": "increment", "params": [2]}]}]}
```

Update response body:

```json
{"components": [{"snapshot": "<base64 new>",
                 "effects": {"html": "<full new HTML>",
                             "dispatches": [{"name": "counter-changed", "params": {"count": 7}}],
                             "returns": [7],
                             "redirect": null,
                             "errors": {"label": ["Property [label] is locked."]}}}]}
```

`handleUpdate()` ka return (transport isko `effects` ke roop me wire par bhejta hai):

```json
{"ok": true,
 "effects": {"html": "…", "dispatches": [], "returns": [], "redirect": null, "errors": {}}}
```

Fail hone par (checksum galat / component unknown / shape galat):

```json
{"ok": false, "error": "<wajah>",
 "effects": {"html": "", "dispatches": [], "returns": [], "redirect": null,
             "errors": {"component": ["<wajah>"]}}}
```

`ok:true` hone par bhi `effects.errors` bhara ho sakta hai — validation fail ek
handled case hai (Livewire jaisa), request fail nahi.

## Security notes

1. **Checksum (HMAC-SHA256).** Snapshot client ke paas jaata hai, isliye client
   use badal sakta hai. Isliye `memo.checksum` = `HMAC-SHA256(secret,
   canonical(data + memo-without-checksum))`, hex me. Canonical text = compact
   JSON dump, keys sorted (nova::Json ka object `std::map` hai, isliye dump
   hamesha ek hi text deta hai). Verify `Hmac::equals()` (constant-time) se
   hota hai. **Tampered snapshot `fromSnapshot()` me `LiveError` throw karta
   hai aur kuch bhi load nahi hota** — chup-chaap accept kabhi nahi.
   `handleUpdate()` us exception ko pakad kar `ok:false` deta hai.
   Secret `Component::setChecksumSecret(secret)` se set karo (process-wide).
   Set na karo to ek built-in default lagta hai — **production me apna secret
   set karna zaroori hai**, warna koi bhi valid snapshot bana sakta hai. Secret
   badalne par purane saare snapshot invalid ho jaate hain (ye achha hai:
   deploy par sab client state reset).
2. **Locked properties.** `lockProperty(name)` wali property client kabhi nahi
   badal sakta — `setFromClient()` / `handleUpdate()` us update ko reject karta
   hai aur error bag me `Property [x] is locked.` daalta hai. Server-side
   `set()` par ye rok nahi lagti (server khud bhrosa hai).
3. **Validation.** Client se aayi value pehle us property ke rules par tolti
   hai; fail hone par **change apply hi nahi hota** (purani value bani rehti
   hai) aur error bag response me jaata hai. Unknown property ka update bhi
   reject hota hai (`Unknown property [x].`).
4. **Actions.** Sirf `addAction()` se register kiye naam chalte hain; unknown
   naam error hai, crash nahi. Action ka exception pakda jaata hai
   (`errors.component`). Action ke andar `set()` server-side set hai — yani
   action khud jo chahe badal sakta hai, isliye action ke andar aane wale
   params par bharosa mat karo, khud validate karo.
5. **`html` client ke browser me daala jaata hai.** `render()` ka output
   trusted hai (aapka code) — user ka data daalne se pehle
   `nova::Html::escape()` karo.
6. **Errors kabhi bahar nahi jaate.** `handleUpdate()` ka poora update path
   catch karta hai — koi bhi component error response ke `effects.errors` me
   aata hai, process crash nahi hota.

## Example

`examples/live_counter.cpp` — Counter component (property, locked property,
validation rule, action, computed) ko render karke HTML + snapshot print karta
hai, phir ek update chalata hai (count badla + increment(2) + locked label ki
koshish), ek validation fail dikhata hai aur ek tampered snapshot reject karwata hai.

```
cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
./build/example_live_counter
```

## Tests

`tests/Live/LiveCoreTest.cpp` (auto-discovered, koi CMake change nahi) — 303 checks:
property get/set + hook order, `updating` veto (false aur exception), locked
property reject, validation pass/fail (invalid change apply nahi hota), saare
rules, computed caching + invalidation, actions (args, unknown, exception),
events (dispatch/listen/dispatchLocal), snapshot round-trip, checksum verify +
tamper reject + secret badalna, registry, `renderComponentHtml` ka wire shape,
`handleUpdate` end-to-end (updates + calls + errors + tampered snapshot),
children snapshots, `handleComponentRequest`.

## Aage ke waves (iske upar bante hain)

- template directives (`wire:click`, `wire:model`, `@live` …) — `render()` ke andar
- HTTP/WebSocket transport — `handleComponentRequest()` / `handleUpdate()` call karega
- client JS — `wire:id` / `wire:snapshot` padhega, `effects` consume karega
- extras: polling, `wire:key`, file uploads, `urlSync` ka asli URL handling
  (`UrlSync` metadata isi ke liye wave 1 me rakha hai)
