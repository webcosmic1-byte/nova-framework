# Cache

Header: `#include <nova/Cache.hpp>` (ya `nova/Cache/Cache.hpp`, `MemoryCache.hpp`, `FileCache.hpp`)

`nova::Cache` — Laravel jaisa cache: memory (RAM) ya file (disk) driver, TTL, tags,
`remember`, counters. Value `nova::Json` hota hai (string, number, object, array, bool).

```cpp
#include <nova/Cache.hpp>

nova::Cache cache;                                    // memory (default)
nova::Cache disk = nova::Cache::file("cache");        // disk (folder khud ban jaata hai)

cache.put("name", nova::Json("Nova"), 60);            // 60 seconds TTL (0 = forever)
cache.get("name").asString();                         // "Nova"
```

## Basic

| Method | Kya karta hai |
|---|---|
| `put(key, value, ttl=0, tags={})` | value rakho; `ttl` seconds (0 = kabhi expire nahi) |
| `add(key, value, ttl=0)` | sirf agar key pehle se na ho (`false` = pehle se hai) |
| `get(key, default=Json())` | value, miss par default |
| `getString(key, default="")` / `getInt(key, default=0)` | typed read |
| `has(key)` | hai aur expire nahi hua? |
| `forget(key)` | hatao (`true` = kuch hataya) |
| `pull(key, default=Json())` | get + forget |
| `flush()` | sab saaf |
| `remember(key, ttl, fn)` | miss par `fn()` chalao, value cache me daal do |
| `increment(key, by=1)` / `decrement(key, by=1)` | counter (TTL wahi rehta hai) |
| `keys()`, `count()`, `driverName()`, `driver()` | info |

```cpp
// remember: mehnga kaam sirf ek baar
nova::Json price = cache.remember("price", 300, [] { return nova::Json(42); });

// counter
cache.increment("hits");      // 1
cache.increment("hits");      // 2
cache.decrement("hits");      // 1
```

## Tags

```cpp
cache.put("user:1", nova::Json(1), 60, {"users"});
cache.put("user:2", nova::Json(2), 60, {"users"});
cache.put("post:1", nova::Json(3), 60, {"posts"});

cache.flushTag("users");     // user:1 aur user:2 saaf, post:1 bacha rahega
```

Tag index `__tag:<naam>` key me rakha jaata hai (wo bhi `keys()` me dikhta hai).

## Drivers

| Driver | Banane ka tarika | Kahan |
|---|---|---|
| memory | `nova::Cache cache;` / `Cache::memory()` | process ke andar (fast, restart par gaya) |
| file | `Cache::file("cache")` | disk — ek file per key, `sha256(key).json` |

File driver me key me `/` ya `..` ho to bhi safe hai (file ka naam hash hota hai).
File ke andar: `{"key": "...", "expires": 0, "value": ...}` — `expires` epoch seconds
(0 = forever). Doosra `Cache::file(same_dir)` wahi values padhta hai.

## Apna driver

`nova::CacheDriver` inherit karo aur `nova::Cache driverPtr` wale constructor me do:

```cpp
class MyDriver : public nova::CacheDriver { /* fetch, store, remove, clear, keys, name */ };
nova::Cache cache(std::make_shared<MyDriver>());
```

Example: `examples/cache_example.cpp`
