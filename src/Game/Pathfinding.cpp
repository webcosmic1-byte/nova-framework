// ============================================================
//  nova::Game pathfinding — implementation
// ============================================================

#include <nova/Game/Pathfinding.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace nova {

namespace {

constexpr float kInfinity = std::numeric_limits<float>::infinity();

float heuristic(const GridPos& a, const GridPos& b, const PathOptions& options)
{
    const float dx = static_cast<float>(std::abs(a.x - b.x));
    const float dy = static_cast<float>(std::abs(a.y - b.y));
    if (options.diagonal) {
        // octile distance
        const float low = dx < dy ? dx : dy;
        const float high = dx < dy ? dy : dx;
        return high + (options.diagonalCost - 1.0f) * low;
    }
    return dx + dy;
}

float stepCost(const NavGrid& grid, const GridPos& from, const GridPos& to, const PathOptions& options)
{
    const bool isDiagonal = from.x != to.x && from.y != to.y;
    return grid.cost(to) * (isDiagonal ? options.diagonalCost : 1.0f);
}

std::vector<GridPos> reconstruct(const std::vector<int>& cameFrom, int startIndex, int goalIndex,
                                 int width)
{
    std::vector<GridPos> path;
    int current = goalIndex;
    while (current != -1) {
        path.push_back(GridPos{current % width, current / width});
        if (current == startIndex) { break; }
        current = cameFrom[static_cast<std::size_t>(current)];
    }
    std::reverse(path.begin(), path.end());
    return path;
}

// A* / Dijkstra ka common core. useHeuristic = false -> Dijkstra.
PathResult bestFirstSearch(const NavGrid& grid, const GridPos& start, const GridPos& goal,
                           const PathOptions& options, bool useHeuristic)
{
    PathResult result;
    if (!grid.inBounds(start) || !grid.inBounds(goal)) { return result; }
    if (!grid.walkable(start) || !grid.walkable(goal)) { return result; }

    const int width = grid.width();
    const int height = grid.height();
    const int total = width * height;
    const int startIndex = start.y * width + start.x;
    const int goalIndex = goal.y * width + goal.x;

    if (startIndex == goalIndex) {
        result.found = true;
        result.path.push_back(start);
        return result;
    }

    struct Node {
        float priority;
        int index;
    };
    struct Compare {
        bool operator()(const Node& a, const Node& b) const
        {
            if (a.priority != b.priority) { return a.priority > b.priority; }
            return a.index > b.index;
        }
    };

    std::vector<float> gScore(static_cast<std::size_t>(total), kInfinity);
    std::vector<int> cameFrom(static_cast<std::size_t>(total), -1);
    std::vector<char> closed(static_cast<std::size_t>(total), 0);
    std::priority_queue<Node, std::vector<Node>, Compare> open;

    const float weight = options.heuristicWeight > 0.0f ? options.heuristicWeight : 1.0f;

    gScore[static_cast<std::size_t>(startIndex)] = 0.0f;
    open.push(Node{useHeuristic ? heuristic(start, goal, options) * weight : 0.0f, startIndex});

    while (!open.empty()) {
        const int current = open.top().index;
        open.pop();
        if (closed[static_cast<std::size_t>(current)]) { continue; }
        closed[static_cast<std::size_t>(current)] = 1;
        ++result.expanded;

        if (current == goalIndex) {
            result.found = true;
            result.cost = gScore[static_cast<std::size_t>(current)];
            result.path = reconstruct(cameFrom, startIndex, goalIndex, width);
            return result;
        }

        const GridPos currentPos{current % width, current / width};
        const std::vector<GridPos> neighbours = grid.neighbors(currentPos, options.diagonal,
                                                                options.preventCornerCutting);
        for (const GridPos& next : neighbours) {
            const int nextIndex = next.y * width + next.x;
            if (closed[static_cast<std::size_t>(nextIndex)]) { continue; }

            const float tentative = gScore[static_cast<std::size_t>(current)]
                                  + stepCost(grid, currentPos, next, options);
            if (tentative < gScore[static_cast<std::size_t>(nextIndex)]) {
                gScore[static_cast<std::size_t>(nextIndex)] = tentative;
                cameFrom[static_cast<std::size_t>(nextIndex)] = current;
                const float priority = tentative
                    + (useHeuristic ? heuristic(next, goal, options) * weight : 0.0f);
                open.push(Node{priority, nextIndex});
            }
        }
    }
    return result;
}

} // namespace

// ============================================================
//  NavGrid
// ============================================================

NavGrid::NavGrid(int width, int height, float tileCost)
    : width_(width > 0 ? width : 0),
      height_(height > 0 ? height : 0),
      cost_(static_cast<std::size_t>(width > 0 ? width : 0) * static_cast<std::size_t>(height > 0 ? height : 0),
            tileCost > 0.0f ? tileCost : 1.0f)
{
}

