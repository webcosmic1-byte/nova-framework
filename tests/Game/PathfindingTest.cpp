// ============================================================
//  nova::Game pathfinding self-check — NavGrid, A*, BFS, Dijkstra
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace nova;

namespace {

GridPos gp(int x, int y) { return GridPos{x, y}; }

bool adjacent(const GridPos& a, const GridPos& b)
{
    const int dx = std::abs(a.x - b.x);
    const int dy = std::abs(a.y - b.y);
    return dx <= 1 && dy <= 1 && (dx + dy) > 0;
}

bool pathIsValid(const NavGrid& grid, const PathResult& result, const GridPos& start, const GridPos& goal)
{
    if (!result.found || result.path.empty()) { return false; }
    if (!(result.path.front() == start) || !(result.path.back() == goal)) { return false; }
    for (std::size_t i = 0; i < result.path.size(); ++i) {
        if (!grid.walkable(result.path[i])) { return false; }
        if (i > 0 && !adjacent(result.path[i - 1], result.path[i])) { return false; }
    }
    return true;
}

} // namespace

NOVA_TEST_MAIN("nova::Game pathfinding")

    // ---- NavGrid basics ----
    {
        const NavGrid grid = NavGrid::fromRows({
            ".....",
            "..##.",
            ".....",
        });

        NOVA_CHECK_EQ(grid.width(), 5);
        NOVA_CHECK_EQ(grid.height(), 3);
        NOVA_CHECK_EQ(grid.walkableCount(), 13);
        NOVA_CHECK_TRUE(grid.walkable(gp(0, 0)));
        NOVA_CHECK_FALSE(grid.walkable(gp(2, 1)));
        NOVA_CHECK_FALSE(grid.walkable(gp(-1, 0)));
        NOVA_CHECK_FALSE(grid.walkable(gp(5, 0)));
        NOVA_CHECK_NEAR(grid.cost(gp(0, 0)), 1.0f, 1e-6f);
        NOVA_CHECK_NEAR(grid.cost(gp(2, 1)), 0.0f, 1e-6f);

        const std::vector<GridPos> four = grid.neighbors(gp(2, 0));
        NOVA_CHECK_EQ(four.size(), 2u);    // neeche wall hai

        // 4 direction neighbours
        const NavGrid small(3, 3);
        NOVA_CHECK_EQ(small.neighbors(gp(1, 1)).size(), 4u);
        NOVA_CHECK_EQ(small.neighbors(gp(0, 0)).size(), 2u);
        NOVA_CHECK_EQ(small.neighbors(gp(1, 1), true).size(), 8u);
    }

    // ---- A*: seedha raasta ----
    {
        const NavGrid grid = NavGrid::fromRows({
            ".....",
            "..##.",
            ".....",
        });

        const PathResult result = astar(grid, gp(0, 0), gp(4, 2));
        NOVA_CHECK_TRUE(result.found);
        NOVA_CHECK_TRUE(pathIsValid(grid, result, gp(0, 0), gp(4, 2)));
        NOVA_CHECK_NEAR(result.cost, 6.0f, 1e-5f);      // 4 right + 2 down
        NOVA_CHECK_EQ(result.path.size(), 7u);
        NOVA_CHECK_TRUE(result.expanded > 0);

        // path me wall nahi
        bool clean = true;
        for (const GridPos& p : result.path) {
            if (!grid.walkable(p)) { clean = false; }
        }
        NOVA_CHECK_TRUE(clean);
    }

    // ---- A*: koi raasta nahi ----
    {
        const NavGrid blocked = NavGrid::fromRows({
            "..#..",
            "..#..",
            "..#..",
        });
        const PathResult result = astar(blocked, gp(0, 0), gp(4, 0));
        NOVA_CHECK_FALSE(result.found);
        NOVA_CHECK_TRUE(result.path.empty());
    }

    // ---- A*: start == goal, blocked start, out of bounds ----
    {
        const NavGrid grid(5, 5);
        const PathResult same = astar(grid, gp(2, 2), gp(2, 2));
        NOVA_CHECK_TRUE(same.found);
        NOVA_CHECK_EQ(same.path.size(), 1u);
        NOVA_CHECK_TRUE(same.path[0] == gp(2, 2));

        NavGrid walled(5, 5);
        walled.setWall(gp(0, 0));
        NOVA_CHECK_FALSE(astar(walled, gp(0, 0), gp(4, 4)).found);
        NOVA_CHECK_FALSE(astar(grid, gp(-1, 0), gp(4, 4)).found);
        NOVA_CHECK_FALSE(astar(grid, gp(0, 0), gp(5, 0)).found);
    }

    // ---- diagonal ----
    {
        const NavGrid grid(5, 5);
        PathOptions options;
        options.diagonal = true;

        const PathResult result = astar(grid, gp(0, 0), gp(4, 4), options);
        NOVA_CHECK_TRUE(result.found);
        NOVA_CHECK_TRUE(pathIsValid(grid, result, gp(0, 0), gp(4, 4)));
        NOVA_CHECK_NEAR(result.cost, 4.0f * 1.41421356f, 1e-4f);
        NOVA_CHECK_EQ(result.path.size(), 5u);           // 4 diagonal steps

        // bina diagonal: 8 steps
        const PathResult straight = astar(grid, gp(0, 0), gp(4, 4));
        NOVA_CHECK_NEAR(straight.cost, 8.0f, 1e-5f);
        NOVA_CHECK_TRUE(result.cost < straight.cost);
    }

    // ---- diagonal: kona nahi katna ----
    {
        const NavGrid corner = NavGrid::fromRows({
            ".#",
            "#.",
        });

        PathOptions options;
        options.diagonal = true;
        options.preventCornerCutting = true;
        NOVA_CHECK_FALSE(astar(corner, gp(0, 0), gp(1, 1), options).found);

        options.preventCornerCutting = false;
        const PathResult cut = astar(corner, gp(0, 0), gp(1, 1), options);
        NOVA_CHECK_TRUE(cut.found);
        NOVA_CHECK_EQ(cut.path.size(), 2u);
        NOVA_CHECK_NEAR(cut.cost, 1.41421356f, 1e-4f);
    }

    // ---- weighted tiles: A* mehngi tile se bachta hai ----
    {
        NavGrid grid(3, 3);
        grid.setCost(gp(1, 0), 5.0f);          // seedhe raaste me daldal

        const PathResult result = astar(grid, gp(0, 0), gp(2, 0));
        NOVA_CHECK_TRUE(result.found);
        NOVA_CHECK_TRUE(pathIsValid(grid, result, gp(0, 0), gp(2, 0)));
        NOVA_CHECK_NEAR(result.cost, 4.0f, 1e-4f);  // neeche se ghoom kar

        bool avoided = true;
        for (const GridPos& p : result.path) {
            if (p == gp(1, 0)) { avoided = false; }
        }
        NOVA_CHECK_TRUE(avoided);

        // Dijkstra bhi wahi cost deta hai
        const PathResult other = dijkstra(grid, gp(0, 0), gp(2, 0));
        NOVA_CHECK_TRUE(other.found);
        NOVA_CHECK_NEAR(other.cost, result.cost, 1e-4f);

        // setCost 0 -> wall
        grid.setCost(gp(1, 1), 0.0f);
        NOVA_CHECK_FALSE(grid.walkable(gp(1, 1)));
        NOVA_CHECK_TRUE(astar(grid, gp(0, 0), gp(2, 0)).found);   // (2,1) se nikal jayega
    }

    // ---- BFS ----
    {
        const NavGrid grid(5, 5);
        const PathResult result = bfs(grid, gp(0, 0), gp(4, 4));
        NOVA_CHECK_TRUE(result.found);
        NOVA_CHECK_TRUE(pathIsValid(grid, result, gp(0, 0), gp(4, 4)));
        NOVA_CHECK_EQ(result.path.size(), 9u);       // 8 steps
        NOVA_CHECK_NEAR(result.cost, 8.0f, 1e-5f);

        const NavGrid blocked = NavGrid::fromRows({
            "..#..",
            "..#..",
            "..#..",
        });
        NOVA_CHECK_FALSE(bfs(blocked, gp(0, 0), gp(4, 0)).found);
        NOVA_CHECK_TRUE(bfs(grid, gp(1, 1), gp(1, 1)).found);
    }

    // ---- lineOfSight ----
    {
        const NavGrid open(5, 5);
        NOVA_CHECK_TRUE(lineOfSight(open, gp(0, 0), gp(4, 0)));
        NOVA_CHECK_TRUE(lineOfSight(open, gp(0, 0), gp(4, 4)));
        NOVA_CHECK_TRUE(lineOfSight(open, gp(2, 2), gp(2, 2)));

        const NavGrid walled = NavGrid::fromRows({
            ".....",
            "..#..",
            ".....",
        });
        NOVA_CHECK_FALSE(lineOfSight(walled, gp(0, 1), gp(4, 1)));
        NOVA_CHECK_TRUE(lineOfSight(walled, gp(0, 0), gp(4, 0)));

        const NavGrid corner = NavGrid::fromRows({
            ".#",
            "#.",
        });
        NOVA_CHECK_FALSE(lineOfSight(corner, gp(0, 0), gp(1, 1)));   // kona katna
    }

    // ---- smoothPath ----
    {
        const NavGrid open(5, 5);
        const PathResult raw = astar(open, gp(0, 0), gp(4, 4));
        NOVA_CHECK_EQ(raw.path.size(), 9u);

        const std::vector<GridPos> smooth = smoothPath(open, raw.path);
        NOVA_CHECK_EQ(smooth.size(), 2u);            // seedha
        NOVA_CHECK_TRUE(smooth.front() == gp(0, 0));
        NOVA_CHECK_TRUE(smooth.back() == gp(4, 4));

        const NavGrid walled = NavGrid::fromRows({
            ".....",
            "####.",
            ".....",
        });
        const PathResult around = astar(walled, gp(0, 0), gp(4, 2));
        NOVA_CHECK_TRUE(around.found);
        const std::vector<GridPos> smoothed = smoothPath(walled, around.path);
        NOVA_CHECK_TRUE(smoothed.size() <= around.path.size());
        NOVA_CHECK_TRUE(smoothed.size() >= 2u);
        NOVA_CHECK_TRUE(smoothed.front() == gp(0, 0));
        NOVA_CHECK_TRUE(smoothed.back() == gp(4, 2));

        bool losOk = true;
        for (std::size_t i = 1; i < smoothed.size(); ++i) {
            if (!lineOfSight(walled, smoothed[i - 1], smoothed[i])) { losOk = false; }
        }
        NOVA_CHECK_TRUE(losOk);
    }

    // ---- reachable ----
    {
        const NavGrid grid = NavGrid::fromRows({
            "..#..",
            "..#..",
            "..#..",
        });
        const std::vector<GridPos> left = reachable(grid, gp(0, 0));
        NOVA_CHECK_EQ(left.size(), 6u);              // 2 column x 3 row
        NOVA_CHECK_TRUE(reachable(grid, gp(2, 0)).empty());   // wall par se kuch nahi
    }

    // ---- pathLength ----
    {
        NOVA_CHECK_NEAR(pathLength({gp(0, 0), gp(1, 0), gp(1, 1)}), 2.0f, 1e-5f);
        NOVA_CHECK_NEAR(pathLength({gp(0, 0), gp(1, 1)}), 1.41421356f, 1e-4f);
        NOVA_CHECK_NEAR(pathLength({gp(0, 0)}), 0.0f, 1e-6f);
    }

NOVA_TEST_END()
