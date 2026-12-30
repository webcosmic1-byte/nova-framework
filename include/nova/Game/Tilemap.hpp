#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <nova/Game/Pathfinding.hpp>
#include <nova/Game/Vec2.hpp>

namespace nova {

// ============================================================
//  nova::Game tilemap — 2D tile map (layers + collision + TMX)
//
//  Usage:
//      nova::Tilemap map = nova::Tilemap::fromRows({
//          ".....",
//          "..#..",
//          ".....",
//      }, '#');                           // '#' = solid, baaki khula
//
//      map.width(); map.height();          // 5, 3
//      map.tileSize();                     // 32 (default)
//      map.isSolid(2, 1);                  // true
//      map.getTile(nova::Tilemap::kGroundLayer, 0, 0);   // 1
//
//      const nova::GridPos tile = map.worldToTile(nova::Vec2(40.0f, 40.0f));   // {1, 1}
//      const nova::Vec2 center = map.tileToWorld(1, 1);                         // {48, 48}
//
//      const nova::NavGrid grid = map.toNavGrid();   // solid tiles = wall
//      const nova::PathResult r = nova::astar(grid, {0, 0}, {4, 2});
//
//  Layers: default teen layer bante hain — "ground", "objects", "collision".
//  `addLayer("decor")` se apni layer bhi jod sakte ho. Har cell ek gid
//  (tile id) rakhta hai, 0 = khali.
//
//  Solid (collision) ek alag bool grid me rehta hai (setSolid / isSolid).
//  "collision" layer usi ko mirror karti hai (gid 1 = solid, 0 = khula).
//
//  TMX (Tiled):
//      nova::Tilemap map;
//      if (!map.loadTmx(xmlText)) {
//          std::string err = map.lastError();
//      }
//  <layer> ke <data encoding="csv"> ya plain <tile gid=".."/> children
//  padhe jaate hain; <objectgroup> ke objects aur "collides" property wali
//  layer ke tiles solid ban jaate hain. base64 encoding support nahi hai.
// ============================================================
class Tilemap {
public:
    static constexpr int kGroundLayer = 0;      // default "ground"
    static constexpr int kObjectsLayer = 1;     // default "objects"
    static constexpr int kCollisionLayer = 2;   // default "collision"

    Tilemap();
    Tilemap(int width, int height, float tileSize = 32.0f);

    // ASCII rows: solidChar = solid, baaki tiles ground layer me gid 1.
    // Rows me alag-alag lambai ho to sabse lambi width maani jaati hai.
    static Tilemap fromRows(const std::vector<std::string>& rows, char solidChar = '#',
                            float tileSize = 32.0f);

    int width() const { return width_; }
    int height() const { return height_; }
    float tileSize() const { return tileSize_; }
    // tile ki vertical height (non-square TMX maps ke liye). setTileSize()
    // dono ko ek jaisa kar deta hai; loadTmx() tileheight alag rakh sakta hai.
    float tileHeight() const { return tileSizeY_; }

    void setTileSize(float tileSize);            // <= 0 ignore (dono axis)
    void resize(int width, int height);          // jitna fit ho utna data bacha rehta hai

    // ---- layers ----
    std::size_t layerCount() const { return layers_.size(); }
    int layerIndex(const std::string& name) const;        // -1 = nahi mila
    bool hasLayer(const std::string& name) const { return layerIndex(name) >= 0; }
    int addLayer(const std::string& name, int defaultGid = 0);   // index deta hai
    std::string layerName(int layer) const;               // galat index -> ""
    std::vector<std::string> layerNames() const;
    const std::vector<int>& layerTiles(int layer) const;  // khaali layer -> khaali vector

    // ---- tiles ----
    void setTile(int layer, int x, int y, int gid);            // gid 0 = khali
    void setTile(const std::string& layer, int x, int y, int gid);
    int getTile(int layer, int x, int y) const;                // out of bounds -> 0
    int getTile(const std::string& layer, int x, int y) const;
    void eraseTile(int layer, int x, int y);                   // gid 0
    void clearLayer(int layer);
    void clear();                                              // sab tiles + solid hata do

    // ---- collision ----
    bool isSolid(int x, int y) const;            // map ke bahar -> false
    void setSolid(int x, int y, bool value);     // out of bounds ignore
    std::size_t solidCount() const;

    // ---- coordinates ----
    bool inBounds(int x, int y) const;
    bool inBounds(const GridPos& position) const { return inBounds(position.x, position.y); }
    Vec2 tileToWorld(int x, int y) const;        // tile ka centre
    GridPos worldToTile(const Vec2& world) const;   // floor — kaunsa tile me hai
    bool containsWorld(const Vec2& world) const;

    // solid tiles = NavGrid me wall
    NavGrid toNavGrid() const;

    // ---- Tiled .tmx ----
    bool loadTmx(const std::string& xml);        // fail -> false + lastError()
    const std::string& lastError() const { return lastError_; }

private:
    struct Layer {
        std::string name;
        std::vector<int> tiles;
    };

    std::size_t cellIndex(int x, int y) const;
    void allocate(int width, int height);

    int width_ = 0;
    int height_ = 0;
    float tileSize_ = 32.0f;
    float tileSizeY_ = 32.0f;               // tile ki height (square map me == tileSize_)
    std::vector<Layer> layers_;
    std::vector<unsigned char> solid_;      // 1 = solid
    std::string lastError_;
};

} // namespace nova