NavGrid NavGrid::fromRows(const std::vector<std::string>& rows, char wall, float floorCost)
{
    int width = 0;
    for (const std::string& row : rows) {
        width = std::max(width, static_cast<int>(row.size()));
    }
    NavGrid grid(width, static_cast<int>(rows.size()), floorCost);
    for (int y = 0; y < static_cast<int>(rows.size()); ++y) {
        for (int x = 0; x < static_cast<int>(rows[static_cast<std::size_t>(y)].size()); ++x) {
            if (rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] == wall) {
                grid.setWall(GridPos{x, y});
            }
        }
    }
    return grid;
}

std::size_t NavGrid::index(const GridPos& position) const
{
    return static_cast<std::size_t>(position.y) * static_cast<std::size_t>(width_)
         + static_cast<std::size_t>(position.x);
}

bool NavGrid::inBounds(const GridPos& position) const
{
    return inside(position.x, position.y);
}

bool NavGrid::walkable(const GridPos& position) const
{
    if (!inBounds(position)) { return false; }
    return cost_[index(position)] > 0.0f;
}

float NavGrid::cost(const GridPos& position) const
{
    if (!inBounds(position)) { return 0.0f; }
    return cost_[index(position)];
}

void NavGrid::setWalkable(const GridPos& position, bool value)
{
    if (!inBounds(position)) { return; }
    const std::size_t i = index(position);
    if (value) {
        if (cost_[i] <= 0.0f) { cost_[i] = 1.0f; }
    } else {
        cost_[i] = 0.0f;
    }
}

void NavGrid::setWall(const GridPos& position) { setWalkable(position, false); }
void NavGrid::setOpen(const GridPos& position) { setWalkable(position, true); }

void NavGrid::setCost(const GridPos& position, float value)
{
    if (!inBounds(position)) { return; }
    cost_[index(position)] = value > 0.0f ? value : 0.0f;
}

int NavGrid::walkableCount() const
{
    int count = 0;
    for (float value : cost_) {
        if (value > 0.0f) { ++count; }
    }
    return count;
}

std::vector<GridPos> NavGrid::neighbors(const GridPos& position, bool diagonal,
                                        bool preventCornerCutting) const
{
    std::vector<GridPos> result;
    if (!walkable(position)) { return result; }

    static const int dirs4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& dir : dirs4) {
        const GridPos next{position.x + dir[0], position.y + dir[1]};
        if (walkable(next)) { result.push_back(next); }
    }

    if (diagonal) {
        static const int dirsDiag[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
        for (const auto& dir : dirsDiag) {
            const GridPos next{position.x + dir[0], position.y + dir[1]};
            if (!walkable(next)) { continue; }
            if (preventCornerCutting) {
                // dono side ki tiles khuli honi chahiye
                if (!walkable(GridPos{position.x + dir[0], position.y})
                    || !walkable(GridPos{position.x, position.y + dir[1]})) {
                    continue;
                }
            }
            result.push_back(next);
        }
    }
    return result;
}

// ============================================================
//  search functions
// ============================================================

PathResult astar(const NavGrid& grid, const GridPos& start, const GridPos& goal,
                 const PathOptions& options)
{
    return bestFirstSearch(grid, start, goal, options, true);
}

PathResult dijkstra(const NavGrid& grid, const GridPos& start, const GridPos& goal,
                    const PathOptions& options)
{
    return bestFirstSearch(grid, start, goal, options, false);
}

PathResult bfs(const NavGrid& grid, const GridPos& start, const GridPos& goal,
               const PathOptions& options)
{
    PathResult result;
    if (!grid.inBounds(start) || !grid.inBounds(goal)) { return result; }
    if (!grid.walkable(start) || !grid.walkable(goal)) { return result; }

    const int width = grid.width();
    const int height = grid.height();
    const int total = width * height;
    const int startIndex = start.y * width + start.x;
    const int goalIndex = goal.y * width + goal.x;

    if (startIndex == goalIndex) {
        result.found = true;
        result.path.push_back(start);
        return result;
    }

    std::vector<int> cameFrom(static_cast<std::size_t>(total), -1);
    std::vector<int> distance(static_cast<std::size_t>(total), -1);
    std::vector<char> seen(static_cast<std::size_t>(total), 0);
    std::deque<int> queue;

    seen[static_cast<std::size_t>(startIndex)] = 1;
    distance[static_cast<std::size_t>(startIndex)] = 0;
    queue.push_back(startIndex);

    while (!queue.empty()) {
        const int current = queue.front();
        queue.pop_front();
        ++result.expanded;

        if (current == goalIndex) {
            result.found = true;
            result.cost = static_cast<float>(distance[static_cast<std::size_t>(current)]);
            result.path = reconstruct(cameFrom, startIndex, goalIndex, width);
            return result;
        }

        const GridPos currentPos{current % width, current / width};
        const std::vector<GridPos> neighbours = grid.neighbors(currentPos, options.diagonal,
                                                                options.preventCornerCutting);
        for (const GridPos& next : neighbours) {
            const int nextIndex = next.y * width + next.x;
            if (seen[static_cast<std::size_t>(nextIndex)]) { continue; }
            seen[static_cast<std::size_t>(nextIndex)] = 1;
            cameFrom[static_cast<std::size_t>(nextIndex)] = current;
            distance[static_cast<std::size_t>(nextIndex)] =
                distance[static_cast<std::size_t>(current)] + 1;
            queue.push_back(nextIndex);
        }
    }
    return result;
}

