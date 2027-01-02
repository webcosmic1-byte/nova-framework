# Reflect

Header: `#include <nova/Reflect.hpp>`

Struct ke fields ka naam, type, offset aur Json converters **compile time** par
banane wala macro based reflection. C++17 me chalta hai (koi C++20 feature nahi
chahiye), gcc/clang/MSVC teeno par.

`nova::Serialize` (struct <-> Json/MessagePack/CBOR/binary) isi ke upar baitha
hai — dekho [serialize-struct.md](serialize-struct.md).

```cpp
#include <nova/Reflect.hpp>

namespace app {

struct Item {
    int id = 0;
    std::string name;
    double price = 0.0;
    std::vector<std::string> tags;
};

NOVA_REFLECT(Item, (int, id), (std::string, name), (double, price), (std::vector<std::string>, tags))

} // namespace app

app::Item item;
item.id = 42;
item.name = "bolt";

nova::Json j = nova::Reflect::toJson(item);
// {"id":42,"name":"bolt","price":0,"tags":[]}

app::Item back = nova::Reflect::fromJson<app::Item>(j);
```

## NOVA_REFLECT — macro ka niyam

```cpp
NOVA_REFLECT(Type, (fieldType, fieldName), (fieldType, fieldName), ...)
```

1. **Macro usi namespace me likho jisme struct hai** (struct global scope par ho
   to macro bhi global scope par). Macro ek `inline` function banata hai jo
   **ADL** se milta hai, isliye namespace match hona zaroori hai.
2. Doosre namespace ke type ko global scope se reflect karna ho to
   `NOVA_REFLECT_NS`:

   ```cpp
   namespace app { struct Item { int id; }; }
   NOVA_REFLECT_NS(app, Item, (int, id))        // nested bhi: NOVA_REFLECT_NS(a::b, Item, ...)
   ```

   `NOVA_REFLECT(app::Item, ...)` global scope se **kaam nahi karta** — macro
   function global namespace me ban jata hai aur ADL use `app` ke type ke liye
   dhundh nahi paata, isliye type "reflectable nahi" dikhta hai aur
   `static_assert` fail hota hai. Aise case me `NOVA_REFLECT_NS` hi use karo.
3. Jis field type me **comma** hai (`std::map<std::string, int>`,
   `std::pair<int, std::string>`) uske liye pehle alias banao — preprocessor
   `<...>` ke andar ke comma ko protect nahi karta:

   ```cpp
   using Counts = std::map<std::string, int>;
   NOVA_REFLECT(Stats, (Counts, counts), (int, total))
   ```
4. Field ka type source me jaisa likha hai wahi `typeName` me aata hai
   (`"std::vector<Item>"`), aur offset/size `FieldInfo` me chala jata hai.
5. Sirf **public** fields. Base class ke fields, pointers, references, raw
   arrays, bitfields — support nahi hain (dekho "Limits").

## API

| API | Kaam |
| --- | --- |
| `Reflect::fields<T>()` | `const std::vector<FieldInfo>&` — declaration order me |
| `Reflect::fieldCount<T>()` | kitne fields hain |
| `Reflect::fieldNames<T>()` | `std::vector<std::string>` naam, declaration order me |
| `Reflect::hasField<T>("name")` | naam hai ya nahi (bool) |
| `Reflect::getField(obj, "name")` | us field ki `Json` value; naam galat -> `ReflectError` |
| `Reflect::setField(obj, "name", json)` | Json se field me likho; galat naam/type -> `ReflectError` |
| `Reflect::toJson(obj)` | `{"field": value, ...}` |
| `Reflect::toJson(obj, {"a","b"})` | sirf chuni hui fields (anjaan naam ignore) |
| `Reflect::fromJson<T>(json)` | naya `T` banao aur bharo |
| `Reflect::fromJson(json, out)` | in-place bharo |
| `Reflect::isReflectable<T>` | `constexpr bool` — macro laga hai ya nahi |
| `Reflect::has_fields<T>::value` | wahi cheez trait ke roop me |
| `Reflect::Meta<T>::fields()` / `::known()` | field list / bool |
| `Reflect::ReflectError` | sab reflection errors (`std::runtime_error` se) |

### FieldInfo

```cpp
struct FieldInfo {
    std::string name;       // "id"
    std::string typeName;   // "int", "std::string", "std::vector<Item>"
    std::size_t offset;     // struct ke andar byte offset
    std::size_t size;       // sizeof(field)

    Json (*getJson)(const void* obj);                    // field -> Json
    void (*setJson)(void* obj, const Json& v);           // Json -> field
    void (*toBinary)(const void* obj, std::string& out); // field -> bytes
    bool (*fromBinary)(void* obj, const std::string& in);// bytes -> field
};
```

