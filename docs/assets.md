# Asset manager

Header: `#include <nova/Game/Assets.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Asset load, cache, manifest aur hot reload — ek root folder ke around.
Handles ref-counted hain (`shared_ptr` jaisa).

| Type | Kya hai |
|---|---|
| `nova::AssetManager` | root folder, manifest, loaders, cache, hot reload |
| `nova::AssetHandle<T>` | ref-counted handle: `valid()`, `get()`, `useCount()`, `path()`, `error()` |
| `nova::AssetData<T>` | handle ke andar ka data (reload par isi object ki value badalti hai) |

## Load karna

```cpp
#include <nova/Game.hpp>

nova::AssetManager assets("assets");                  // root folder

nova::AssetHandle<std::string> text = assets.loadText("dialogue/intro.txt");
nova::AssetHandle<nova::Json>  level = assets.loadJson("levels/level1.json");
nova::AssetHandle<std::vector<std::uint8_t>> raw = assets.loadBinary("sound/click.ogg");

if (text) {
    std::cout << text.get();          // std::string
}
level->at("name").asString();         // handle shared_ptr jaisa hai
raw->size();

text.valid();       // load hua?
text.error();       // fail hone par message
text.useCount();    // kitne handles is asset ko pakde hain
text.reset();       // handle chhod do
```

Same file dobara load karne par **wahi object** milta hai (cache path par hota
hai) — disk se dobara nahi padha jaata. Ref count handle ke copies se badhta
hai aur `reset()` se ghatta hai.

Path: agar file absolute hai to waisa hi; warna `root + path`
(`resolve("hello.txt")`).

## Manifest (naam -> path)

```cpp
assets.loadManifest("manifest.json");     // root ke andar bhi dhoondhta hai
// manifest.json:  { "hero": "sprites/hero.txt", "level1": "levels/level1.json" }

assets.hasName("hero");
assets.resolve("hero");                   // "assets/sprites/hero.txt"
assets.manifestNames();

assets.loadText("hero");                  // naam se bhi load ho jaata hai
```

Manifest ek JSON object hai: key = naam, value = root se relative path.
Galat JSON / missing file par `loadManifest()` `false` deta hai aur
`assets.lastError()` me message hota hai.

## Hot reload

```cpp
assets.setHotReload(true);
assets.reloadChanged();     // badli hui files dobara load karta hai, count return
```

File ka modified time + size badla ho to asset dobara load hota hai — aur
**usi `AssetData` object me**, isliye purane handles ko naya data apne aap
milta hai:

```cpp
auto text = assets.loadText("hello.txt");
FileSystem::writeAll("assets/hello.txt", "naya text");
assets.reloadChanged();      // 1
text.get();                  // "naya text"
```

File badal jaaye par load fail ho to purana data rehta hai aur `error()` me
message aata hai.

## Apna loader (custom type)

```cpp
struct Sprite { int width = 0; int height = 0; };

assets.setLoader<Sprite>([](const std::string& path, Sprite& out, std::string& error) {
    // file padho, out bharo; fail par error set karke false do
    return true;
});

nova::AssetHandle<Sprite> sprite = assets.load<Sprite>("sprites/hero.sprite");
```

Built-in loaders: `std::string` (text), `nova::Json`, `std::vector<std::uint8_t>`
(binary). Kisi aur type ke liye loader nahi hai to handle invalid milta hai
(`error() == "no loader for this type"`).

## Manage

```cpp
assets.count();          // cache me kitne assets
assets.loaded();         // unke paths
assets.unload("hello.txt");   // cache se hatao (purane handles zinda rehte hain)
assets.clear();          // poora cache
assets.setRoot("assets2");
```

## Example

`examples/game_assets_example.cpp` — manifest, cache, custom loader aur hot
reload ka chalne wala demo.
