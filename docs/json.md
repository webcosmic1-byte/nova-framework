# JSON

Headers: `#include <nova/Json/Json.hpp>` aur uske saath ke `JsonPointer`, `JsonPatch`,
`JsonFile`, `JsonBuilder`, `JsonSchema`, `JsonError`.

`nova::Json` ek JSON value hai (null, bool, number, string, array, object, binary).
Andar engine chhupa hua hai (nlohmann), public API sirf `nova::Json` / `nova::JsonRef` hai.

## Banana aur parse karna

```cpp
#include <nova/Json/Json.hpp>

nova::Json j = nova::Json::parse(R"({"name":"nova","port":8080})");
nova::Json o = nova::Json::object({{"name", "nova"}, {"port", 8080}});
nova::Json a = nova::Json::array({1, 2, 3});
nova::Json e = nova::Json::object();        // {}
nova::Json b = nova::Json::binary({1, 2, 3});

nova::Json::tryParse(text, out);            // bool, throw nahi
nova::Json::isValid(text);                  // bool
```

Galat JSON par `parse()` `nova::JsonParseError` throw karta hai.

## Padhna

```cpp
j["name"].asString();          // "nova"
j["port"].toInt();             // 8080
j["port"].toLong(); j["port"].toDouble(); j["port"].toBool();
j.at("port");                  // key na ho to throw (JsonRangeError / std::out_of_range)
j.value("missing", 0);         // default ke saath
j.contains("name");            // bool
j.find("name");                // std::optional<Json>
j.size(); j.empty(); j.keys(); j.values();
j.isObject(); j.isArray(); j.isString(); j.isNumber(); j.isNull(); j.typeName();
j.getArray();                  // std::vector<Json>
```

`j["missing"]` const `Json` par `null` deta hai (kuch add nahi hota); non-const
`Json` par `j["x"]` key bana deta hai aur `j["x"] = 1` likhne se value ban jaati hai
(`JsonRef` ke through). Isliye sirf padhna ho to `const nova::Json` rakho ya `value()` /
`find()` / `contains()` use karo.

### `JsonRef` ki lifetime

`JsonRef` andar node ka raw pointer nahi rakhta — owner `Json` ka shared handle aur
root se ek path (key / index ke steps) rakhta hai, aur node har access par us path se
dobara resolve hota hai. Isliye:

- parent array me `pushBack` / `insert` ho kar realloc ho jaye -> ref safe rehta hai;
- owner `Json` destroy ya move ho jaye -> ref zinda rehta hai (shared ownership);
- jo value ref ke paas se hata di gayi (key `erase`, array `clear`), us par padhne /
  likhne se UB nahi hota — `JsonRangeError` aata hai (likhne par path dobara ban jata hai).

Dhyan rahe: ref apna *path* follow karta hai, element ki identity nahi. `JsonRef r = j[0];`
ke baad `j.insert(0, x)` karne par `r` index 0 hi dikhata hai (ab `x`), yaani purana
42 index 1 par chala gaya.

## Badalna

```cpp
j["port"] = 9090;
j["tags"].pushBack("cpp");
j["tags"].popBack();
j["tags"].insert(0, "web");
j.erase("port");               // kitne keys hate (0/1)
j.erase(1);                    // index se
j.clear();
j.update(other);               // objects ko recursively merge
j.mergePatch(patch);           // RFC 7396
j.patch(patchDoc);             // RFC 6902
j.diff(other);                 // JSON Patch jo *this ko other banata hai
j.flatten(); j.unflatten();    // {"a.b": 1} <-> {"a":{"b":1}}
```

## Iterate

```cpp
for (nova::JsonRef v : j) { /* array elements / object values; v likh bhi sakte ho */ }
for (auto it = j.begin(); it != j.end(); ++it) { it.key(); (*it).toInt(); }
```

## Dump

```cpp
j.dump();        // compact
j.dump(2);       // 2-space indent
j.dump(-1, true); // ensureAscii = true
j.toString();    // same as dump()
std::cout << j;  // operator<<
```

## JsonPointer (RFC 6901)

```cpp
#include <nova/Json/JsonPointer.hpp>

nova::JsonPointer p("/users/0/name");
j.atPointer(p);                 // read (throw on missing)
j.containsPointer(p);
p.tokens();                     // {"users", "0", "name"}
p.back();                       // "/users/0"
p.pushBack("age");              // "/users/0/name/age"
p.isRoot(); p.size();
```

Token me `~` = `~0`, `/` = `~1`. Bad pointer text -> `nova::JsonPointerError`.

## JsonPatch (RFC 6902 + RFC 7396)

```cpp
#include <nova/Json/JsonPatch.hpp>

nova::Json patch  = nova::JsonPatch::diff(oldDoc, newDoc);
nova::Json fixed  = nova::JsonPatch::apply(oldDoc, patch);      // copy, oldDoc waisa hi
nova::Json merged = nova::JsonPatch::mergePatch(oldDoc, mergePatch);
```

## JsonFile

```cpp
#include <nova/Json/JsonFile.hpp>

nova::Json cfg = nova::JsonFile::read("config.json");
nova::JsonFile::write("out.json", cfg, 2);
nova::JsonFile::tryRead("config.json", cfg);   // bool
nova::JsonFile::tryWrite("out.json", cfg, 2);
```

`read()` `JsonFileError` (file nahi khuli) ya `JsonParseError` (galat JSON) throw karta hai.

## JsonBuilder

```cpp
#include <nova/Json/JsonBuilder.hpp>

nova::Json j = nova::JsonBuilder::object()
                   .set("name", "nova")
                   .set("version", 1)
                   .build();

nova::Json a = nova::JsonBuilder::array().add(1).add("two").build();
```

`set(key, v)`, `add(v)`, `remove(key)`, `merge(other)`, `get()`, `build()`.

## JsonSchema

```cpp
#include <nova/Json/JsonSchema.hpp>

nova::Json schema = nova::Json::parse(R"({"type":"object","required":["name"]})");
nova::JsonSchema checker(schema);
checker.validate(j);        // true / false
checker.errors(j);          // vector<string>
checker.firstError(j);      // pehla error
nova::JsonSchema::check(j, schema);   // one-shot
```

Supported keywords: `type` (string ya list), `enum`, `required`, `properties`,
`additionalProperties`, `items` (schema ya list), `minimum`, `maximum`,
`exclusiveMinimum`, `exclusiveMaximum`, `minLength`, `maxLength`, `pattern`,
`minItems`, `maxItems`, `uniqueItems`, `minProperties`, `maxProperties`.

## Errors

Sab `nova::JsonError` se derive hote hain, isliye ek hi catch kaafi hai:

```cpp
try { ... }
catch (const nova::JsonError& e) { std::cout << e.what(); }
```

Types: `JsonParseError`, `JsonTypeError`, `JsonRangeError`, `JsonPointerError`,
`JsonFileError`.

Examples: `examples/json_example.cpp`, `examples/json_pointer_example.cpp`,
`examples/json_patch_example.cpp`, `examples/json_file_example.cpp`,
`examples/json_builder_example.cpp`, `examples/json_schema_example.cpp`