`toBinary` / `fromBinary` field ke **Json** ka MessagePack hai
(`nova::MessagePack::encode`), taaki nested struct / vector / optional sab
khud chal jaye. `fromBinary` galat bytes par `false` deta hai (throw nahi).

## Supported field types

| C++ type | Json me |
| --- | --- |
| `bool` | `true` / `false` |
| `int`, `long long`, `unsigned`, `short`, `char` ... | number (range check hota hai) |
| `float`, `double`, `long double` | number (double me convert) |
| `std::string`, `std::string_view`, `const char*` | string |
| `std::vector<T>` (nested bhi, `std::vector<Item>`) | array |
| `std::map<std::string, T>`, `std::unordered_map<std::string, T>` | object |
| `std::optional<T>` | `null` ya value |
| `std::pair<A, B>` | `[a, b]` (2 ka array) |
| `enum` (register naam ke saath) | string, e.g. `"Green"` |
| `enum` (naam register nahi) | number (underlying value) |
| `nova::Json` | jaisa hai waisa (passthrough) |
| koi bhi `NOVA_REFLECT` wala struct | nested object |

Enum ke naam register karne ke liye (macro usi namespace me, enum ke saath):

```cpp
enum class Color { Red, Green, Blue };
NOVA_ENUM_NAMES(Color, Red, Green, Blue)

// toJson  -> "Green"       (naam mila)
// fromJson: "Green" ya 1   (string ya number, dono chalte hain)
// anjaan naam -> ReflectError
```

## Behaviour ki baatein (dhyan se)

- **Declaration order**: `fieldNames()` / `fields<T>()` declaration order me hote
  hain. Par `nova::Json` andar se `std::map` jaisa ordered object hai, isliye
  `dump()` me keys **alphabetical** order me chhapti hain. Dono baaton me
  farak ho sakta hai, isliye order par test na likho.
- **Missing field** -> default value (`fromJson<T>` naya `T` banata hai) ya
  in-place `fromJson(json, out)` me purani value bani rehti hai.
- **Anjaan key** -> chhup-chaap ignore hoti hai (forward compatibility ke liye).
- **`null` Json** -> `fromJson` kuch nahi badalta (sab default rehta hai).
- Json ki type galat ho (string ki jagah number, etc.) -> `ReflectError`
  (andar ki `nova::JsonTypeError` wrap ho jati hai, field ka naam message me
  aata hai).
- `fromJson` ke liye `T` **default-constructible** hona chahiye.
- `toJson(obj, only)` me jo naam list me nahi hai wo field chhup jati hai;
  list me aisa naam ho jo struct me nahi hai -> ignore.

## Limits

- Private / protected fields nahi (macro `&Type::field` leta hai, wo public
  hona chahiye).
- Base class ke fields nahi (derived struct me apni fields hi reflect hoti
  hain; base ko alag se `NOVA_REFLECT` karo).
- Pointers, references, raw arrays, bitfields, member functions — nahi.
- Ek hi struct par do baar `NOVA_REFLECT` -> redefinition error.
- Field type me comma (`std::map<std::string, int>`) -> pehle alias banao.
- `std::map` ka key sirf `std::string` ho sakta hai.
- Bahut zyada fields (~40 se upar) ek struct me ho to preprocessor ki expansion
  depth khatam ho sakti hai — itne bade struct ko chhote hisson me todo.
- Reflection macro **runtime** par kuch register nahi karta — sab compile time
  par banta hai, isliye koi global init order ka lafda nahi.

## Compile time check

```cpp
struct Plain { int x; };                       // macro nahi laga

static_assert(!nova::Reflect::isReflectable<Plain>, "Plain reflectable nahi hai");

if constexpr (nova::Reflect::isReflectable<Plain>) {
    // ...
}
```

Non-reflected type par `Reflect::fields<Plain>()` / `toJson(plain)` call karne
par compile error aata hai jisme seedha message hota hai:
`nova::Reflect: is type par NOVA_REFLECT nahi laga hai (...)`.

## MSVC note

`NOVA_REFLECT` ka for-each preprocessor (`NOVA_PP_MAP`) MSVC ke purane
(traditional) preprocessor par bhi chalne ke liye likha gaya hai — koi
`/Zc:preprocessor` chahiye nahi.
