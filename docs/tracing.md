# Tracing — request id, spans, current span, JSON export

Header: `#include <nova/Tracing.hpp>`

Namespace: `nova::Tracing`.

```cpp
#include <nova/Tracing.hpp>

std::string rid = nova::Tracing::newRequestId();       // "req-9f2c1a7b4d0e6f83"

auto span = nova::Tracing::Tracer::global().startSpan("GET /users");
span->setAttribute("http.method", "GET").setAttribute("http.status", 200);
// ... kaam ...
nova::Tracing::Tracer::global().record(span);          // end + collect

std::cout << nova::Tracing::Tracer::global().exportJsonString(2);
```

RAII ke saath (recommended):

```cpp
int count = nova::Tracing::trace("db.query", []{
    nova::Tracing::currentSpan()->setAttribute("db.system", "sqlite");
    return loadRows();
});
```

## Ids

| Function | Kya deta hai |
|---|---|
| `newTraceId()` | 32 hex chars |
| `newSpanId()` | 16 hex chars |
| `newRequestId()` | `"req-"` + 16 hex chars |
| `randomHex(bytes)` | `2*bytes` lowercase hex |

## Span

| Method | Kya karta hai |
|---|---|
| `setAttribute(key, string / const char* / int / long long / double / bool)` | attribute (chainable) |
| `attribute(key, fallback = "")` / `attributeCount()` / `attributes()` | padho |
| `addEvent(name)` / `events()` / `eventCount()` | span ke andar ke events |
| `setStatus(ok, message = "")` / `ok()` / `statusMessage()` | status |
| `end()` / `ended()` | band karo (ek hi baar asar) |
| `durationMs()` / `durationSeconds()` | end se pehle = ab tak ka |
| `startEpochMs()` / `endEpochMs()` | wall clock ms |
| `name()` / `traceId()` / `spanId()` / `parentId()` / `isRoot()` | identity |
| `toJson()` / `toJsonString(indent = -1)` | export |

## Tracer

| Method | Kya karta hai |
|---|---|
| `startSpan(name, parent = nullptr)` | naya span (parent optional) |
| `startChild(name)` | current span ka child |
| `record(span)` | end + finished list me daalo |
| `finished()` / `finishedCount()` / `startCount()` / `clear()` | collection |
| `setMaxFinished(n)` / `maxFinished()` | purane spans gir jaate hain (default 1024) |
| `setEnabled(bool)` / `enabled()` | off = record kuch nahi |
| `setLogHook(bool)` / `logHook()` | on = finished span `nova::Log` me debug line |
| `exportJson()` / `exportJsonString(indent = -1)` | JSON array |
| `Tracer::global()` | global tracer |

## Current span (thread-local)

| Function | Kya karta hai |
|---|---|
| `currentSpan()` | is thread ka current span (ya `nullptr`) |
| `setCurrentSpan(span)` / `clearCurrentSpan()` | manually set |

Har thread ka apna current span hota hai — do threads ek dusre ko affect nahi karte.

## SpanScope + trace()

| API | Kya karta hai |
|---|---|
| `SpanScope(name, Tracer* = nullptr)` | parent = current span; current ban jaata hai |
| `~SpanScope()` | span end + record; current wapas parent |
| `span()` / `get()` / `name()` / `end()` | access / jaldi band karo |
| `trace(name, fn)` | scope ke andar `fn()` chalao, return value wapas |

- Exception propagate ho to span ka status `ok = false`, message `"exception"`.
- `trace()` void aur non-void dono lambdas ke saath chalta hai.
- `SpanScope` ka tracer default `Tracer::global()` hai; test me local tracer pass karo.

## JSON export shape

```json
[
  {
    "name": "GET /users",
    "traceId": "5f0c...",
    "spanId": "9a1b...",
    "parentId": "",
    "startMs": 1767225600000,
    "endMs": 1767225600012,
    "durationMs": 12.4,
    "ok": true,
    "attributes": {"http.method": "GET"},
    "events": ["row-read"]
  }
]
```

## nova::Log ke saath

```cpp
nova::Tracing::Tracer::global().setLogHook(true);
```

Har finished span ek `DEBUG` line ban jaata hai:
`span GET /users trace=... span=... parent=... duration=12.4ms` (error par
`status=error <message>` bhi). Default off hai.
