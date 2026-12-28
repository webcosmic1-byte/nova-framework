# Pathfinding

Header: `#include <nova/Game/Pathfinding.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Grid-based pathfinding: `NavGrid` (walkable / wall + tile cost), A*, Dijkstra,
BFS, line of sight aur path smoothing. Koi external dependency nahi.

| Type / function | Kya hai |
|---|---|
| `nova::GridPos` | `{x, y}` tile coordinate |
| `nova::NavGrid` | map: width x height, cost 0 = wall, 1 = normal, >1 = mehnga tile |
| `nova::PathResult` | `found`, `path`, `cost`, `expanded` |
| `nova::PathOptions` | `diagonal`, `preventCornerCutting`, `diagonalCost`, `heuristicWeight` |
| `nova::astar()` | heuristic ke saath sabse sasta raasta (default) |
| `nova::dijkstra()` | bina heuristic (weighted tiles me safe) |
| `nova::bfs()` | sirf sabse kam steps (weight ignore) |
| `nova::lineOfSight()` | do tiles ke beech wall nahi hai? |
| `nova::smoothPath()` | string pulling — path ke bekar mod hatao |
| `nova::reachable()` | start se pahunch sakne wali saari tiles |
| `nova::pathLength()` | path ki lambai (tile units) |

## NavGrid

```cpp
#include <nova/Game.hpp>

nova::NavGrid grid = nova::NavGrid::fromRows({
    ".....",
    "..##.",
    ".....",
});                          // '#' = wall, baaki khula

grid.width(); grid.height();
grid.walkable({0, 0});       // bool
grid.cost({2, 1});           // 0 = wall
grid.setWall({1, 0});
grid.setOpen({1, 0});
grid.setCost({1, 0}, 3.0f);  // daldal — mehnga tile (0 = wall)
grid.walkableCount();
grid.neighbors({2, 0});      // 4 direction walkable padosi
grid.neighbors({2, 0}, true);  // 8 direction (kona katna mana)
```

Code se grid: `nova::NavGrid grid(10, 10);` (sab khula, cost 1).

## A* / Dijkstra / BFS

```cpp
nova::PathResult r = nova::astar(grid, {0, 0}, {4, 2});
if (r.found) {
    r.path;       // start .. goal (dono shaamil)
    r.cost;       // total cost
    r.expanded;   // search me kitne nodes khule
}

nova::PathOptions options;
options.diagonal = true;              // 8 direction
options.preventCornerCutting = true;  // do walls ke kone se tirchha nahi
options.diagonalCost = 1.41421356f;
options.heuristicWeight = 1.0f;       // >1 = tez A* (thoda non-optimal)

nova::astar(grid, start, goal, options);
nova::dijkstra(grid, start, goal, options);
nova::bfs(grid, start, goal, options);
```

- `astar` — Manhattan (4-dir) ya octile (diagonal) heuristic, sabse tez.
- `dijkstra` — same result, heuristic ke bina (weighted tiles me guaranteed optimal).
- `bfs` — sabse kam steps, `cost` = steps ki ginti.

Raasta nahi mila, start/goal wall par hai ya grid ke bahar hai to
`found == false` aur `path` khali.

Tile ka cost step me lagta hai: `stepCost = cost(next) * (diagonal ? diagonalCost : 1)`.

## Line of sight + smoothing

```cpp
nova::lineOfSight(grid, {0, 0}, {4, 0});   // beech me wall nahi?

std::vector<nova::GridPos> smooth = nova::smoothPath(grid, r.path);
// bekar ke mod hata deta hai — har segment par lineOfSight check karta hai
```

## Reachable + path length

```cpp
std::vector<nova::GridPos> area = nova::reachable(grid, {0, 0});   // BFS
float length = nova::pathLength(r.path);                           // tile units
```

## Example

`examples/game_physics_example.cpp` — ek chhote maze par A* path + smoothing
dikhata hai.
