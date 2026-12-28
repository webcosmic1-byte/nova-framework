// ============================================================
//  nova::Game tilemap self-check — layers, solid, coords, NavGrid, TMX
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <string>
#include <vector>

using namespace nova;

namespace {

// do layer + ek objectgroup wala chhota TMX
const char* kCsvTmx = R"(<?xml version="1.0" encoding="UTF-8"?>
<map version="1.10" orientation="orthogonal" renderorder="right-down" width="3" height="2" tilewidth="16" tileheight="16">
 <layer id="1" name="ground" width="3" height="2">
  <data encoding="csv">
1,2,3,
4,5,6
  </data>
 </layer>
 <layer id="2" name="walls" width="3" height="2">
  <data encoding="csv">
0,0,0,
0,1,0
  </data>
 </layer>
 <objectgroup id="3" name="collision">
  <object id="1" name="rock" x="0" y="0" width="16" height="16"/>
 </objectgroup>
</map>)";

} // namespace

NOVA_TEST_MAIN("nova::Game tilemap")

    // ---- default map: khali ----
    {
        Tilemap map;
        NOVA_CHECK_EQ(map.width(), 0);
        NOVA_CHECK_EQ(map.height(), 0);
        NOVA_CHECK_NEAR(map.tileSize(), 32.0f, 1e-4f);
        NOVA_CHECK_EQ(map.layerCount(), 3);
        NOVA_CHECK_FALSE(map.inBounds(0, 0));
        NOVA_CHECK_EQ(map.getTile(Tilemap::kGroundLayer, 0, 0), 0);
        NOVA_CHECK_FALSE(map.isSolid(0, 0));
        NOVA_CHECK_EQ(map.solidCount(), 0);
        NOVA_CHECK_TRUE(map.toNavGrid().width() == 0);
        NOVA_CHECK_TRUE(map.lastError().empty());
    }

    // ---- constructor + bounds ----
    {
        Tilemap map(4, 3, 16.0f);
        NOVA_CHECK_EQ(map.width(), 4);
        NOVA_CHECK_EQ(map.height(), 3);
        NOVA_CHECK_NEAR(map.tileSize(), 16.0f, 1e-4f);
        NOVA_CHECK_TRUE(map.inBounds(0, 0));
        NOVA_CHECK_TRUE(map.inBounds(3, 2));
        NOVA_CHECK_FALSE(map.inBounds(4, 0));
        NOVA_CHECK_FALSE(map.inBounds(0, 3));
        NOVA_CHECK_FALSE(map.inBounds(-1, 0));
        NOVA_CHECK_FALSE(map.inBounds(0, -1));

        // negative size -> khali map
        Tilemap bad(-3, -2, 16.0f);
        NOVA_CHECK_EQ(bad.width(), 0);
        NOVA_CHECK_EQ(bad.height(), 0);
        NOVA_CHECK_FALSE(bad.inBounds(0, 0));

        // galat tileSize ignore
        Tilemap zeroSize(2, 2, 0.0f);
        NOVA_CHECK_NEAR(zeroSize.tileSize(), 32.0f, 1e-4f);
    }

    // ---- layers: default teen ----
    {
        Tilemap map(2, 2);
        NOVA_CHECK_EQ(map.layerCount(), 3);
        NOVA_CHECK_STR_EQ(map.layerName(Tilemap::kGroundLayer), "ground");
        NOVA_CHECK_STR_EQ(map.layerName(Tilemap::kObjectsLayer), "objects");
        NOVA_CHECK_STR_EQ(map.layerName(Tilemap::kCollisionLayer), "collision");
        NOVA_CHECK_EQ(map.layerIndex("ground"), 0);
        NOVA_CHECK_EQ(map.layerIndex("objects"), 1);
        NOVA_CHECK_EQ(map.layerIndex("collision"), 2);
        NOVA_CHECK_EQ(map.layerIndex("nope"), -1);
        NOVA_CHECK_TRUE(map.hasLayer("ground"));
        NOVA_CHECK_FALSE(map.hasLayer("decor"));

        const std::vector<std::string> names = map.layerNames();
        NOVA_CHECK_EQ(names.size(), 3);
        NOVA_CHECK_STR_EQ(names[0], "ground");
        NOVA_CHECK_STR_EQ(names[2], "collision");

        // galat layer index
        NOVA_CHECK_STR_EQ(map.layerName(-1), "");
        NOVA_CHECK_STR_EQ(map.layerName(99), "");
        NOVA_CHECK_TRUE(map.layerTiles(99).empty());
        NOVA_CHECK_EQ(map.layerTiles(0).size(), 4);
    }

    // ---- setTile / getTile / erase ----
    {
        Tilemap map(4, 3);
        map.setTile(Tilemap::kGroundLayer, 1, 1, 7);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kGroundLayer, 1, 1), 7);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kGroundLayer, 0, 0), 0);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kObjectsLayer, 1, 1), 0);    // dusri layer khali

        map.setTile("objects", 2, 2, 3);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kObjectsLayer, 2, 2), 3);
        NOVA_CHECK_EQ(map.getTile("objects", 2, 2), 3);
        NOVA_CHECK_EQ(map.getTile("ground", 2, 2), 0);
        NOVA_CHECK_EQ(map.getTile("nope", 2, 2), 0);

        // out of bounds -> ignore / 0
        map.setTile(0, 99, 0, 5);
        map.setTile(0, -1, -1, 5);
        NOVA_CHECK_EQ(map.getTile(0, 99, 0), 0);
        NOVA_CHECK_EQ(map.getTile(0, -1, -1), 0);
        NOVA_CHECK_EQ(map.getTile(0, 3, 2), 0);
        map.setTile(0, 1, 1, 9);          // update
        NOVA_CHECK_EQ(map.getTile(0, 1, 1), 9);
        map.setTile(99, 0, 0, 5);         // galat layer -> ignore
        NOVA_CHECK_EQ(map.getTile(99, 0, 0), 0);

        map.eraseTile(0, 1, 1);
        NOVA_CHECK_EQ(map.getTile(0, 1, 1), 0);

        map.clearLayer(Tilemap::kObjectsLayer);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kObjectsLayer, 2, 2), 0);
    }

    // ---- addLayer ----
    {
        Tilemap map(3, 3);
        NOVA_CHECK_EQ(map.addLayer("decor"), 3);
        NOVA_CHECK_EQ(map.layerCount(), 4);
        NOVA_CHECK_TRUE(map.hasLayer("decor"));
        NOVA_CHECK_EQ(map.layerIndex("decor"), 3);

        // wahi naam dobara -> wahi index, koi nayi layer nahi
        NOVA_CHECK_EQ(map.addLayer("decor"), 3);
        NOVA_CHECK_EQ(map.layerCount(), 4);

        // default gid
        const int fog = map.addLayer("fog", 9);
        NOVA_CHECK_EQ(fog, 4);
        NOVA_CHECK_EQ(map.getTile(fog, 0, 0), 9);
        NOVA_CHECK_EQ(map.getTile(fog, 2, 2), 9);

        // khaali naam -> "layer<N>"
        const int unnamed = map.addLayer("");
        NOVA_CHECK_EQ(unnamed, 5);
        NOVA_CHECK_STR_EQ(map.layerName(unnamed), "layer5");
        NOVA_CHECK_EQ(map.layerCount(), 6);
    }

    // ---- clear() sab kuch ----
    {
        Tilemap map(3, 2);
        map.setTile(0, 1, 1, 5);
        map.setSolid(0, 0, true);
        NOVA_CHECK_EQ(map.solidCount(), 1);
        map.clear();
        NOVA_CHECK_EQ(map.getTile(0, 1, 1), 0);
        NOVA_CHECK_FALSE(map.isSolid(0, 0));
        NOVA_CHECK_EQ(map.solidCount(), 0);
        NOVA_CHECK_EQ(map.layerCount(), 3);       // layers rehti hain
    }

    // ---- fromRows ----
    {
        const Tilemap map = Tilemap::fromRows({
            ".....",
            "..#..",
            ".....",
        });
        NOVA_CHECK_EQ(map.width(), 5);
        NOVA_CHECK_EQ(map.height(), 3);
        NOVA_CHECK_NEAR(map.tileSize(), 32.0f, 1e-4f);
        NOVA_CHECK_TRUE(map.isSolid(2, 1));
        NOVA_CHECK_FALSE(map.isSolid(0, 0));
        NOVA_CHECK_EQ(map.solidCount(), 1);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kGroundLayer, 0, 0), 1);      // khula = gid 1
        NOVA_CHECK_EQ(map.getTile(Tilemap::kGroundLayer, 2, 1), 0);      // solid = khali
        NOVA_CHECK_EQ(map.getTile(Tilemap::kCollisionLayer, 2, 1), 1);   // collision mirror

        // alag solid char + tileSize
        const Tilemap walls = Tilemap::fromRows({"..X", "X.."}, 'X', 8.0f);
        NOVA_CHECK_EQ(walls.width(), 3);
        NOVA_CHECK_EQ(walls.height(), 2);
        NOVA_CHECK_NEAR(walls.tileSize(), 8.0f, 1e-4f);
        NOVA_CHECK_TRUE(walls.isSolid(2, 0));
        NOVA_CHECK_TRUE(walls.isSolid(0, 1));
        NOVA_CHECK_FALSE(walls.isSolid(1, 0));
        NOVA_CHECK_EQ(walls.solidCount(), 2);

        // jagged rows -> sabse lambi width
        const Tilemap jagged = Tilemap::fromRows({"...", "....."});
        NOVA_CHECK_EQ(jagged.width(), 5);
        NOVA_CHECK_EQ(jagged.height(), 2);
        NOVA_CHECK_FALSE(jagged.isSolid(4, 0));

        // khaali rows -> khali map
        const Tilemap empty = Tilemap::fromRows({});
        NOVA_CHECK_EQ(empty.width(), 0);
        NOVA_CHECK_EQ(empty.height(), 0);
        NOVA_CHECK_EQ(empty.layerCount(), 3);
    }

    // ---- solid ----
    {
        Tilemap map(3, 3);
        map.setSolid(1, 1, true);
        NOVA_CHECK_TRUE(map.isSolid(1, 1));
        NOVA_CHECK_EQ(map.solidCount(), 1);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kCollisionLayer, 1, 1), 1);
        map.setSolid(1, 1, false);
        NOVA_CHECK_FALSE(map.isSolid(1, 1));
        NOVA_CHECK_EQ(map.solidCount(), 0);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kCollisionLayer, 1, 1), 0);

        // out of bounds
        map.setSolid(10, 10, true);
        map.setSolid(-1, 0, true);
        NOVA_CHECK_EQ(map.solidCount(), 0);
        NOVA_CHECK_FALSE(map.isSolid(10, 10));
        NOVA_CHECK_FALSE(map.isSolid(-1, 0));
    }

    // ---- coordinates ----
    {
        Tilemap map(4, 4, 16.0f);
        const Vec2 c00 = map.tileToWorld(0, 0);
        NOVA_CHECK_NEAR(c00.x, 8.0f, 1e-4f);
        NOVA_CHECK_NEAR(c00.y, 8.0f, 1e-4f);
        const Vec2 c21 = map.tileToWorld(2, 1);
        NOVA_CHECK_NEAR(c21.x, 40.0f, 1e-4f);
        NOVA_CHECK_NEAR(c21.y, 24.0f, 1e-4f);

        const GridPos t00 = map.worldToTile(Vec2(0.0f, 0.0f));
        NOVA_CHECK_EQ(t00.x, 0);
        NOVA_CHECK_EQ(t00.y, 0);
        const GridPos tEdge = map.worldToTile(Vec2(15.99f, 15.99f));
        NOVA_CHECK_EQ(tEdge.x, 0);
        NOVA_CHECK_EQ(tEdge.y, 0);
        const GridPos tNext = map.worldToTile(Vec2(16.0f, 32.0f));
        NOVA_CHECK_EQ(tNext.x, 1);
        NOVA_CHECK_EQ(tNext.y, 2);
        const GridPos tNeg = map.worldToTile(Vec2(-1.0f, -16.0f));
        NOVA_CHECK_EQ(tNeg.x, -1);
        NOVA_CHECK_EQ(tNeg.y, -1);

        // round trip: tile -> world -> tile
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                const GridPos back = map.worldToTile(map.tileToWorld(x, y));
                NOVA_CHECK_EQ(back.x, x);
                NOVA_CHECK_EQ(back.y, y);
            }
        }

        NOVA_CHECK_TRUE(map.containsWorld(Vec2(8.0f, 8.0f)));
        NOVA_CHECK_TRUE(map.containsWorld(Vec2(63.0f, 63.0f)));
        NOVA_CHECK_FALSE(map.containsWorld(Vec2(64.0f, 8.0f)));
        NOVA_CHECK_FALSE(map.containsWorld(Vec2(-8.0f, 8.0f)));
        NOVA_CHECK_FALSE(Tilemap().containsWorld(Vec2(0.0f, 0.0f)));

        // tileSize badla -> coordinates badal jaate hain
        map.setTileSize(64.0f);
        NOVA_CHECK_NEAR(map.tileSize(), 64.0f, 1e-4f);
        NOVA_CHECK_NEAR(map.tileToWorld(1, 0).x, 96.0f, 1e-4f);
        NOVA_CHECK_EQ(map.worldToTile(Vec2(96.0f, 96.0f)).x, 1);
        map.setTileSize(-10.0f);                 // ignore
        NOVA_CHECK_NEAR(map.tileSize(), 64.0f, 1e-4f);
    }

    // ---- resize ----
    {
        Tilemap map(2, 2, 8.0f);
        map.setTile(0, 1, 1, 5);
        map.setSolid(0, 0, true);

        map.resize(4, 3);
        NOVA_CHECK_EQ(map.width(), 4);
        NOVA_CHECK_EQ(map.height(), 3);
        NOVA_CHECK_EQ(map.getTile(0, 1, 1), 5);        // purana data bacha
        NOVA_CHECK_TRUE(map.isSolid(0, 0));
        NOVA_CHECK_EQ(map.getTile(0, 3, 2), 0);
        NOVA_CHECK_EQ(map.getTile(0, 1, 2), 0);
        NOVA_CHECK_EQ(map.getTile(Tilemap::kObjectsLayer, 1, 1), 0);

        map.resize(1, 1);                              // chhota
        NOVA_CHECK_EQ(map.width(), 1);
        NOVA_CHECK_EQ(map.height(), 1);
        NOVA_CHECK_TRUE(map.isSolid(0, 0));
        NOVA_CHECK_EQ(map.getTile(0, 1, 1), 0);        // bahar wala ud gaya
        NOVA_CHECK_EQ(map.layerCount(), 3);
    }

    // ---- toNavGrid + astar ----
    {
        const Tilemap map = Tilemap::fromRows({
            ".....",
            "..#..",
            ".....",
        });
        const NavGrid grid = map.toNavGrid();
        NOVA_CHECK_EQ(grid.width(), 5);
        NOVA_CHECK_EQ(grid.height(), 3);
        NOVA_CHECK_FALSE(grid.walkable(GridPos{2, 1}));
        NOVA_CHECK_TRUE(grid.walkable(GridPos{0, 0}));
        NOVA_CHECK_TRUE(grid.walkable(GridPos{4, 2}));

        const PathResult path = astar(grid, GridPos{0, 0}, GridPos{4, 2});
        NOVA_CHECK_TRUE(path.found);
        NOVA_CHECK_GT(path.path.size(), 0);
        bool touchesWall = false;
        for (const GridPos& step : path.path) {
            if (step.x == 2 && step.y == 1) { touchesWall = true; }
        }
        NOVA_CHECK_FALSE(touchesWall);
    }

    // ---- toNavGrid: wall ki deewar raasta band kar deti hai ----
    {
        const Tilemap map = Tilemap::fromRows({
            ".#.",
            ".#.",
            ".#.",
        });
        const NavGrid grid = map.toNavGrid();
        const PathResult blocked = astar(grid, GridPos{0, 0}, GridPos{2, 2});
        NOVA_CHECK_FALSE(blocked.found);
        NOVA_CHECK_EQ(map.solidCount(), 3);
    }

    // ---- TMX: csv data + objectgroup ----
    {
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(kCsvTmx));
        NOVA_CHECK_TRUE(map.lastError().empty());
        NOVA_CHECK_EQ(map.width(), 3);
        NOVA_CHECK_EQ(map.height(), 2);
        NOVA_CHECK_NEAR(map.tileSize(), 16.0f, 1e-4f);
        NOVA_CHECK_EQ(map.layerCount(), 2);
        NOVA_CHECK_STR_EQ(map.layerName(0), "ground");
        NOVA_CHECK_STR_EQ(map.layerName(1), "walls");

        NOVA_CHECK_EQ(map.getTile(0, 0, 0), 1);
        NOVA_CHECK_EQ(map.getTile(0, 1, 0), 2);
        NOVA_CHECK_EQ(map.getTile(0, 2, 0), 3);
        NOVA_CHECK_EQ(map.getTile(0, 0, 1), 4);
        NOVA_CHECK_EQ(map.getTile(0, 2, 1), 6);
        NOVA_CHECK_EQ(map.getTile("walls", 1, 1), 1);
        NOVA_CHECK_EQ(map.getTile("walls", 0, 0), 0);

        // objectgroup ka object -> solid tile (0,0)
        NOVA_CHECK_TRUE(map.isSolid(0, 0));
        NOVA_CHECK_EQ(map.solidCount(), 1);
        NOVA_CHECK_FALSE(map.isSolid(1, 0));
        NOVA_CHECK_FALSE(map.isSolid(1, 1));
    }

    // ---- TMX: plain <tile gid> children ----
    {
        const std::string xml = R"(<map width="2" height="2" tilewidth="8" tileheight="8">
  <layer name="ground">
    <data>
      <tile gid="1"/><tile gid="2"/>
      <tile gid="0"/><tile gid="3"/>
    </data>
  </layer>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));
        NOVA_CHECK_EQ(map.width(), 2);
        NOVA_CHECK_EQ(map.height(), 2);
        NOVA_CHECK_NEAR(map.tileSize(), 8.0f, 1e-4f);
        NOVA_CHECK_EQ(map.layerCount(), 1);
        NOVA_CHECK_STR_EQ(map.layerName(0), "ground");
        NOVA_CHECK_EQ(map.getTile(0, 0, 0), 1);
        NOVA_CHECK_EQ(map.getTile(0, 1, 0), 2);
        NOVA_CHECK_EQ(map.getTile(0, 0, 1), 0);
        NOVA_CHECK_EQ(map.getTile(0, 1, 1), 3);
        NOVA_CHECK_EQ(map.solidCount(), 0);
    }

    // ---- TMX: "collides" property ----
    {
        const std::string xml = R"(<map width="2" height="2" tilewidth="8" tileheight="8">
  <layer name="ground">
    <properties>
      <property name="collides" value="true"/>
    </properties>
    <data encoding="csv">1,0,0,2</data>
  </layer>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));
        NOVA_CHECK_TRUE(map.isSolid(0, 0));
        NOVA_CHECK_FALSE(map.isSolid(1, 0));
        NOVA_CHECK_FALSE(map.isSolid(0, 1));
        NOVA_CHECK_TRUE(map.isSolid(1, 1));
        NOVA_CHECK_EQ(map.solidCount(), 2);

        // collides false -> kuch solid nahi
        const std::string open = R"(<map width="2" height="2" tilewidth="8" tileheight="8">
  <layer name="ground">
    <properties><property name="collides" value="false"/></properties>
    <data encoding="csv">1,1,1,1</data>
  </layer>
