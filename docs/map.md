# Map (string key -> Json value)

Header: `#include <nova/Map.hpp>`

`nova::Map` ek key-value map hai (andar `std::map<std::string, Json>`).

```cpp
#include <nova/Map.hpp>

nova::Map m = {{"name", "Nova"}, {"port", 8080}};
m.get("name").asString();        // "Nova"
m.getInt("port", 80);            // 8080
m.has("name");                   // true
m.set("debug", true).remove("port");
m.toJson();                      // {"debug":true,"name":"Nova"}
```

## Banana / nikalna

`Map{}`, `Map::of({{...}})`, `Map::fromJson(jsonObject)`, `toJson()`, `toStdMap()`,
`size()`, `count()`, `isEmpty()`, `isNotEmpty()`.

## Access

`has(key)`, `contains(key)`, `get(key, default)`, `getString(key, default)`,
`getInt(key, default)`, `getDouble(key, default)`, `getBool(key, default)`,
`first(default)`, `last(default)`, `firstKey(default)`, `lastKey(default)`.

## Change (chainable)

`set(key, v)`, `setMany(initializer_list)` / `setMany(Map)`, `remove(key)`, `clear()`,
`merge(other)` (other jeetta hai), `update(other)` (merge jaisa),
`setDefault(key, v)` (sirf jab key na ho).

## Views

`keys()`, `values()`, `items()` (vector of `pair<string, Json>`), `keysSorted()`.

## Transform (naya Map)

`filter(pred)`, `reject(pred)`, `map(fn)`, `only(keys)`, `except(keys)`,
`flip()` (string values hi), `sortByKeys(ascending)` (Map ka storage `std::map` hai,
isliye keys hamesha ascending rehti hain — `ascending` flag ignore hota hai),
`each(fn)`, `hasValue(value)`, `keyOf(value)` ("" jab na mile).

Compare: `==`, `!=`.

Example file: `examples/map_example.cpp`
