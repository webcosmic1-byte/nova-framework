// ============================================================
//  nova::Game navmesh self-check — convex polygons, neighbour links,
//  point queries, A* + funnel path, tilemap se navmesh
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace nova;

namespace {

constexpr float kEps = 1e-3f;

std::vector<Vec2> quad(float x0, float y0, float x1, float y1)
{
    return {Vec2(x0, y0), Vec2(x1, y0), Vec2(x1, y1), Vec2(x0, y1)};
}

// ek quad polygon jod do (aas-paas wale quads ka shared edge link ho jaata hai)
int addQuad(NavMesh& mesh, int tileX, int tileY)
{
    return mesh.addPolygon(quad(static_cast<float>(tileX), static_cast<float>(tileY),
                                static_cast<float>(tileX + 1), static_cast<float>(tileY + 1)));
}

float pathLength(const std::vector<Vec2>& path)
{
    float total = 0.0f;
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        total += path[i].distance(path[i + 1]);
    }
    return total;
}

bool pathInsideMesh(const NavMesh& mesh, const std::vector<Vec2>& path)
{
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        for (int step = 1; step < 10; ++step) {
            const float t = static_cast<float>(step) / 10.0f;
            const Vec2 point = path[i].lerp(path[i + 1], t);
            if (!mesh.contains(point)) { return false; }
        }
    }
    return true;
}

} // namespace