</map>)";
        Tilemap flat;
        NOVA_CHECK_TRUE(flat.loadTmx(open));
        NOVA_CHECK_EQ(flat.solidCount(), 0);
    }

    // ---- TMX: gid ke flip flags mask ho jaate hain ----
    {
        const std::string xml = R"(<map width="2" height="1" tilewidth="8" tileheight="8">
  <layer name="ground">
    <data encoding="csv">2147483649,2147483648</data>
  </layer>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));
        NOVA_CHECK_EQ(map.getTile(0, 0, 0), 1);       // 0x80000001 -> 1
        NOVA_CHECK_EQ(map.getTile(0, 1, 0), 0);       // 0x80000000 -> 0
    }

    // ---- TMX: layer ki apni width ----
    {
        const std::string xml = R"(<map width="4" height="2" tilewidth="8" tileheight="8">
  <layer name="ground" width="2" height="2">
    <data encoding="csv">1,2,3,4</data>
  </layer>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));
        NOVA_CHECK_EQ(map.width(), 4);
        NOVA_CHECK_EQ(map.getTile(0, 0, 0), 1);
        NOVA_CHECK_EQ(map.getTile(0, 1, 0), 2);
        NOVA_CHECK_EQ(map.getTile(0, 0, 1), 3);
        NOVA_CHECK_EQ(map.getTile(0, 1, 1), 4);
        NOVA_CHECK_EQ(map.getTile(0, 3, 0), 0);
    }

    // ---- TMX: duplicate layer naam ----
    {
        const std::string xml = R"(<map width="1" height="1" tilewidth="8" tileheight="8">
  <layer name="ground"><data encoding="csv">1</data></layer>
  <layer name="ground"><data encoding="csv">2</data></layer>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));
        NOVA_CHECK_EQ(map.layerCount(), 2);
        NOVA_CHECK_STR_EQ(map.layerName(0), "ground");
        NOVA_CHECK_STR_EQ(map.layerName(1), "ground_1");
        NOVA_CHECK_EQ(map.getTile(0, 0, 0), 1);
        NOVA_CHECK_EQ(map.getTile(1, 0, 0), 2);
    }

    // ---- TMX: objectgroup ke rectangles ----
    {
        const std::string xml = R"(<map width="4" height="4" tilewidth="16" tileheight="16">
  <layer name="ground"><data encoding="csv">0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0</data></layer>
  <objectgroup name="collision">
    <object x="16" y="32" width="32" height="16"/>
  </objectgroup>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));
        // x 16..48 -> tile 1,2 ; y 32..48 -> tile 2
        NOVA_CHECK_TRUE(map.isSolid(1, 2));
        NOVA_CHECK_TRUE(map.isSolid(2, 2));
        NOVA_CHECK_FALSE(map.isSolid(0, 2));
        NOVA_CHECK_FALSE(map.isSolid(3, 2));
        NOVA_CHECK_FALSE(map.isSolid(1, 1));
        NOVA_CHECK_EQ(map.solidCount(), 2);

        // point object (width/height 0) -> ek hi tile
        const std::string pointXml = R"(<map width="2" height="2" tilewidth="16" tileheight="16">
  <layer name="ground"><data encoding="csv">1,0,0,0</data></layer>
  <objectgroup><object x="0" y="0"/></objectgroup>
