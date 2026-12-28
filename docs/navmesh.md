# Game navmesh

Header: `#include <nova/Game/NavMesh.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Convex polygons (aksar triangles ya quads) par bana navigation mesh: shared edges se
neighbour links, point queries (`findPolygon`, `contains`, `closestPoint`) aur
`findPath()` jo polygon graph par A* chalata hai aur phir **funnel** algorithm se path ko
string-pull karke seedha kar deta hai. Tilemap se ek line me mesh ban jaata hai.

| Type | Kya hai |
|---|---|
| `nova::NavMesh` | polygons + neighbour links + queries + `findPath()` + `fromTilemap()` |

`nova::NavGrid` (tile grid par A*) se alag hai — `NavGrid` tile-by-tile chalta hai, `NavMesh`
asli geometry par. Dono saath reh sakte hain.

## Jaldi shuru

```cpp
#include <nova/Game.hpp>

nova::NavMesh mesh;
mesh.addPolygon({nova::Vec2(0, 0), nova::Vec2(4, 0),
                 nova::Vec2(4, 4), nova::Vec2(0, 4)});      // 0
mesh.addPolygon({nova::Vec2(4, 0), nova::Vec2(8, 0),
                 nova::Vec2(8, 4), nova::Vec2(4, 4)});      // 1
mesh.build();                                              // shared edges -> links

mesh.polygonCount();                       // 2
mesh.neighborCount(0);                     // 1
mesh.findPolygon(nova::Vec2(1, 1));        // 0
mesh.contains(nova::Vec2(9, 9));           // false
mesh.closestPoint(nova::Vec2(9, 1));       // {8, 1}

const std::vector<nova::Vec2> path = mesh.findPath(nova::Vec2(1, 1),
                                                   nova::Vec2(7, 3));
// { {1, 1}, {7, 3} } — funnel ne seedha kar diya
```

## Polygons

- `addPolygon(vertices)` — convex polygon, kam se kam 3 vertex. Index deta hai, galat input
  (khaali, 2 point, zero area) par `-1`.
- Winding normalise ho jaati hai (CCW) — aap CW ya CCW koi bhi order de sakte ho, funnel
  ka left/right isi par depend karta hai isliye ye zaroori hai.
- `build()` — har shared edge (dono taraf ke do vertices same) dhoondh ke `neighbors` bhar
  deta hai. Dobara call karna safe hai. `build()` ke bina `findPath()` sirf tab kaam karta
  hai jab start aur goal ek hi polygon me ho.
- `isBuilt()`, `clear()`, `edgeCount()` (sab polygons ke total edges).
- `polygon(i)` / `neighbors(i)` / `neighborCount(i)` / `centroid(i)` — galat index par
  khaali / `0`.

## Queries

```cpp
mesh.findPolygon(p);    // p kis polygon me hai, -1 = kisi me nahi (boundary par bhi andar maana jaata hai)
mesh.contains(p);       // findPolygon(p) >= 0
mesh.closestPoint(p);   // mesh par sabse nazdeek ka point (andar ka point waisa hi wapas)
```

`closestPoint()` bahar ke point ko mesh par le aata hai — jaise mouse click ko nearest
walkable jagah par snap karna.

## Path — A* + funnel

```cpp
const std::vector<nova::Vec2> path = mesh.findPath(start, goal);
if (path.empty()) {
    // raasta nahi hai (alag polygons, ya start/goal mesh ke bahar)
}
for (const nova::Vec2& point : path) { ... }      // start se goal tak, dono shaamil
```

1. `findPolygon(start)` aur `findPolygon(goal)` — koi bhi `-1` ho to khaali vector.
2. Polygon adjacency graph par **A***: edge ki cost = do polygon ke centroid ki doori,
   heuristic = centroid se goal ki doori.
3. Corridor (polygon ka sequence) milne ke baad har shared edge ek **portal** ban jaata hai
   (CCW polygon me exit karte waqt `left = v[e+1]`, `right = v[e]`).
4. **Simple stupid funnel** algorithm portals ko string-pull karta hai — path mesh ke
   andar rehta hai aur corners par hi marta hai, polygon ke centroid se nahi jaata.

Khaali khule area me path seedha `{start, goal}` aa jaata hai; L-shape corridor me mod
andar wale kone par aata hai (centroid wale raaste se chhota). Ek hi polygon me start/goal
ho to `{start, goal}`. `start == goal` ho to ek hi point.

## Tilemap se

```cpp
nova::Tilemap map = nova::Tilemap::fromRows({
    ".....",
    "..#..",
    ".....",
}, '#');

nova::NavMesh mesh = nova::NavMesh::fromTilemap(map);
// 14 polygon (15 tile - 1 solid), har khule tile ka ek quad, shared edges linked
mesh.findPath(map.tileToWorld(0, 1), map.tileToWorld(4, 1));   // deewar ke aas-paas
```

- Har non-solid tile ek quad polygon banta hai (tile ke chaaron kone, world units me —
  `tileSize` se).
- `fromTilemap(map, "objects")` — us layer me jinke tile hain (`gid != 0`) aur solid nahi,
  sirf wahi. Layer na mili (ya khaali naam) to poora map, jaise bina layer wala version.
- Mesh `build()` hoke hi return hota hai — seedha `findPath()` chala sakte ho.
- Deewar ke aas-paas ka path seedhe raaste se lamba hota hai, aur hamesha mesh ke andar
  rehta hai.

## Kya kya test hota hai

`tests/Game/NavMeshTest.cpp`: `addPolygon` ka winding normalise + galat input, `build()` ke
neighbour links, `findPolygon`/`contains`/`closestPoint`, ek hi polygon me path, seedhi
row me funnel ka straight path (portal midpoints se chhota), L-shape corridor ka mod,
beech me hole (path hole se bahar), disconnected mesh (khaali path), start/goal bahar,
triangle polygons, `fromTilemap` deewar ke aas-paas, layer wala `fromTilemap`, poora solid
map, aur 6x6 ke do-deewar wale mesh par bade path.
