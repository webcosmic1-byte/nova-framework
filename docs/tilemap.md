# Game tilemap

Header: `#include <nova/Game/Tilemap.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

2D tile map: layers, per-tile gid, solid (collision) grid, world <-> tile
coordinates, `NavGrid` me conversion (pathfinding ke liye) aur Tiled `.tmx`
file ka loader. Poora pure C++17 — koi external library nahi, XML ke liye
`nova::Xml` use hota hai.

| Type | Kya hai |
|---|---|
| `nova::Tilemap` | width/height (tiles me), `tileSize`, layers, solid grid, `loadTmx()` |

## Jaldi shuru

```cpp
#include <nova/Game.hpp>

nova::Tilemap map = nova::Tilemap::fromRows({
    ".....",
    "..#..",
    ".....",
}, '#');                          // '#' = solid, baaki khula (tileSize 32)

map.width();                      // 5
map.height();                     // 3
map.tileSize();                   // 32
map.isSolid(2, 1);                // true
map.getTile(nova::Tilemap::kGroundLayer, 0, 0);   // 1 (khula tile)

const nova::GridPos tile = map.worldToTile(nova::Vec2(40.0f, 40.0f));   // {1, 1}
const nova::Vec2 center = map.tileToWorld(1, 1);                         // {48, 48}
```

Khud ka map:

```cpp
nova::Tilemap map(20, 12, 16.0f);      // 20 x 12 tiles, har tile 16 units
```

`width <= 0` ya `height <= 0` -> khali map. `tileSize <= 0` ignore ho jata hai
(default 32).

## Layers

Default teen layer bante hain: `ground`, `objects`, `collision` (index 0, 1, 2 —
`Tilemap::kGroundLayer`, `kObjectsLayer`, `kCollisionLayer`). Apni layer bhi jod sakte ho:

```cpp
map.addLayer("decor");             // index deta hai (3)
map.addLayer("fog", 9);            // default gid 9 — har cell me pehle se bhara
map.layerCount();                  // 5
map.layerIndex("decor");           // 3, nahi mila to -1
map.hasLayer("decor");             // true
map.layerName(0);                  // "ground"
map.layerNames();                  // {"ground", "objects", "collision", "decor", "fog"}
map.layerTiles(0);                 // const std::vector<int>& (cellIndex se seedha)
```

Wahi naam dobara `addLayer` karne par nayi layer nahi banti — wahi index wapas
milta hai. Khaali naam -> `"layer<N>"`.

## Tiles

```cpp
map.setTile(0, 3, 2, 12);                     // layer, x, y, gid (0 = khali)
map.setTile("decor", 3, 2, 7);                // naam se bhi
map.getTile(0, 3, 2);                         // 12
map.getTile("decor", 3, 2);                   // 7
map.getTile("nope", 3, 2);                    // 0
map.eraseTile(0, 3, 2);                       // gid 0
map.clearLayer(nova::Tilemap::kObjectsLayer);
map.clear();                                  // saare tiles + solid
```

Bounds ke bahar `setTile` ignore hota hai aur `getTile` 0 deta hai; galat layer
index par bhi wahi (crash nahi hota).

## Solid (collision)

Solid ek alag bool grid me rehta hai, layers se azaad:

```cpp
map.setSolid(1, 1, true);
map.isSolid(1, 1);            // true
map.isSolid(-1, 0);           // false — map ke bahar solid nahi mana jaata
map.solidCount();
```

`setSolid` "collision" layer ko bhi mirror karta hai (gid 1 = solid, 0 = khula),
isliye renderer/editor me wo dikh bhi jaata hai. `fromRows` bhi wahi karta hai.

## Coordinates

```cpp
map.tileToWorld(x, y);        // tile ka centre: ((x + 0.5) * tileSize, (y + 0.5) * tileSize)
map.worldToTile(worldPos);    // floor — kaunsa tile me hai
map.inBounds(x, y);
map.containsWorld(worldPos);
```

`tileToWorld` aur `worldToTile` ek dusre ke ulta hain — kisi bhi tile ka centre
wapas usi tile par aata hai. Row 0 ka y = 0 hai (y up), yani tile ka y world y
ke saath hi badhta hai.

## NavGrid (pathfinding)

```cpp
const nova::NavGrid grid = map.toNavGrid();       // solid tiles = wall
const nova::PathResult r = nova::astar(grid, {0, 0}, {4, 2});
if (r.found) { /* r.path */ }
```

`NavGrid` ki width/height map ke barabar hoti hai; har solid tile ka cost 0
(wall) aur baaki 1 (khula) hota hai. Yani `astar` / `dijkstra` / `bfs` /
`smoothPath` sab seedha chalte hain.

## TMX (Tiled)

```cpp
nova::Tilemap map;
if (!map.loadTmx(xmlText)) {
    std::string err = map.lastError();     // Hinglish me wajah
}
```

Kya padha jaata hai:

- `<map>` ke `width`, `height`, `tilewidth`, `tileheight` (tileSize = `tilewidth`).
- Har `<layer>`: `name` (khaali -> `"layer<N>"`, duplicate -> `"ground_1"` jaisa),
  aur uska `<data>`:
  - `encoding="csv"` — `1,2,3,` wali text (line breaks / space bhi chalte hain),
  - ya plain `<tile gid=".."/>` children,
  - `encoding="base64"` support nahi hai (error).
- Tiled ke flip flags (gid ke high bits) mask ho jaate hain — sirf asli tile id rehti hai.
- `<properties>` me `<property name="collides" value="true"/>` wali layer ke
  bhare hue tiles solid ban jaate hain.
- `<objectgroup>` ke `<object>` rectangles solid tiles bana dete hain
  (`x`, `y`, `width`, `height`, tileSize ke hisaab se; width/height 0 ho to ek
  hi tile; map ke bahar wala hissa clip ho jata hai).

Fail hone par `loadTmx` `false` deta hai, `lastError()` me wajah hoti hai aur
**purana map waisa hi rehta hai** (aadha-adhura load nahi hota). Success par
`lastError()` khali ho jata hai.

Example TMX:

```xml
<map width="3" height="2" tilewidth="16" tileheight="16">
  <layer name="ground" width="3" height="2">
    <data encoding="csv">
1,2,3,
4,5,6
    </data>
  </layer>
  <layer name="walls" width="3" height="2">
    <properties><property name="collides" value="true"/></properties>
    <data encoding="csv">
0,0,0,
0,1,0
    </data>
  </layer>
  <objectgroup name="collision">
    <object x="0" y="0" width="16" height="16"/>
  </objectgroup>
</map>
```

## Example

`examples/game_tilemap_example.cpp` — ASCII map, layers, collision, TMX load aur
NavGrid par A* ka chalne wala demo.