</map>)";
        Tilemap point;
        NOVA_CHECK_TRUE(point.loadTmx(pointXml));
        NOVA_CHECK_TRUE(point.isSolid(0, 0));
        NOVA_CHECK_EQ(point.solidCount(), 1);

        // map ke bahar wala object clip ho jaata hai
        const std::string outsideXml = R"(<map width="2" height="2" tilewidth="16" tileheight="16">
  <layer name="ground"><data encoding="csv">1,0,0,0</data></layer>
  <objectgroup><object x="-160" y="-160" width="400" height="400"/></objectgroup>
</map>)";
        Tilemap outside;
        NOVA_CHECK_TRUE(outside.loadTmx(outsideXml));
        NOVA_CHECK_EQ(outside.solidCount(), 4);
    }

    // ---- TMX: fail cases ----
    {
        Tilemap map;

        // galat XML
        NOVA_CHECK_FALSE(map.loadTmx("<map width='2' height='2'><layer>"));
        NOVA_CHECK_FALSE(map.lastError().empty());

        // root <map> nahi hai
        NOVA_CHECK_FALSE(map.loadTmx("<tileset name='x'/>"));
        NOVA_CHECK_TRUE(map.lastError().find("map") != std::string::npos);

        // width/height missing
        NOVA_CHECK_FALSE(map.loadTmx("<map height='2' tilewidth='8' tileheight='8'/>"));
        NOVA_CHECK_FALSE(map.lastError().empty());

        // galat size
        NOVA_CHECK_FALSE(map.loadTmx("<map width='0' height='2' tilewidth='8' tileheight='8'/>"));
        NOVA_CHECK_FALSE(map.loadTmx("<map width='2' height='2' tilewidth='0' tileheight='8'/>"));
        NOVA_CHECK_FALSE(map.lastError().empty());

        // koi layer nahi
        NOVA_CHECK_FALSE(map.loadTmx("<map width='2' height='2' tilewidth='8' tileheight='8'/>"));
        NOVA_CHECK_FALSE(map.lastError().empty());

        // <data> hi nahi
        NOVA_CHECK_FALSE(map.loadTmx(
                "<map width='2' height='2' tilewidth='8' tileheight='8'><layer name='g'/></map>"));
        NOVA_CHECK_FALSE(map.lastError().empty());

        // base64 support nahi hai
        NOVA_CHECK_FALSE(map.loadTmx(
                "<map width='2' height='1' tilewidth='8' tileheight='8'>"
                "<layer name='g'><data encoding='base64'>AQID</data></layer></map>"));
        NOVA_CHECK_TRUE(map.lastError().find("base64") != std::string::npos);

        // csv me galat number
        NOVA_CHECK_FALSE(map.loadTmx(
                "<map width='2' height='1' tilewidth='8' tileheight='8'>"
                "<layer name='g'><data encoding='csv'>1,abc</data></layer></map>"));
        NOVA_CHECK_FALSE(map.lastError().empty());

        // khaali data
        NOVA_CHECK_FALSE(map.loadTmx(
                "<map width='2' height='1' tilewidth='8' tileheight='8'>"
                "<layer name='g'><data></data></layer></map>"));
        NOVA_CHECK_FALSE(map.lastError().empty());
    }

    // ---- fail hone par purana map waisa hi rehta hai ----
    {
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(kCsvTmx));
        NOVA_CHECK_EQ(map.width(), 3);
        NOVA_CHECK_EQ(map.layerCount(), 2);

        NOVA_CHECK_FALSE(map.loadTmx("<map width='2' height='2'/>"));
        NOVA_CHECK_FALSE(map.lastError().empty());
        NOVA_CHECK_EQ(map.width(), 3);              // purana map bacha
        NOVA_CHECK_EQ(map.height(), 2);
        NOVA_CHECK_EQ(map.layerCount(), 2);
        NOVA_CHECK_EQ(map.getTile(0, 2, 1), 6);

        // naya sahi TMX -> lastError saaf ho jaata hai
        const std::string small = R"(<map width="1" height="1" tilewidth="4" tileheight="4">
  <layer name="ground"><data encoding="csv">7</data></layer>
