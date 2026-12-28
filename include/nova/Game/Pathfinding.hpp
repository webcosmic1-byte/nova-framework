#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Game pathfinding — NavGrid + A* / BFS / Dijkstra
//
//  Usage:
//      nova::NavGrid grid = nova::NavGrid::fromRows({
//          "....#",
//          "....#",
//          "####.",
//      });                            // '#' = wall, '.' = khula
//
//      nova::PathResult r = nova::astar(grid, {0, 0}, {4, 2});
//      if (r.found) {
//          for (const nova::GridPos& p : r.path) { ... }
//      }
//
//  A*       — heuristic ke saath sabse sasta raasta (default)
//  Dijkstra — bina heuristic (weighted tiles ke liye theek, thoda dheema)
//  BFS      — bina weight, sirf sabse kam steps
//
//  Tile ka cost 0 = wall (chal nahi sakte), 1 = normal, 2 = daldal (mehnga).
//  diagonal = true -> 8 direction (kona katna mana ho to
//  preventCornerCutting = true rakho).
// ============================================================
struct GridPos {
    int x = 0;
    int y = 0;

    bool operator==(const GridPos& other) const { return x == other.x && y == other.y; }
    bool operator!=(const GridPos& other) const { return !(*this == other); }
    GridPos operator+(const GridPos& other) const { return GridPos{x + other.x, y + other.y}; }
};

struct PathResult {
    bool found = false;
    std::vector<GridPos> path;   // start se goal tak (dono shaamil)
    float cost = 0.0f;           // raaste ka total cost (BFS me steps)
    int expanded = 0;            // search me kitne nodes khule
};

class NavGrid {
public:
    NavGrid() = default;
    NavGrid(int width, int height, float tileCost = 1.0f);

    // ASCII map: wall char = wall, baaki sab khula (floorCost par)
    static NavGrid fromRows(const std::vector<std::string>& rows, char wall = '#',
                            float floorCost = 1.0f);

    int width() const { return width_; }
    int height() const { return height_; }

    bool inBounds(const GridPos& position) const;
    bool walkable(const GridPos& position) const;      // cost > 0
    float cost(const GridPos& position) const;         // 0 = wall

    void setWalkable(const GridPos& position, bool value);
    void setWall(const GridPos& position);
    void setOpen(const GridPos& position);
    void setCost(const GridPos& position, float value);   // 0 = wall
    int walkableCount() const;

    // walkable padosi (4 ya 8). preventCornerCutting = diagonal par dono side khuli ho.
    std::vector<GridPos> neighbors(const GridPos& position, bool diagonal = false,
                                   bool preventCornerCutting = true) const;

private:
    std::size_t index(const GridPos& position) const;
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }

    int width_ = 0;
    int height_ = 0;
    std::vector<float> cost_;
};

struct PathOptions {
    bool diagonal = false;              // 8 direction
    bool preventCornerCutting = true;   // diagonal me kona nahi katna
    float diagonalCost = 1.41421356f;   // diagonal step ka cost
    float heuristicWeight = 1.0f;       // 1 = normal A*, >1 = tez (thoda non-optimal)
};

PathResult astar(const NavGrid& grid, const GridPos& start, const GridPos& goal,
                 const PathOptions& options = PathOptions());
PathResult dijkstra(const NavGrid& grid, const GridPos& start, const GridPos& goal,
                    const PathOptions& options = PathOptions());
PathResult bfs(const NavGrid& grid, const GridPos& start, const GridPos& goal,
               const PathOptions& options = PathOptions());

// beech me koi wall nahi? (grid line traversal)
bool lineOfSight(const NavGrid& grid, const GridPos& from, const GridPos& to);

// string pulling: path ke bekar mod hata deta hai (lineOfSight se)
std::vector<GridPos> smoothPath(const NavGrid& grid, const std::vector<GridPos>& path);

// start se jitni jagah pahunch sakte ho (BFS), start bhi shaamil
std::vector<GridPos> reachable(const NavGrid& grid, const GridPos& start,
                               const PathOptions& options = PathOptions());

// path ki total lambai (tile units me)
float pathLength(const std::vector<GridPos>& path);

} // namespace nova
