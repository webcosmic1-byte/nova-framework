# Uuid

Header: `#include <nova/Uuid.hpp>`

128-bit UUID: v3 (name-based, MD5), v4 (random), v5 (name-based, SHA-1).

```cpp
#include <nova/Uuid.hpp>

nova::Uuid a = nova::Uuid::v4();                              // random
nova::Uuid b = nova::Uuid::v5(nova::Uuid::dns(), "www.example.com");
nova::Uuid c = nova::Uuid::v3(nova::Uuid::url(), "https://example.com");
a.toString();          // "68b78bbe-b023-4c01-b12e-e72379371589"
a.version();           // 4
nova::Uuid d("6ba7b810-9dad-11d1-80b4-00c04fd430c8");         // parse
```

## Factories

`nil()`, `max()`, `random()` (v4 jaisa), `v3(ns, name)`, `v4()`, `v5(ns, name)`,
aur well-known namespaces: `dns()`, `url()`, `oid()`, `x500()`.

## Parsing

Text forms jo parser leta hai:

- `6ba7b810-9dad-11d1-80b4-00c04fd430c8` (hyphenated, lower/UPPER)
- `6ba7b8109dad11d180b400c04fd430c8` (32 hex, compact)
- `{6ba7b810-9dad-11d1-80b4-00c04fd430c8}` (braced)
- `urn:uuid:6ba7b810-9dad-11d1-80b4-00c04fd430c8`

Galat text -> `nova::UuidError` throw hota hai. `Uuid::tryParse(text, out)` aur
`Uuid::isValid(text)` kabhi throw nahi karte.

## Fields / bytes / text

`toBytes()`, `byte(index)`, `high()`, `low()`, `version()`, `variant()`,
`toString()`, `toUpperString()`, `toCompactString()`, `toBracedString()`, `toUrn()`,
`isNil()`, `isMax()`, `isV3()`, `isV4()`, `isV5()`, `isRFC4122()`,
aur comparison operators + `std::hash` (unordered_map/set me key ban sakta hai).

Example file: `examples/uuid_example.cpp`
