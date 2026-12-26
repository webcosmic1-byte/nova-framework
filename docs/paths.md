# Path, Wildcard, Slug

Headers:
`#include <nova/String/Path.hpp>`
`#include <nova/String/Wildcard.hpp>`
`#include <nova/String/Slug.hpp>`

## nova::Path

Fluent file path helper. Constructor har `\` ko `/` kar deta hai (Windows path bhi chalta hai).

```cpp
#include <nova/String/Path.hpp>

nova::Path p("src/../src/String/Str.cpp");
p.normalize().get();     // "src/String/Str.cpp"
p.fileName();            // "Str.cpp"
p.stem();                // "Str"
p.extension();           // ".cpp"
p.parent().get();        // "src/String"
```

| Mutating (Path& dete hain) | Kya karta hai |
|---|---|
| `set(p)` / `reset()` | path badlo / khali |
| `append(part)` | join with `/` |
| `normalize()` | `//`, `.` aur `..` collapse |
| `normalizeSlashes()` | `\` -> `/` |
| `withExtension(ext)` / `stripExtension()` | extension badlo / hatao |

| Asking (const) | Kya deta hai |
|---|---|
| `fileName()`, `stem()`, `extension()`, `parent()` | parts |
| `isAbsolute()`, `isRelative()`, `hasExtension()` | checks |
| `components()` | vector of path parts |
| `size()`, `empty()`, `toString()`, `get()` | info |

Static: `Path::join("a", "b")` -> `"a/b"`.

## nova::Wildcard

Glob match: `*` = koi bhi characters (khali bhi), `?` = ek character.

```cpp
#include <nova/String/Wildcard.hpp>

nova::Wildcard("*.hpp").matches("Str.hpp");          // true
nova::Wildcard("route/?").matches("route/1");        // true
nova::Wildcard::match("*.log", "app.log");           // true
nova::Wildcard("*.HPP").matchesIgnoreCase("str.hpp"); // true
```

## nova::Slug

Text ko URL-friendly banata hai: lowercase, har non-alphanumeric run ek separator,
shuru/ant ke separators hata dete hain.

```cpp
#include <nova/String/Slug.hpp>

nova::Slug("Hello, World! 2026").get();              // "hello-world-2026"
nova::Slug::make("Hello, World!", '_');              // "hello_world"
```

Note: sirf ASCII letters/digits rehte hain — `"café"` -> `"caf"`. Hindi/Indic text ke
liye pehle transliteration karna padega.

Examples: `examples/path_example.cpp`, `examples/wildcard_example.cpp`,
`examples/slug_example.cpp`