// ============================================================
//  helpers
// ============================================================

bool lineOfSight(const NavGrid& grid, const GridPos& from, const GridPos& to)
{
    if (!grid.walkable(from) || !grid.walkable(to)) { return false; }

    const double x0 = from.x + 0.5;
    const double y0 = from.y + 0.5;
    const double dx = static_cast<double>(to.x - from.x);
    const double dy = static_cast<double>(to.y - from.y);

    const int stepX = dx > 0.0 ? 1 : (dx < 0.0 ? -1 : 0);
    const int stepY = dy > 0.0 ? 1 : (dy < 0.0 ? -1 : 0);

    const double inf = std::numeric_limits<double>::infinity();
    const double tDeltaX = dx != 0.0 ? 1.0 / std::fabs(dx) : inf;
    const double tDeltaY = dy != 0.0 ? 1.0 / std::fabs(dy) : inf;

    double tMaxX = inf;
    if (stepX > 0) { tMaxX = (std::floor(x0) + 1.0 - x0) / std::fabs(dx); }
    else if (stepX < 0) { tMaxX = (x0 - std::floor(x0)) / std::fabs(dx); }

    double tMaxY = inf;
    if (stepY > 0) { tMaxY = (std::floor(y0) + 1.0 - y0) / std::fabs(dy); }
    else if (stepY < 0) { tMaxY = (y0 - std::floor(y0)) / std::fabs(dy); }

    int cx = from.x;
    int cy = from.y;

    while (cx != to.x || cy != to.y) {
        if (tMaxX < tMaxY - 1e-12) {
            tMaxX += tDeltaX;
            cx += stepX;
        } else if (tMaxY < tMaxX - 1e-12) {
            tMaxY += tDeltaY;
            cy += stepY;
        } else {
            // bilkul kone par se guzar rahe hain — dono side ki tiles khuli honi chahiye
            if (!grid.walkable(GridPos{cx + stepX, cy}) || !grid.walkable(GridPos{cx, cy + stepY})) {
                return false;
            }
            tMaxX += tDeltaX;
            tMaxY += tDeltaY;
            cx += stepX;
            cy += stepY;
        }

        if (cx == to.x && cy == to.y) { return true; }
        if (!grid.walkable(GridPos{cx, cy})) { return false; }
    }
    return true;
}

std::vector<GridPos> smoothPath(const NavGrid& grid, const std::vector<GridPos>& path)
{
    if (path.size() <= 2) { return path; }

    std::vector<GridPos> result;
    result.push_back(path.front());

    std::size_t i = 0;
    while (i + 1 < path.size()) {
        std::size_t farthest = i + 1;
        for (std::size_t j = path.size() - 1; j > i; --j) {
            if (lineOfSight(grid, path[i], path[j])) {
                farthest = j;
                break;
            }
        }
        result.push_back(path[farthest]);
        i = farthest;
    }
    return result;
}

std::vector<GridPos> reachable(const NavGrid& grid, const GridPos& start, const PathOptions& options)
{
    std::vector<GridPos> result;
    if (!grid.walkable(start)) { return result; }

    const int width = grid.width();
    const int total = width * grid.height();
    std::vector<char> seen(static_cast<std::size_t>(total), 0);
    std::deque<GridPos> queue;

    queue.push_back(start);
    seen[static_cast<std::size_t>(start.y * width + start.x)] = 1;

    while (!queue.empty()) {
        const GridPos current = queue.front();
        queue.pop_front();
        result.push_back(current);

        for (const GridPos& next : grid.neighbors(current, options.diagonal, options.preventCornerCutting)) {
            const std::size_t index = static_cast<std::size_t>(next.y * width + next.x);
            if (seen[index]) { continue; }
            seen[index] = 1;
            queue.push_back(next);
        }
    }
    return result;
}

float pathLength(const std::vector<GridPos>& path)
{
    float total = 0.0f;
    for (std::size_t i = 1; i < path.size(); ++i) {
        const float dx = static_cast<float>(path[i].x - path[i - 1].x);
        const float dy = static_cast<float>(path[i].y - path[i - 1].y);
        total += std::sqrt(dx * dx + dy * dy);
    }
    return total;
}

} // namespace nova
