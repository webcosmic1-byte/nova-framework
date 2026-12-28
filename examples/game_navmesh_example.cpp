// ============================================================
//  nova::Game navmesh — chhota example (polygons, queries, A* + funnel,
//  tilemap se navmesh, deewar ke aas-paas ka raasta)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_navmesh_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>
#include <vector>

namespace {

std::vector<nova::Vec2> quad(float x0, float y0, float x1, float y1)
{
    return {nova::Vec2(x0, y0), nova::Vec2(x1, y0), nova::Vec2(x1, y1), nova::Vec2(x0, y1)};
}

void addQuad(nova::NavMesh& mesh, int tileX, int tileY)
{
    mesh.addPolygon(quad(static_cast<float>(tileX), static_cast<float>(tileY),
                         static_cast<float>(tileX + 1), static_cast<float>(tileY + 1)));
}

float pathLength(const std::vector<nova::Vec2>& path)
{
    float total = 0.0f;
    for (std::size_t i = 0; i + 1 < path.size(); ++i) { total += path[i].distance(path[i + 1]); }
    return total;
}

void printPath(const std::vector<nova::Vec2>& path, const std::string& tag)
{
    if (path.empty()) {
        std::cout << tag << ": raasta nahi mila (khaali)\n";
        return;
    }
    std::cout << tag << ": " << path.size() << " point, lambai " << pathLength(path) << "\n   ";
    for (const nova::Vec2& point : path) {
        std::cout << " (" << point.x << ", " << point.y << ")";
    }
    std::cout << "\n";
}

} // namespace

int main()
{
    // ---- 1. do polygons, shared edge par jude ----
    nova::NavMesh mesh;
    mesh.addPolygon(quad(0.0f, 0.0f, 4.0f, 4.0f));        // 0
    mesh.addPolygon(quad(4.0f, 0.0f, 8.0f, 4.0f));        // 1
    std::cout << "polygons       : " << mesh.polygonCount()
              << ", built = " << (mesh.isBuilt() ? "haan" : "nahi") << "\n";
    mesh.build();
    std::cout << "build()        : polygon 0 ke padosi = " << mesh.neighborCount(0)
              << ", polygon 1 ke padosi = " << mesh.neighborCount(1) << "\n";

    // ---- 2. queries ----
    const nova::Vec2 probe(1.0f, 1.0f);
    std::cout << "findPolygon    : (" << probe.x << "," << probe.y << ") -> "
              << mesh.findPolygon(probe) << "\n";
    std::cout << "contains(9,9)  : " << (mesh.contains(nova::Vec2(9.0f, 9.0f)) ? "haan" : "nahi")
              << "\n";
    const nova::Vec2 snapped = mesh.closestPoint(nova::Vec2(9.0f, 1.0f));
    std::cout << "closestPoint   : (9,1) -> (" << snapped.x << ", " << snapped.y << ")\n";

    // ---- 3. path: A* + funnel ----
    printPath(mesh.findPath(nova::Vec2(1.0f, 1.0f), nova::Vec2(7.0f, 3.0f)), "path           ");
    std::cout << "seedha          : " << nova::Vec2(1.0f, 1.0f).distance(nova::Vec2(7.0f, 3.0f))
              << " (funnel ne path seedha kar diya)\n";

    // ---- 4. L-shape corridor: funnel mod ko andar wale kone par laata hai ----
    nova::NavMesh corridor;
    for (int i = 0; i < 4; ++i) { addQuad(corridor, i, 0); }
    for (int j = 1; j < 4; ++j) { addQuad(corridor, 3, j); }
    corridor.build();
    std::cout << "corridor       : " << corridor.polygonCount() << " polygon\n";
    printPath(corridor.findPath(nova::Vec2(0.5f, 0.5f), nova::Vec2(3.5f, 3.5f)),
              "L path         ");

    // ---- 5. beech me hole: path uske bahar se ghoomta hai ----
    nova::NavMesh withHole;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            if (x == 1 && y == 1) { continue; }          // beech ka tile hole
            addQuad(withHole, x, y);
        }
    }
    withHole.build();
    std::cout << "hole mesh      : " << withHole.polygonCount() << " polygon, hole ka point "
              << (withHole.contains(nova::Vec2(1.5f, 1.5f)) ? "andar" : "bahar") << "\n";
    printPath(withHole.findPath(nova::Vec2(0.5f, 1.5f), nova::Vec2(2.5f, 1.5f)),
              "hole path      ");

    // ---- 6. tilemap se navmesh: deewar ke aas-paas ----
    const nova::Tilemap map = nova::Tilemap::fromRows({
        ".....",
        "..#..",
        ".....",
    });
    const nova::NavMesh fromMap = nova::NavMesh::fromTilemap(map);
    std::cout << "fromTilemap    : " << fromMap.polygonCount() << " polygon (15 tile - 1 solid), "
              << map.tileSize() << "px tile\n";
    const nova::Vec2 start = map.tileToWorld(0, 1);
    const nova::Vec2 goal = map.tileToWorld(4, 1);
    printPath(fromMap.findPath(start, goal), "wall path      ");
    printPath(fromMap.findPath(map.tileToWorld(0, 0), map.tileToWorld(4, 0)), "upar se        ");

    // ---- 7. raasta nahi hai ----
    nova::NavMesh islands;
    addQuad(islands, 0, 0);
    addQuad(islands, 5, 5);                                // koi shared edge nahi
    islands.build();
    printPath(islands.findPath(nova::Vec2(0.5f, 0.5f), nova::Vec2(5.5f, 5.5f)),
              "islands        ");
    printPath(islands.findPath(nova::Vec2(-2.0f, -2.0f), nova::Vec2(0.5f, 0.5f)),
              "mesh ke bahar  ");

    return 0;
}