NOVA_TEST_MAIN("navmesh")
{
    // ============================================================
    //  1. addPolygon + winding + galat input
    // ============================================================
    {
        NavMesh mesh;
        NOVA_CHECK_EQ(mesh.polygonCount(), 0);
        NOVA_CHECK_FALSE(mesh.isBuilt());
        NOVA_CHECK_TRUE(mesh.polygon(0).empty());
        NOVA_CHECK_TRUE(mesh.neighbors(0).empty());
        NOVA_CHECK_NEAR(mesh.centroid(0).x, 0.0f, kEps);

        const std::vector<Vec2> triangle = {Vec2(0.0f, 0.0f), Vec2(4.0f, 0.0f), Vec2(0.0f, 4.0f)};
        NOVA_CHECK_EQ(mesh.addPolygon(triangle), 0);
        NOVA_CHECK_EQ(mesh.polygonCount(), 1);
        NOVA_CHECK_EQ(static_cast<long long>(mesh.polygon(0).size()), 3);
        NOVA_CHECK_EQ(static_cast<long long>(mesh.edgeCount()), 3);

        // khaali / do point / zero area -> -1
        NOVA_CHECK_EQ(mesh.addPolygon({}), -1);
        NOVA_CHECK_EQ(mesh.addPolygon({Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f)}), -1);
        NOVA_CHECK_EQ(mesh.addPolygon({Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2(2.0f, 2.0f)}), -1);
        NOVA_CHECK_EQ(mesh.polygonCount(), 1);

        // ulti winding (CW) dene par bhi CCW ho jaati hai
        NavMesh cw;
        const std::vector<Vec2> clockwise = {Vec2(0.0f, 0.0f), Vec2(0.0f, 2.0f), Vec2(2.0f, 2.0f),
                                            Vec2(2.0f, 0.0f)};
        NOVA_CHECK_EQ(cw.addPolygon(clockwise), 0);
        const std::vector<Vec2> normalised = cw.polygon(0);
        NOVA_CHECK_EQ(static_cast<long long>(normalised.size()), 4);
        // CCW ka matlab: pehla edge (0,0)->(2,0) jaisa kuch (shoelace positive)
        float area2 = 0.0f;
        for (std::size_t i = 0; i < normalised.size(); ++i) {
            const Vec2& a = normalised[i];
            const Vec2& b = normalised[(i + 1) % normalised.size()];
            area2 += a.x * b.y - b.x * a.y;
        }
        NOVA_CHECK_TRUE(area2 > 0.0f);
        NOVA_CHECK_NEAR(cw.centroid(0).x, 1.0f, kEps);
        NOVA_CHECK_NEAR(cw.centroid(0).y, 1.0f, kEps);
        NOVA_CHECK_EQ(cw.neighborCount(0), 0);
    }

    // ============================================================
    //  2. build() — shared edge -> neighbour link
    // ============================================================
    {
        NavMesh mesh;
        addQuad(mesh, 0, 0);        // 0
        addQuad(mesh, 1, 0);        // 1 (0 ke saath edge share)
        addQuad(mesh, 2, 0);        // 2 (1 ke saath edge share)
        NOVA_CHECK_EQ(mesh.polygonCount(), 3);
        NOVA_CHECK_EQ(mesh.neighborCount(0), 0);      // build se pehle koi link nahi

        mesh.build();
        NOVA_CHECK_TRUE(mesh.isBuilt());
        NOVA_CHECK_EQ(mesh.neighborCount(0), 1);
        NOVA_CHECK_EQ(mesh.neighborCount(1), 2);
        NOVA_CHECK_EQ(mesh.neighborCount(2), 1);
        NOVA_CHECK_EQ(mesh.neighbors(0)[1], 1);
        NOVA_CHECK_EQ(mesh.neighbors(1)[1], 2);
        NOVA_CHECK_EQ(mesh.neighbors(1)[3], 0);
        NOVA_CHECK_EQ(mesh.neighbors(0)[0], -1);

        // dobara build karna safe hai (links reset hoke wahi bante hain)
        mesh.build();
        NOVA_CHECK_EQ(mesh.neighborCount(1), 2);

        // galat index -> khaali
        NOVA_CHECK_TRUE(mesh.polygon(-1).empty());
        NOVA_CHECK_TRUE(mesh.polygon(99).empty());
        NOVA_CHECK_TRUE(mesh.neighbors(99).empty());
        NOVA_CHECK_EQ(mesh.neighborCount(-5), 0);

        mesh.clear();
        NOVA_CHECK_EQ(mesh.polygonCount(), 0);
        NOVA_CHECK_FALSE(mesh.isBuilt());
    }

    // ============================================================
    //  3. findPolygon / contains
    // ============================================================
    {
        NavMesh mesh;
        addQuad(mesh, 0, 0);        // (0,0)..(1,1)
        addQuad(mesh, 1, 0);        // (1,0)..(2,1)
        mesh.build();

        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(0.5f, 0.5f)), 0);
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(1.5f, 0.5f)), 1);
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(0.2f, 0.9f)), 0);
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(5.0f, 5.0f)), -1);
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(-0.5f, 0.5f)), -1);
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(0.5f, 1.5f)), -1);

        NOVA_CHECK_TRUE(mesh.contains(Vec2(0.5f, 0.5f)));
        NOVA_CHECK_TRUE(mesh.contains(Vec2(1.99f, 0.01f)));
        NOVA_CHECK_FALSE(mesh.contains(Vec2(2.5f, 0.5f)));
        NOVA_CHECK_FALSE(mesh.contains(Vec2(1.5f, -1.0f)));

        // khaali mesh me kuch nahi
        NavMesh empty;
        NOVA_CHECK_EQ(empty.findPolygon(Vec2(0.5f, 0.5f)), -1);
        NOVA_CHECK_FALSE(empty.contains(Vec2(0.5f, 0.5f)));
    }

    // ============================================================
    //  4. closestPoint
    // ============================================================
    {
        NavMesh mesh;
        addQuad(mesh, 0, 0);        // (0,0)..(1,1)
        mesh.build();

        // andar ka point waisa hi wapas
        NOVA_CHECK_NEAR(mesh.closestPoint(Vec2(0.4f, 0.6f)).x, 0.4f, kEps);
        NOVA_CHECK_NEAR(mesh.closestPoint(Vec2(0.4f, 0.6f)).y, 0.6f, kEps);

        // daaye kinare se bahar -> usi kinare par
        const Vec2 right = mesh.closestPoint(Vec2(3.0f, 0.5f));
        NOVA_CHECK_NEAR(right.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(right.y, 0.5f, kEps);

        // upar se bahar -> upar wale kinare par
        const Vec2 top = mesh.closestPoint(Vec2(0.25f, 5.0f));
        NOVA_CHECK_NEAR(top.x, 0.25f, kEps);
        NOVA_CHECK_NEAR(top.y, 1.0f, kEps);

        // kone se bahar -> kone par hi
        const Vec2 corner = mesh.closestPoint(Vec2(3.0f, 3.0f));
        NOVA_CHECK_NEAR(corner.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(corner.y, 1.0f, kEps);

        // khaali mesh -> wahi point wapas
        NavMesh empty;
        NOVA_CHECK_NEAR(empty.closestPoint(Vec2(2.0f, 3.0f)).x, 2.0f, kEps);
    }

    // ============================================================
    //  5. ek hi polygon me path
    // ============================================================
    {
        NavMesh mesh;
        mesh.addPolygon(quad(0.0f, 0.0f, 10.0f, 10.0f));
        mesh.build();

        const std::vector<Vec2> path = mesh.findPath(Vec2(1.0f, 1.0f), Vec2(9.0f, 9.0f));
        NOVA_CHECK_EQ(static_cast<long long>(path.size()), 2);
        NOVA_CHECK_NEAR(path.front().x, 1.0f, kEps);
        NOVA_CHECK_NEAR(path.front().y, 1.0f, kEps);
        NOVA_CHECK_NEAR(path.back().x, 9.0f, kEps);
        NOVA_CHECK_NEAR(path.back().y, 9.0f, kEps);
        NOVA_CHECK_NEAR(pathLength(path), 11.3137f, 1e-2f);

        // start == goal -> ek hi point
        const std::vector<Vec2> same = mesh.findPath(Vec2(5.0f, 5.0f), Vec2(5.0f, 5.0f));
        NOVA_CHECK_EQ(static_cast<long long>(same.size()), 1);
    }

    // ============================================================
    //  6. alag polygons me start/goal + funnel seedha karta hai
    // ============================================================
    {
        NavMesh mesh;
        for (int i = 0; i < 4; ++i) { addQuad(mesh, i, 0); }      // ek seedhi row
        mesh.build();
        NOVA_CHECK_EQ(mesh.polygonCount(), 4);
        NOVA_CHECK_EQ(mesh.neighborCount(1), 2);

        const Vec2 start(0.1f, 0.2f);
        const Vec2 goal(3.9f, 0.8f);
        const std::vector<Vec2> path = mesh.findPath(start, goal);
        NOVA_CHECK_TRUE(path.size() >= 2);
        NOVA_CHECK_NEAR(path.front().x, 0.1f, kEps);
        NOVA_CHECK_NEAR(path.back().x, 3.9f, kEps);

        // khuli jagah me funnel ne path seedha kar diya — sirf 2 point
        NOVA_CHECK_EQ(static_cast<long long>(path.size()), 2);
        const float straight = start.distance(goal);
        NOVA_CHECK_NEAR(pathLength(path), straight, 1e-2f);
        NOVA_CHECK_TRUE(pathLength(path) <= straight + 1e-3f);
        NOVA_CHECK_TRUE(pathInsideMesh(mesh, path));

        // funnel ke bina: har portal ke midpoint se hote hue (lamba raasta)
        const std::vector<Vec2> midpoints = {Vec2(1.0f, 0.5f), Vec2(2.0f, 0.5f),
                                            Vec2(3.0f, 0.5f)};
        float midpointLength = start.distance(midpoints.front());
        for (std::size_t i = 0; i + 1 < midpoints.size(); ++i) {
            midpointLength += midpoints[i].distance(midpoints[i + 1]);
        }
        midpointLength += midpoints.back().distance(goal);
        NOVA_CHECK_TRUE(pathLength(path) < midpointLength);     // funnel ne chhota kiya
        NOVA_CHECK_NEAR(midpointLength, 3.898f, 5e-2f);
    }

    // ============================================================
    //  7. L-shape corridor — path mod se nikalta hai
    // ============================================================
    {
        NavMesh mesh;
        for (int i = 0; i < 4; ++i) { addQuad(mesh, i, 0); }      // neeche wali row
        for (int j = 1; j < 4; ++j) { addQuad(mesh, 3, j); }      // daaye taraf upar
        mesh.build();
        NOVA_CHECK_EQ(mesh.polygonCount(), 7);

        const Vec2 start(0.5f, 0.5f);
        const Vec2 goal(3.5f, 3.5f);
        const std::vector<Vec2> path = mesh.findPath(start, goal);
        NOVA_CHECK_TRUE(path.size() >= 3);
        NOVA_CHECK_NEAR(path.front().x, 0.5f, kEps);
        NOVA_CHECK_NEAR(path.back().y, 3.5f, kEps);
        NOVA_CHECK_TRUE(pathInsideMesh(mesh, path));

        // funnel ka mod mesh ke andar wale kone par aata hai, bahar nahi
        NOVA_CHECK_EQ(static_cast<long long>(path.size()), 3);
        NOVA_CHECK_NEAR(path[1].x, 3.0f, kEps);
        NOVA_CHECK_NEAR(path[1].y, 1.0f, kEps);

        // centroid wala (bina funnel) raasta 6 hops = 6.0 lamba hota,
        // funnel ne use 5.1 par kaat diya
        const float funnelLength = pathLength(path);
        NOVA_CHECK_NEAR(funnelLength, 5.099f, 2e-2f);
        NOVA_CHECK_TRUE(funnelLength < 6.0f);
        NOVA_CHECK_TRUE(funnelLength >= start.distance(goal) - 1e-3f);

        // ulta bhi wahi (symmetry)
        const std::vector<Vec2> back = mesh.findPath(goal, start);
        NOVA_CHECK_TRUE(back.size() >= 3);
        NOVA_CHECK_NEAR(pathLength(back), funnelLength, 1e-2f);
    }

    // ============================================================
    //  8. beech me hole (obstacle) — path uske bahar se jaata hai
    // ============================================================
    {
        NavMesh mesh;
        for (int y = 0; y < 3; ++y) {
            for (int x = 0; x < 3; ++x) {
                if (x == 1 && y == 1) { continue; }        // beech wala tile hole
                addQuad(mesh, x, y);
            }
        }
        mesh.build();
        NOVA_CHECK_EQ(mesh.polygonCount(), 8);
        NOVA_CHECK_EQ(mesh.neighborCount(0), 2);          // kona tile ke do padosi

        // hole ke andar ka point kisi polygon me nahi
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(1.5f, 1.5f)), -1);
        NOVA_CHECK_FALSE(mesh.contains(Vec2(1.5f, 1.5f)));
        const Vec2 near = mesh.closestPoint(Vec2(1.5f, 1.5f));
        NOVA_CHECK_NEAR(near.distance(Vec2(1.5f, 1.5f)), 0.5f, kEps);

        const Vec2 start(0.5f, 1.5f);
        const Vec2 goal(2.5f, 1.5f);
        const std::vector<Vec2> path = mesh.findPath(start, goal);
        NOVA_CHECK_TRUE(path.size() >= 3);
        NOVA_CHECK_TRUE(pathInsideMesh(mesh, path));
        // seedha 2.0 hota, hole ke kaaran lamba
        NOVA_CHECK_TRUE(pathLength(path) > 2.0f);
        // har mod ke baad bhi mesh ke andar
        for (const Vec2& point : path) { NOVA_CHECK_TRUE(mesh.contains(point)); }
        // koi bhi point hole ke andar nahi
        for (const Vec2& point : path) { NOVA_CHECK_TRUE(mesh.findPolygon(point) != -1); }
    }

    // ============================================================
    //  9. raasta nahi hai (disconnected mesh)
    // ============================================================
    {
        NavMesh mesh;
        addQuad(mesh, 0, 0);
        addQuad(mesh, 5, 5);          // koi shared edge nahi
        mesh.build();
        NOVA_CHECK_EQ(mesh.polygonCount(), 2);
        NOVA_CHECK_EQ(mesh.neighborCount(0), 0);
        NOVA_CHECK_EQ(mesh.neighborCount(1), 0);

        const std::vector<Vec2> path = mesh.findPath(Vec2(0.5f, 0.5f), Vec2(5.5f, 5.5f));
        NOVA_CHECK_TRUE(path.empty());

        // dono ek hi polygon me ho to phir bhi milta hai
        const std::vector<Vec2> inside = mesh.findPath(Vec2(0.2f, 0.2f), Vec2(0.8f, 0.8f));
        NOVA_CHECK_EQ(static_cast<long long>(inside.size()), 2);

        // start ya goal mesh ke bahar -> khaali
        NOVA_CHECK_TRUE(mesh.findPath(Vec2(-3.0f, -3.0f), Vec2(0.5f, 0.5f)).empty());
        NOVA_CHECK_TRUE(mesh.findPath(Vec2(0.5f, 0.5f), Vec2(9.0f, 9.0f)).empty());
        NOVA_CHECK_TRUE(mesh.findPath(Vec2(-1.0f, -1.0f), Vec2(9.0f, 9.0f)).empty());
        NOVA_CHECK_TRUE(NavMesh().findPath(Vec2(0.5f, 0.5f), Vec2(0.6f, 0.6f)).empty());
    }

    // ============================================================
    //  10. triangles (polygon sirf quad nahi hota)
    // ============================================================
    {
        NavMesh mesh;
        // ek 2x2 square, do triangles me kata hua
        mesh.addPolygon({Vec2(0.0f, 0.0f), Vec2(2.0f, 0.0f), Vec2(2.0f, 2.0f)});   // neeche-daaye
        mesh.addPolygon({Vec2(0.0f, 0.0f), Vec2(2.0f, 2.0f), Vec2(0.0f, 2.0f)});   // upar-baaye
        mesh.build();
        NOVA_CHECK_EQ(mesh.polygonCount(), 2);
        NOVA_CHECK_EQ(mesh.neighborCount(0), 1);
        NOVA_CHECK_EQ(mesh.neighborCount(1), 1);
        NOVA_CHECK_EQ(static_cast<long long>(mesh.edgeCount()), 6);

        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(1.7f, 0.3f)), 0);
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(0.3f, 1.7f)), 1);
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(1.9f, 1.1f)), 0);       // hypotenuse ke neeche
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(1.1f, 1.9f)), 1);       // hypotenuse ke upar
        NOVA_CHECK_EQ(mesh.findPolygon(Vec2(2.5f, 2.5f)), -1);      // square ke bahar

        const std::vector<Vec2> path = mesh.findPath(Vec2(1.8f, 0.2f), Vec2(0.2f, 1.8f));
        NOVA_CHECK_TRUE(path.size() >= 2);
        NOVA_CHECK_NEAR(path.front().x, 1.8f, kEps);
        NOVA_CHECK_NEAR(path.back().y, 1.8f, kEps);
        NOVA_CHECK_TRUE(pathInsideMesh(mesh, path));
        NOVA_CHECK_TRUE(pathLength(path) >= path.front().distance(path.back()) - 1e-3f);
    }

    // ============================================================
    //  11. fromTilemap — deewar ke aas-paas raasta
    // ============================================================
    {
        const Tilemap map = Tilemap::fromRows({
            ".....",
            "..#..",
            ".....",
        });
        NOVA_CHECK_EQ(map.width(), 5);
        NOVA_CHECK_EQ(map.height(), 3);

        const NavMesh mesh = NavMesh::fromTilemap(map);
        NOVA_CHECK_TRUE(mesh.isBuilt());
        NOVA_CHECK_EQ(mesh.polygonCount(), 14);              // 15 - 1 solid
        NOVA_CHECK_EQ(static_cast<long long>(mesh.polygon(0).size()), 4);

        // solid tile ke centre par koi polygon nahi
        NOVA_CHECK_EQ(mesh.findPolygon(map.tileToWorld(2, 1)), -1);
        // khula tile centre polygon ke andar
        NOVA_CHECK_TRUE(mesh.findPolygon(map.tileToWorld(0, 1)) >= 0);
        NOVA_CHECK_TRUE(mesh.contains(map.tileToWorld(4, 0)));

        // deewar ke aas-paas: seedha raasta block hai
        const Vec2 start = map.tileToWorld(0, 1);
        const Vec2 goal = map.tileToWorld(4, 1);
        const std::vector<Vec2> path = mesh.findPath(start, goal);
        NOVA_CHECK_TRUE(path.size() >= 3);
        NOVA_CHECK_NEAR(path.front().x, start.x, kEps);
        NOVA_CHECK_NEAR(path.back().x, goal.x, kEps);
        NOVA_CHECK_TRUE(pathInsideMesh(mesh, path));

        const float straight = start.distance(goal);         // 4 * 32 = 128
        NOVA_CHECK_NEAR(straight, 128.0f, kEps);
        NOVA_CHECK_TRUE(pathLength(path) > straight);        // ghoomna padta hai
        NOVA_CHECK_TRUE(pathLength(path) < 2.0f * straight); // par bakwaas lamba nahi

        // upar wale raste se (y = 0) bhi path milta hai
        const std::vector<Vec2> top = mesh.findPath(map.tileToWorld(0, 0),
                                                    map.tileToWorld(4, 0));
        NOVA_CHECK_EQ(static_cast<long long>(top.size()), 2);   // seedha, koi deewar nahi
        NOVA_CHECK_NEAR(pathLength(top), 128.0f, 1e-2f);

        // kone ka tile centre mesh ke andar
        NOVA_CHECK_TRUE(mesh.contains(map.tileToWorld(0, 0)));
        NOVA_CHECK_TRUE(mesh.contains(map.tileToWorld(4, 2)));
    }

    // ============================================================
    //  12. fromTilemap — khaali map / poora solid map
    // ============================================================
    {
        const Tilemap solid = Tilemap::fromRows({
            "###",
            "###",
        });
        const NavMesh mesh = NavMesh::fromTilemap(solid);
        NOVA_CHECK_EQ(mesh.polygonCount(), 0);
        NOVA_CHECK_TRUE(mesh.isBuilt());
        NOVA_CHECK_TRUE(mesh.findPath(Vec2(0.0f, 0.0f), Vec2(16.0f, 16.0f)).empty());

        const Tilemap open = Tilemap::fromRows({
            "..",
            "..",
        });
        const NavMesh openMesh = NavMesh::fromTilemap(open);
        NOVA_CHECK_EQ(openMesh.polygonCount(), 4);
        NOVA_CHECK_EQ(openMesh.neighborCount(0), 2);
        const std::vector<Vec2> diagonal = openMesh.findPath(Vec2(0.0f, 0.0f),
                                                             Vec2(64.0f, 64.0f));
        NOVA_CHECK_TRUE(diagonal.size() >= 2);
        NOVA_CHECK_TRUE(pathInsideMesh(openMesh, diagonal));
    }

    // ============================================================
    //  13. fromTilemap — layer wala version
    // ============================================================
    {
        Tilemap map(3, 1);
        // ground layer me sab kuch (gid 1), objects layer me sirf (0,0)
        for (int x = 0; x < 3; ++x) { map.setTile(Tilemap::kGroundLayer, x, 0, 1); }
        map.setTile(Tilemap::kObjectsLayer, 0, 0, 5);

        const NavMesh all = NavMesh::fromTilemap(map);
        NOVA_CHECK_EQ(all.polygonCount(), 3);

        const NavMesh onlyObjects = NavMesh::fromTilemap(map, "objects");
        NOVA_CHECK_EQ(onlyObjects.polygonCount(), 1);
        NOVA_CHECK_TRUE(onlyObjects.contains(map.tileToWorld(0, 0)));
        NOVA_CHECK_FALSE(onlyObjects.contains(map.tileToWorld(2, 0)));

        // na mili layer -> poora map (jaise bina layer wala)
        const NavMesh fallback = NavMesh::fromTilemap(map, "nahi-hai");
        NOVA_CHECK_EQ(fallback.polygonCount(), 3);
        const NavMesh emptyName = NavMesh::fromTilemap(map, "");
        NOVA_CHECK_EQ(emptyName.polygonCount(), 3);

        // solid tile layer wale me bhi nahi aata
        map.setSolid(0, 0, true);
        const NavMesh withSolid = NavMesh::fromTilemap(map, "objects");
        NOVA_CHECK_EQ(withSolid.polygonCount(), 0);
    }

    // ============================================================
    //  14. bade mesh par path — sab kuch mesh ke andar rehta hai
    // ============================================================
    {
        NavMesh mesh;
        for (int y = 0; y < 6; ++y) {
            for (int x = 0; x < 6; ++x) {
                if (x == 2 && y >= 1 && y <= 4) { continue; }    // lambi deewar
                if (x == 4 && y >= 2 && y <= 5) { continue; }    // doosri deewar
                addQuad(mesh, x, y);
            }
        }
        mesh.build();
        NOVA_CHECK_EQ(mesh.polygonCount(), 36 - 4 - 4);

        const Vec2 start(0.5f, 0.5f);
        const Vec2 goal(5.5f, 5.5f);
        const std::vector<Vec2> path = mesh.findPath(start, goal);
        NOVA_CHECK_TRUE(path.size() >= 3);
        NOVA_CHECK_TRUE(pathInsideMesh(mesh, path));
        NOVA_CHECK_NEAR(path.front().x, 0.5f, kEps);
        NOVA_CHECK_NEAR(path.back().y, 5.5f, kEps);
        NOVA_CHECK_TRUE(pathLength(path) >= start.distance(goal) - 1e-2f);
        NOVA_CHECK_TRUE(pathLength(path) < 40.0f);

        // mesh ke bahar wale points ke liye khaali
        NOVA_CHECK_TRUE(mesh.findPath(Vec2(-1.0f, 0.5f), goal).empty());
        NOVA_CHECK_TRUE(mesh.findPath(start, Vec2(9.0f, 9.0f)).empty());

        // closestPoint se bahar ke point ko andar laa sakte ho
        const Vec2 snapped = mesh.closestPoint(Vec2(-2.0f, 0.5f));
        NOVA_CHECK_NEAR(snapped.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(snapped.y, 0.5f, kEps);
        NOVA_CHECK_TRUE(mesh.contains(snapped));
        const std::vector<Vec2> snappedPath = mesh.findPath(snapped, goal);
        NOVA_CHECK_TRUE(snappedPath.size() >= 3);
    }
}

NOVA_TEST_END()
