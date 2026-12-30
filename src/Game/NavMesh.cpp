// ============================================================
//  nova::NavMesh — convex polygons + A* + funnel string pulling
// ============================================================

#include <nova/Game/NavMesh.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace nova {

namespace {

constexpr float kEps = 1e-4f;

bool samePoint(const Vec2& a, const Vec2& b)
{
    return std::fabs(a.x - b.x) <= kEps && std::fabs(a.y - b.y) <= kEps;
}

// shoelace ka double area — positive = CCW
float signedArea2(const std::vector<Vec2>& vertices)
{
    float sum = 0.0f;
    const std::size_t count = vertices.size();
    for (std::size_t i = 0; i < count; ++i) {
        const Vec2& a = vertices[i];
        const Vec2& b = vertices[(i + 1) % count];
        sum += a.x * b.y - b.x * a.y;
    }
    return sum;
}

// Mononen ka triarea2: (c - a) x (b - a). Funnel isi sign convention par chalta hai.
float triArea(const Vec2& a, const Vec2& b, const Vec2& c)
{
    return (c.x - a.x) * (b.y - a.y) - (b.x - a.x) * (c.y - a.y);
}

Vec2 closestOnSegment(const Vec2& a, const Vec2& b, const Vec2& point)
{
    const Vec2 ab = b - a;
    const float lengthSquared = ab.lengthSquared();
    if (lengthSquared <= 1e-12f) { return a; }
    float t = (point - a).dot(ab) / lengthSquared;
    t = std::max(0.0f, std::min(1.0f, t));
    return a + ab * t;
}

struct Portal {
    Vec2 left;
    Vec2 right;
};

void pushUnique(std::vector<Vec2>& path, const Vec2& point)
{
    if (!path.empty() && samePoint(path.back(), point)) { return; }
    path.push_back(point);
}

// "simple stupid funnel" — corridor ke portals ko string-pull karta hai
std::vector<Vec2> stringPull(const Vec2& start, const std::vector<Portal>& portals,
                             const Vec2& goal)
{
    std::vector<Vec2> path;
    pushUnique(path, start);

    Vec2 apex = start;
    Vec2 left = start;
    Vec2 right = start;
    int apexIndex = 0;
    int leftIndex = 0;
    int rightIndex = 0;

    std::vector<Portal> all = portals;
    all.push_back(Portal{goal, goal});          // aakhri portal = goal hi

    for (std::size_t i = 0; i < all.size(); ++i) {
        const Vec2 pLeft = all[i].left;
        const Vec2 pRight = all[i].right;

        // ---- right side ----
        if (triArea(apex, right, pRight) <= 0.0f) {
            if (samePoint(apex, right) || triArea(apex, left, pRight) > 0.0f) {
                right = pRight;
                rightIndex = static_cast<int>(i);
            } else {
                // funnel tight ho gaya -> left corner par mudo
                pushUnique(path, left);
                apex = left;
                apexIndex = leftIndex;
                left = apex;
                right = apex;
                leftIndex = apexIndex;
                rightIndex = apexIndex;
                i = static_cast<std::size_t>(apexIndex);
                continue;
            }
        }

        // ---- left side ----
        if (triArea(apex, left, pLeft) >= 0.0f) {
            if (samePoint(apex, left) || triArea(apex, right, pLeft) < 0.0f) {
                left = pLeft;
                leftIndex = static_cast<int>(i);
            } else {
                pushUnique(path, right);
                apex = right;
                apexIndex = rightIndex;
                left = apex;
                right = apex;
                leftIndex = apexIndex;
                rightIndex = apexIndex;
                i = static_cast<std::size_t>(apexIndex);
                continue;
            }
        }
    }

    pushUnique(path, goal);
    return path;
}

} // namespace

// ============================================================
//  banana / build
// ============================================================
int NavMesh::addPolygon(const std::vector<Vec2>& vertices)
{
    if (vertices.size() < 3) { return -1; }

    Polygon polygon;
    polygon.vertices = vertices;
    const float area2 = signedArea2(polygon.vertices);
    if (std::fabs(area2) <= 1e-6f) { return -1; }       // zero area — kuch nahi
    if (area2 < 0.0f) {
        std::reverse(polygon.vertices.begin(), polygon.vertices.end());   // CCW banao
    }

    polygon.neighbors.assign(polygon.vertices.size(), -1);

    Vec2 sum;
    for (const Vec2& vertex : polygon.vertices) { sum += vertex; }
    polygon.center = sum / static_cast<float>(polygon.vertices.size());

    polygons_.push_back(std::move(polygon));
    built_ = false;
    return static_cast<int>(polygons_.size()) - 1;
}

