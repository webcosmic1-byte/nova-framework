# Telemetry — counters, gauges, histograms, Prometheus export

Header: `#include <nova/Telemetry.hpp>`

Namespace: `nova::Telemetry`. Sab thread-safe hai.

```cpp
#include <nova/Telemetry.hpp>

auto& req = nova::Telemetry::counter("http_requests_total", {{"method", "GET"}}, "total requests");
req.inc();

auto& mem = nova::Telemetry::gauge("memory_bytes");
mem.set(1024);

auto& lat = nova::Telemetry::histogram("request_seconds", {}, "latency");
lat.observe(0.012);

std::cout << nova::Telemetry::render();        // Prometheus text format
nova::Json snap = nova::Telemetry::snapshot(); // JSON snapshot
```

## Metrics

| Class | Methods |
|---|---|
| `Counter` | `inc(delta = 1)` (negative ignore), `value()`, `reset()` |
| `Gauge` | `set(v)`, `inc(d = 1)`, `dec(d = 1)`, `value()`, `reset()` |
| `Histogram` | `observe(v)`, `count()`, `sum()`, `mean()`, `bounds()`, `buckets()`, `quantile(q)`, `reset()` |

Sab me: `name()`, `help()`, `labels()`, `type()`.

`Histogram` fixed buckets rakhta hai:

- `buckets()` = **cumulative** counts, size = `bounds().size() + 1` (last = `+Inf`).
- `quantile(q)` = approximate (bucket ki upper bound) — `0` agar data nahi.
- `Histogram::defaultBounds()` = latency seconds (`0.005 ... 10.0`).
- `Histogram::linearBounds(start, step, count)` = apne buckets.
- NaN observations ignore hote hain, duplicate/unsorted bounds sort ho jaate hain.

`ScopedTimer` ek histogram me scope ka time observe karta hai:

```cpp
{
    nova::Telemetry::ScopedTimer timer(lat);
    doWork();
}   // lat.observe(elapsed seconds)
```

## Registry

| Method | Kya karta hai |
|---|---|
| `counter(name, labels = {}, help = "")` | wahi naam+labels dobara maango to **wahi** object |
| `gauge(...)` / `histogram(name, labels, help, bounds)` | wahi tarah |
| `has(name)` / `metricCount()` / `names()` / `clear()` | registry |
| `setPrefix("nova_")` / `prefix()` | saare metric names ka prefix |
| `render()` (alias `renderPrometheus()`) | Prometheus text format |
| `snapshot()` / `snapshotText(indent = 2)` | `nova::Json` snapshot |
| `Registry::global()` | global registry |

Global shortcuts: `counter()`, `gauge()`, `histogram()`, `render()`,
`snapshot()`, `reset()`.

## Prometheus text format

```
# HELP http_requests_total total requests
# TYPE http_requests_total counter
http_requests_total{method="GET"} 5
# TYPE request_seconds histogram
request_seconds_bucket{le="0.005"} 1
...
request_seconds_bucket{le="+Inf"} 4
request_seconds_sum 3.15
request_seconds_count 4
```

HTTP handler me seedha:

```cpp
server.get("/metrics", [](const nova::Request&, nova::Response& res) {
    res.header("Content-Type", "text/plain; version=0.0.4");
    res.send(nova::Telemetry::render());
});
```

## JSON snapshot

```json
{
  "counters":   [{"name":"http_requests_total","help":"total requests","value":5,"labels":{"method":"GET"}}],
  "gauges":     [{"name":"memory_bytes","help":"","value":1024,"labels":{}}],
  "histograms": [{"name":"request_seconds","count":4,"sum":3.15,"labels":{},
                  "buckets":[{"le":0.005,"count":1}, ...]}]
}
```

## Helpers

| Function | Kya karta hai |
|---|---|
| `sanitizeMetricName(s)` | invalid chars -> `_` (Prometheus naam rules) |
| `escapeLabelValue(s)` | `\` `"` newline escape |
| `metricTypeName(MetricType)` | `"counter"` / `"gauge"` / `"histogram"` |
