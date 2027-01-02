# Serialize (struct <-> Json / MessagePack / CBOR / binary)

Header: `#include <nova/Serialize.hpp>`

`NOVA_REFLECT` wale struct ko ek line me Json, MessagePack, CBOR ya binary me
daalna-nikalna. Ye layer khud kuch encode nahi karti — `nova::Reflect` +
repo ke existing `nova::Json`, `nova::MessagePack`, `nova::Cbor`,
`nova::BinaryWriter/BinaryReader` par baithi hai.

```cpp
#include <nova/Serialize.hpp>

namespace app {

struct User {
    int id = 0;
    std::string name;
    bool active = false;
};

NOVA_SERIALIZABLE(User, (int, id), (std::string, name), (bool, active))
// NOVA_SERIALIZABLE = NOVA_REFLECT ka hi doosra naam (dono ek hi cheez)

} // namespace app

app::User user;
user.id = 7;
user.name = "Aarav";
user.active = true;

std::string json   = nova::Serialize::toJsonString(user, 2);   // pretty
std::string packed = nova::Serialize::toMessagePack(user);
std::string cbor   = nova::Serialize::toCbor(user);
std::string binary = nova::Serialize::toBinary(user);

app::User a = nova::Serialize::fromJsonString<app::User>(json);
app::User b = nova::Serialize::fromMessagePack<app::User>(packed);
app::User c = nova::Serialize::fromCbor<app::User>(cbor);
app::User d = nova::Serialize::fromBinary<app::User>(binary);
```

Struct par `NOVA_REFLECT` / `NOVA_SERIALIZABLE` lagana zaroori hai — uske
niyam (namespace, comma wali type ka alias) [reflect.md](reflect.md) me hain.

## API

| API | Kaam |
| --- | --- |
| `toJson(obj)` | `nova::Reflect::toJson` ka alias |
| `toJson(obj, {"a","b"})` | field subset |
| `fromJson<T>(json)` | `T` banao aur bharo |
| `fromJson(json, out)` | in-place |
| `toJsonString(obj, indent = -1)` | Json text (`indent = -1` -> compact, `2` -> pretty) |
| `fromJsonString<T>(text)` | text parse karke `T` (galat text -> `JsonParseError`) |
| `toMessagePack(obj)` | `nova::MessagePack::encode(toJson(obj))` |
| `fromMessagePack<T>(bytes)` | MessagePack -> `T` |
| `toCbor(obj)` | `nova::Cbor::encode(toJson(obj))` |
| `fromCbor<T>(bytes)` | CBOR -> `T` |
| `toBinary(obj)` | `nova::BinaryWriter` par fields, length-prefixed (neeche layout) |
| `fromBinary<T>(bytes)` / `fromBinary(bytes, out)` | binary -> `T` |
| `toEnvelope(obj, version = 1)` | `{"v": 1, "data": {...}}` |
| `fromEnvelope<T>(json, int* versionOut = nullptr)` | envelope ya plain object, dono |
| `equals(a, b)` | field-by-field (`toJson` compare) |
| `diffFields(a, b)` | jo fields alag hain unke naam, declaration order me |

Errors: reflection ki galtiyan `nova::Reflect::ReflectError` (binary ke galat
header/adhure bytes bhi `ReflectError` me wrap hote hain). Json text galat ho to
`nova::JsonParseError`. MessagePack/CBOR ke galat bytes par unka apna
`nova::FormatError` aata hai.

## Wire formats

### Json

`{"id":7,"name":"Aarav","active":true}` — har field ek key. `dump()` me keys
**alphabetical** order me aati hain (`nova::Json` andar se `std::map` jaisa hai).

### MessagePack / CBOR

Struct pehle Json me jata hai, phir `nova::MessagePack` / `nova::Cbor` se
encode hota hai. Matlab jo bhi Json me represent ho sakta hai (nested struct,
vector, map, optional, pair, enum) wo yahan bhi chal jata hai.

### Binary

```
'N' 'V' 'S'  <format version: 1 byte, abhi 1>
[ field 0: uint32 length + bytes ]
[ field 1: uint32 length + bytes ]
...
```

- Fields **declaration order** me aati hain (offset se nahi).
- Har field ke bytes = `nova::MessagePack(field ka Json)`
  (`FieldInfo::toBinary`) — isliye nested struct/vector/optional khud handle
  ho jate hain, aur schema badalne par bhi purana data padha ja sakta hai
  (missing field default reh jata hai).
- Galat magic / unknown version / adhura data -> `ReflectError`.
- Read karte waqt field count `NOVA_REFLECT` se aata hai, header me nahi —
  isliye struct me field add karne se purani file bhi padhi ja sakti hai
  (nayi field default reh jati hai), par field hataane par data shift ho
  jayega. Isliye long-term storage ke liye **envelope** ya Json use karo.

## Versioned envelope

```cpp
nova::Json env = nova::Serialize::toEnvelope(user, 1);
// {"v": 1, "data": {"id":7,"name":"Aarav","active":true}}

int version = 0;
app::User back = nova::Serialize::fromEnvelope<app::User>(env, &version);  // version = 1

// purana data (bina envelope) bhi chal jata hai — plain object ki tarah padha jata hai
app::User old = nova::Serialize::fromEnvelope<app::User>(nova::Json::parse(R"({"id":1})"));
// old.id = 1, baaki default, versionOut = 0
```

Envelope tab hi maana jata hai jab object me `"v"` (number) aur `"data"`
(object) dono hon. Warna poora object data samajh liya jata hai.

Migration ka simple tareeka:

```cpp
const int v = env["v"].toInt();
if (v == 1) { auto u = nova::Serialize::fromJson<app::User>(env["data"]); /* ... */ }
else        { auto u = nova::Serialize::fromJson<app::UserV0>(env["data"]); /* upgrade */ }
```

## equals / diffFields

```cpp
app::User a = user;
app::User b = user;
b.name = "Meera";

nova::Serialize::equals(a, b);       // false
nova::Serialize::diffFields(a, b);   // {"name"}
```

Comparison field ke Json par hota hai, isliye nested struct ka koi bhi andar ka
farak bhi pakda jata hai (`diffFields` me top-level field ka naam aata hai).

## Round trip ke niyam (important)

- **Numeric types**: `int` -> Json -> `int` theek. `float`/`double` double me
  jate hain, wapas aane par wahi value (double precision).
- **`std::optional<T>`**: empty -> `null`, `null` -> empty.
- **`enum`**: naam register hain (`NOVA_ENUM_NAMES`) to string, warna number;
  dono taraf se padhe ja sakte hain.
- **Missing field** -> default value; **anjaan key** -> ignore.
- Byte-level equality guarantee nahi hai (MessagePack/CBOR me map ka order
  badal sakta hai) — **value** equality (`equals`) par test karo.

## Example

`examples/reflect_demo.cpp` — chhota `User` struct: fields print, toJson,
fromJson, MessagePack round trip, envelope aur diffFields.