void NavMesh::build()
{
    for (Polygon& polygon : polygons_) {
        polygon.neighbors.assign(polygon.vertices.size(), -1);
    }

    const int count = polygonCount();
    for (int i = 0; i < count; ++i) {
        Polygon& a = polygons_[static_cast<std::size_t>(i)];
        const std::size_t aCount = a.vertices.size();
        for (int j = i + 1; j < count; ++j) {
            Polygon& b = polygons_[static_cast<std::size_t>(j)];
            const std::size_t bCount = b.vertices.size();
            for (std::size_t ei = 0; ei < aCount; ++ei) {
                const Vec2& a0 = a.vertices[ei];
                const Vec2& a1 = a.vertices[(ei + 1) % aCount];
                for (std::size_t ej = 0; ej < bCount; ++ej) {
                    const Vec2& b0 = b.vertices[ej];
                    const Vec2& b1 = b.vertices[(ej + 1) % bCount];
                    const bool same = (samePoint(a0, b0) && samePoint(a1, b1));
                    const bool flipped = (samePoint(a0, b1) && samePoint(a1, b0));
                    if (!same && !flipped) { continue; }
                    a.neighbors[ei] = j;
                    b.neighbors[ej] = i;
                }
            }
        }
    }

    built_ = true;
}

void NavMesh::clear()
{
    polygons_.clear();
    built_ = false;
}

// ============================================================
//  padhna
// ============================================================
const std::vector<Vec2>& NavMesh::verticesOf(int index) const
{
    static const std::vector<Vec2> kEmpty;
    if (index < 0 || index >= polygonCount()) { return kEmpty; }
    return polygons_[static_cast<std::size_t>(index)].vertices;
}

const std::vector<Vec2>& NavMesh::polygon(int index) const
{
    return verticesOf(index);
}

const std::vector<int>& NavMesh::neighbors(int index) const
{
    static const std::vector<int> kEmpty;
    if (index < 0 || index >= polygonCount()) { return kEmpty; }
    return polygons_[static_cast<std::size_t>(index)].neighbors;
}

int NavMesh::neighborCount(int index) const
{
    const std::vector<int>& list = neighbors(index);
    int count = 0;
    for (const int other : list) {
        if (other >= 0) { ++count; }
    }
    return count;
}

Vec2 NavMesh::centroid(int index) const
{
    if (index < 0 || index >= polygonCount()) { return Vec2(); }
    return polygons_[static_cast<std::size_t>(index)].center;
}

std::size_t NavMesh::edgeCount() const
{
    std::size_t total = 0;
    for (const Polygon& polygon : polygons_) { total += polygon.vertices.size(); }
    return total;
}

// ============================================================
//  queries
// ============================================================
int NavMesh::findPolygon(const Vec2& point) const
{
    const int count = polygonCount();
    for (int index = 0; index < count; ++index) {
        const std::vector<Vec2>& vertices = verticesOf(index);
        const std::size_t vertexCount = vertices.size();
        bool inside = true;
        for (std::size_t i = 0; i < vertexCount; ++i) {
            const Vec2& a = vertices[i];
            const Vec2& b = vertices[(i + 1) % vertexCount];
            // CCW polygon -> andar hone par cross >= 0
            const float cross = (b.x - a.x) * (point.y - a.y) - (b.y - a.y) * (point.x - a.x);
            if (cross < -kEps) {
                inside = false;
                break;
            }
        }
        if (inside) { return index; }
    }
    return -1;
}

bool NavMesh::contains(const Vec2& point) const
{
    return findPolygon(point) >= 0;
}

Vec2 NavMesh::closestPoint(const Vec2& point) const
{
    if (polygons_.empty()) { return point; }
    if (contains(point)) { return point; }

    Vec2 best;
    float bestDistanceSquared = std::numeric_limits<float>::max();
    for (const Polygon& polygon : polygons_) {
        const std::size_t count = polygon.vertices.size();
        for (std::size_t i = 0; i < count; ++i) {
            const Vec2& a = polygon.vertices[i];
            const Vec2& b = polygon.vertices[(i + 1) % count];
            const Vec2 candidate = closestOnSegment(a, b, point);
            const float distanceSquared = candidate.distanceSquared(point);
            if (distanceSquared < bestDistanceSquared) {
                bestDistanceSquared = distanceSquared;
                best = candidate;
            }
        }
    }
    return best;
}

