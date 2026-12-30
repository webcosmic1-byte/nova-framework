#pragma once

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

#include <nova/Game/Tilemap.hpp>
#include <nova/Game/Vec2.hpp>

namespace nova {

// ============================================================
//  nova::Game navmesh — convex polygons + A* + funnel string pulling
//
//  Usage:
//      nova::NavMesh mesh;
//      mesh.addPolygon({nova::Vec2(0, 0), nova::Vec2(4, 0), nova::Vec2(4, 4),
//                       nova::Vec2(0, 4)});
//      mesh.addPolygon({nova::Vec2(4, 0), nova::Vec2(8, 0), nova::Vec2(8, 4),
//                       nova::Vec2(4, 4)});
//      mesh.build();                       // shared edges -> neighbour links
//
//      mesh.polygonCount();                // 2
//      mesh.findPolygon(nova::Vec2(1, 1)); // 0
//      mesh.contains(nova::Vec2(9, 9));    // false
//      mesh.closestPoint(nova::Vec2(9, 1));// {8, 1}
//
//      std::vector<nova::Vec2> path = mesh.findPath(nova::Vec2(1, 1),
//                                                   nova::Vec2(7, 3));
//      // path = { {1,1}, {7,3} } — funnel ne seedha kar diya
//
//  Tilemap se ek line me:
//      nova::NavMesh mesh = nova::NavMesh::fromTilemap(map);
//      // har chalne wale tile ka ek quad polygon, shared edges linked
//
//  Polygon ki winding normalise ho jaati hai (CCW) — funnel ka
//  left/right isi par depend karta hai, isliye order ki fikar nahi.
//
//  findPath(): A* polygon ke centroid se centroid ki doori par chalta
//  hai (heuristic = centroid se goal ki doori), corridor milne ke baad
//  "simple stupid funnel" algorithm portals ko string-pull karta hai.
//  Start ya goal kisi polygon ke andar nahi -> khaali vector.
//  build() ke bina sirf wahi path milta hai jab dono ek hi polygon me ho.
// ============================================================
class NavMesh {
public:
    NavMesh() = default;

    // ---- banana ----
    // convex polygon (kam se kam 3 vertex). index deta hai, galat -> -1.
    int addPolygon(const std::vector<Vec2>& vertices);

    // shared edges dhoondh ke neighbour links bana do (dobara call karna safe)
    void build();
    bool isBuilt() const { return built_; }
    void clear();

    // ---- padhna ----
    int polygonCount() const { return static_cast<int>(polygons_.size()); }
    std::size_t edgeCount() const;                  // sab polygons ke edges
    const std::vector<Vec2>& polygon(int index) const;      // galat -> khaali
    const std::vector<int>& neighbors(int index) const;     // galat -> khaali
    int neighborCount(int index) const;
    Vec2 centroid(int index) const;                 // galat -> {0, 0}

    // ---- queries ----
    int findPolygon(const Vec2& point) const;       // -1 = kisi me nahi
    bool contains(const Vec2& point) const;
    Vec2 closestPoint(const Vec2& point) const;     // mesh par sabse najdeeki point

    // smooth path: start -> ... -> goal (dono shaamil). khaali = raasta nahi.
    std::vector<Vec2> findPath(const Vec2& start, const Vec2& goal) const;

    // ---- tilemap se ----
    // har chalne wale (non-solid) tile ka ek quad polygon
    static NavMesh fromTilemap(const Tilemap& map);
    // layerName wali layer me jinke tile hain (gid != 0) aur solid nahi
    static NavMesh fromTilemap(const Tilemap& map, const std::string& layerName);

private:
    struct Polygon {
        std::vector<Vec2> vertices;     // CCW
        std::vector<int> neighbors;     // edge i ke paar ka polygon, -1 = koi nahi
        Vec2 center;
    };

    const std::vector<Vec2>& verticesOf(int index) const;

    // deque: addPolygon() ke baad bhi inka reference stable rehta hai
    std::deque<Polygon> polygons_;
    bool built_ = false;
};

} // namespace nova