</map>)";
        NOVA_CHECK_TRUE(map.loadTmx(small));
        NOVA_CHECK_TRUE(map.lastError().empty());
        NOVA_CHECK_EQ(map.width(), 1);
        NOVA_CHECK_EQ(map.getTile(0, 0, 0), 7);
        NOVA_CHECK_EQ(map.layerCount(), 1);
    }

    // ---- TMX -> NavGrid -> path ----
    {
        const std::string xml = R"(<map width="4" height="2" tilewidth="16" tileheight="16">
  <layer name="ground"><data encoding="csv">1,1,1,1,1,1,1,1</data></layer>
  <objectgroup name="collision">
    <object x="16" y="0" width="16" height="32"/>
  </objectgroup>
</map>)";
        Tilemap map;
        NOVA_CHECK_TRUE(map.loadTmx(xml));
        const NavGrid grid = map.toNavGrid();
        NOVA_CHECK_EQ(grid.width(), 4);
        NOVA_CHECK_EQ(grid.height(), 2);
        NOVA_CHECK_FALSE(grid.walkable(GridPos{1, 0}));
        NOVA_CHECK_FALSE(grid.walkable(GridPos{1, 1}));
        NOVA_CHECK_TRUE(grid.walkable(GridPos{0, 0}));
        NOVA_CHECK_FALSE(astar(grid, GridPos{0, 0}, GridPos{3, 1}).found);
    }

NOVA_TEST_END()