// ============================================================
//  findPath — A* over polygons + funnel
// ============================================================
std::vector<Vec2> NavMesh::findPath(const Vec2& start, const Vec2& goal) const
{
    std::vector<Vec2> path;
    if (polygons_.empty()) { return path; }

    const int startPolygon = findPolygon(start);
    const int goalPolygon = findPolygon(goal);
    if (startPolygon < 0 || goalPolygon < 0) { return path; }

    if (startPolygon == goalPolygon) {
        pushUnique(path, start);
        pushUnique(path, goal);
        return path;
    }

    // ---- A* (polygon ke centroid se centroid ki doori) ----
    const int count = polygonCount();
    const float kInfinity = std::numeric_limits<float>::max();

    std::vector<float> cost(static_cast<std::size_t>(count), kInfinity);
    std::vector<int> cameFrom(static_cast<std::size_t>(count), -1);
    std::vector<unsigned char> closed(static_cast<std::size_t>(count), 0);

    using QueueItem = std::pair<float, int>;
    std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> open;

    cost[static_cast<std::size_t>(startPolygon)] = 0.0f;
    // heuristic admissible hona chahiye: A* ka step cost centroid-to-centroid
    // hai, isliye bacha hua cost bhi centroid se naapa jaata hai. Pehle `goal`
    // (goal polygon ke andar ka koi bhi point) use hota tha, jo remaining cost
    // se zyada ho sakta tha -> inadmissible -> non-optimal path.
    const Vec2 goalCentroid = centroid(goalPolygon);
    open.push(QueueItem(centroid(startPolygon).distance(goalCentroid), startPolygon));

    while (!open.empty()) {
        const int current = open.top().second;
        open.pop();
        if (closed[static_cast<std::size_t>(current)] != 0) { continue; }
        closed[static_cast<std::size_t>(current)] = 1;
        if (current == goalPolygon) { break; }

        const std::vector<int>& links = neighbors(current);
        const std::size_t edgeCountLocal = links.size();
        for (std::size_t e = 0; e < edgeCountLocal; ++e) {
            const int next = links[e];
            if (next < 0 || closed[static_cast<std::size_t>(next)] != 0) { continue; }

            const float step = centroid(current).distance(centroid(next));
            const float nextCost = cost[static_cast<std::size_t>(current)] + step;
            if (nextCost >= cost[static_cast<std::size_t>(next)]) { continue; }

            cost[static_cast<std::size_t>(next)] = nextCost;
            cameFrom[static_cast<std::size_t>(next)] = current;
            open.push(QueueItem(nextCost + centroid(next).distance(goalCentroid), next));
        }
    }

    if (cameFrom[static_cast<std::size_t>(goalPolygon)] < 0) { return path; }   // raasta nahi

    // corridor: start polygon se goal polygon tak
    std::vector<int> corridor;
    for (int at = goalPolygon; at >= 0; at = cameFrom[static_cast<std::size_t>(at)]) {
        corridor.push_back(at);
        if (at == startPolygon) { break; }
    }
    if (corridor.empty() || corridor.back() != startPolygon) { return path; }
    std::reverse(corridor.begin(), corridor.end());

    // ---- corridor se portals banao ----
    std::vector<Portal> portals;
    for (std::size_t k = 0; k + 1 < corridor.size(); ++k) {
        const int from = corridor[k];
        const int to = corridor[k + 1];
        const std::vector<Vec2>& vertices = verticesOf(from);
        const std::vector<int>& links = neighbors(from);
        const std::size_t vertexCount = vertices.size();
        for (std::size_t e = 0; e < vertexCount; ++e) {
            if (links[e] != to) { continue; }
            // CCW polygon ka edge (v[e] -> v[e+1]): andar baayi taraf hai,
            // isliye bahar nikalte waqt left = v[e+1], right = v[e].
            portals.push_back(Portal{vertices[(e + 1) % vertexCount], vertices[e]});
            break;
        }
    }

    return stringPull(start, portals, goal);
}

// ============================================================
//  tilemap se
// ============================================================
NavMesh NavMesh::fromTilemap(const Tilemap& map)
{
    NavMesh mesh;
    const float half = map.tileSize() * 0.5f;
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            if (map.isSolid(x, y)) { continue; }
            const Vec2 center = map.tileToWorld(x, y);
            mesh.addPolygon({Vec2(center.x - half, center.y - half),
                             Vec2(center.x + half, center.y - half),
                             Vec2(center.x + half, center.y + half),
                             Vec2(center.x - half, center.y + half)});
        }
    }
    mesh.build();
    return mesh;
}

NavMesh NavMesh::fromTilemap(const Tilemap& map, const std::string& layerName)
{
    const int layer = map.layerIndex(layerName);
    if (layerName.empty() || layer < 0) { return fromTilemap(map); }

    NavMesh mesh;
    const float half = map.tileSize() * 0.5f;
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            if (map.isSolid(x, y)) { continue; }
            if (map.getTile(layer, x, y) == 0) { continue; }
            const Vec2 center = map.tileToWorld(x, y);
            mesh.addPolygon({Vec2(center.x - half, center.y - half),
                             Vec2(center.x + half, center.y - half),
                             Vec2(center.x + half, center.y + half),
                             Vec2(center.x - half, center.y + half)});
        }
    }
    mesh.build();
    return mesh;
}

} // namespace nova
