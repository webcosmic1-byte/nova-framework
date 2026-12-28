// ============================================================
//  nova::Game tilemap — chhota example (layers, collision, TMX, NavGrid)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_tilemap_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>

int main()
{
    // ---- ASCII rows se map ----
    const nova::Tilemap map = nova::Tilemap::fromRows({
        ".......",
        "..###..",
        ".......",
        ".#...#.",
        ".......",
    }, '#', 16.0f);

    std::cout << "Map           : " << map.width() << " x " << map.height()
              << " tiles, tileSize " << map.tileSize() << "\n";
    std::cout << "Layers        : ";
    for (const std::string& name : map.layerNames()) { std::cout << name << " "; }
    std::cout << "\n";
    std::cout << "Solid tiles   : " << map.solidCount() << "\n";
    std::cout << "isSolid(2, 1) : " << (map.isSolid(2, 1) ? "yes" : "no") << "\n";
    std::cout << "isSolid(0, 0) : " << (map.isSolid(0, 0) ? "yes" : "no") << "\n";
    std::cout << "Bahar (99, 99): " << (map.isSolid(99, 99) ? "yes" : "no") << "\n";

    // ---- tiles + apni layer ----
    nova::Tilemap editable = map;
    editable.setTile(nova::Tilemap::kGroundLayer, 0, 0, 4);
    const int decor = editable.addLayer("decor");
    editable.setTile(decor, 6, 4, 11);
    std::cout << "ground(0,0)   : " << editable.getTile(nova::Tilemap::kGroundLayer, 0, 0)
              << " | decor(6,4): " << editable.getTile("decor", 6, 4)
              << " | layerCount: " << editable.layerCount() << "\n";

    // ---- world <-> tile ----
    const nova::Vec2 center = map.tileToWorld(2, 1);
    const nova::GridPos tile = map.worldToTile(center);
    std::cout << "tileToWorld(2,1) = " << center.toString()
              << " -> worldToTile = (" << tile.x << ", " << tile.y << ")\n";
    std::cout << "containsWorld(8, 8) = " << (map.containsWorld(nova::Vec2(8.0f, 8.0f)) ? "yes" : "no")
              << " / (900, 900) = " << (map.containsWorld(nova::Vec2(900.0f, 900.0f)) ? "yes" : "no") << "\n";

    // ---- collision grid -> NavGrid -> A* ----
    const nova::NavGrid grid = map.toNavGrid();
    std::cout << "NavGrid       : " << grid.width() << " x " << grid.height()
              << ", walkable=" << grid.walkableCount() << "\n";

    const nova::PathResult path = nova::astar(grid, nova::GridPos{0, 0}, nova::GridPos{6, 4});
    std::cout << "A*  (0,0)->(6,4): found=" << (path.found ? "yes" : "no")
              << " steps=" << path.path.size() << " cost=" << path.cost << "\n";

    nova::PathOptions diagonal;
    diagonal.diagonal = true;
    const nova::PathResult diag = nova::astar(grid, nova::GridPos{0, 0}, nova::GridPos{6, 4}, diagonal);
    std::cout << "A*  diagonal    : found=" << (diag.found ? "yes" : "no")
              << " cost=" << diag.cost << "\n";

    for (const nova::GridPos& step : nova::smoothPath(grid, path.path)) {
        std::cout << "  (" << step.x << ", " << step.y << ")\n";
    }

    // ---- Tiled .tmx ----
    const std::string tmx = R"(<?xml version="1.0" encoding="UTF-8"?>
<map version="1.10" orientation="orthogonal" width="4" height="3" tilewidth="16" tileheight="16">
  <layer id="1" name="ground" width="4" height="3">
    <data encoding="csv">
1,1,1,1,
1,2,2,1,
1,1,1,1
    </data>
  </layer>
  <layer id="2" name="walls" width="4" height="3">
    <properties>
      <property name="collides" value="true"/>
    </properties>
    <data encoding="csv">
0,0,0,0,
0,3,0,0,
0,0,0,0
    </data>
  </layer>
  <objectgroup id="3" name="collision">
    <object id="1" name="rock" x="0" y="32" width="16" height="16"/>
  </objectgroup>
</map>)";

    nova::Tilemap loaded;
    if (loaded.loadTmx(tmx)) {
        std::cout << "TMX load      : ok — " << loaded.width() << " x " << loaded.height()
                  << ", tileSize " << loaded.tileSize()
                  << ", layers=" << loaded.layerCount() << "\n";
        std::cout << "  ground(1,1) = " << loaded.getTile("ground", 1, 1)
                  << " | walls(1,1) = " << loaded.getTile("walls", 1, 1) << "\n";
        std::cout << "  solid count = " << loaded.solidCount()
                  << " (collides tile + object)\n";
        std::cout << "  isSolid(1,1) = " << (loaded.isSolid(1, 1) ? "yes" : "no")
                  << " | isSolid(0,1) = " << (loaded.isSolid(0, 1) ? "yes" : "no") << "\n";

        const nova::NavGrid tmxGrid = loaded.toNavGrid();
        const nova::PathResult tmxPath = nova::astar(tmxGrid, nova::GridPos{0, 0}, nova::GridPos{3, 2});
        std::cout << "  TMX path     : found=" << (tmxPath.found ? "yes" : "no")
                  << " steps=" << tmxPath.path.size() << "\n";
    } else {
        std::cout << "TMX load fail : " << loaded.lastError() << "\n";
    }

    // ---- galat TMX -> error message, purana map safe ----
    nova::Tilemap broken;
    broken.loadTmx(tmx);
    if (!broken.loadTmx("<map width='2' height='2'/>")) {
        std::cout << "Galat TMX     : " << broken.lastError() << "\n";
        std::cout << "Purana map    : " << broken.width() << " x " << broken.height()
                  << " (safe)\n";
    }
    return 0;
}
