// ============================================================
//  nova::Game tilemap — implementation
// ============================================================

#include <nova/Game/Tilemap.hpp>

#include <nova/Format/Xml.hpp>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <utility>

namespace nova {

namespace {

// Tiled gid ke high bits me flip flags hote hain — asli tile id neeche wale bits me
constexpr int kGidMask = 0x1FFFFFFF;

std::string trim(const std::string& text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) { ++begin; }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) { --end; }
    return text.substr(begin, end - begin);
}

std::string toLower(std::string text)
{
    for (char& c : text) { c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
    return text;
}

// poora string ek int ho (aage-peeche space chalega). strtoll isliye ki Windows par
// `long` 32-bit hota hai — usme 2147483647 se bade number overflow ho jaate the.
bool parseInt(const std::string& text, int& out)
{
    const std::string trimmed = trim(text);
    if (trimmed.empty()) { return false; }
    char* end = nullptr;
    errno = 0;
    const long long value = std::strtoll(trimmed.c_str(), &end, 10);
    if (end == trimmed.c_str() || *end != '\0' || errno == ERANGE) { return false; }
    if (value < -2147483647LL - 1 || value > 2147483647LL) { return false; }
    out = static_cast<int>(value);
    return true;
}

// Tiled gid unsigned hota hai (flip flags high bits me hote hain) — Windows par
// `long` 32-bit hai isliye strtoull use karte hain, warna flip wale gid saturate
// ho jaate the aur tile id 0x1FFFFFFF (536870911) ban jaati thi.
bool parseGid(const std::string& text, int& out)
{
    const std::string trimmed = trim(text);
    if (trimmed.empty() || trimmed[0] == '-') { return false; }
    char* end = nullptr;
    errno = 0;
    const unsigned long long value = std::strtoull(trimmed.c_str(), &end, 10);
    if (end == trimmed.c_str() || *end != '\0' || errno == ERANGE) { return false; }
    out = static_cast<int>(static_cast<std::uint32_t>(value) & static_cast<std::uint32_t>(kGidMask));
    return true;
}

bool parseFloat(const std::string& text, float& out)
{
    const std::string trimmed = trim(text);
    if (trimmed.empty()) { return false; }
    char* end = nullptr;
    const float value = std::strtof(trimmed.c_str(), &end);
    if (end == trimmed.c_str() || *end != '\0') { return false; }
    out = value;
    return true;
}

// "1,2,0, 3 ,\n4" -> {1, 2, 0, 3, 4}
bool parseCsvGids(const std::string& text, std::vector<int>& out, std::string& error)
{
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && (std::isspace(static_cast<unsigned char>(text[i])) != 0 || text[i] == ',')) { ++i; }
        const std::size_t start = i;
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])) == 0 && text[i] != ',') { ++i; }
        if (i == start) { continue; }
        const std::string token = text.substr(start, i - start);
        int gid = 0;
        if (!parseGid(token, gid)) {
            error = "galat gid '" + token + "'";
            return false;
        }
        out.push_back(gid);
    }
    return true;
}

} // namespace

// ============================================================
//  banana / resize
// ============================================================
Tilemap::Tilemap() : Tilemap(0, 0, 32.0f)
{
}

Tilemap::Tilemap(int width, int height, float tileSize)
{
    if (tileSize > 0.0f) { tileSize_ = tileSize; }
    tileSizeY_ = tileSize_;
    width_ = width > 0 ? width : 0;
    height_ = height > 0 ? height : 0;

    const std::size_t cells = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    layers_.push_back(Layer{"ground", std::vector<int>(cells, 0)});
    layers_.push_back(Layer{"objects", std::vector<int>(cells, 0)});
    layers_.push_back(Layer{"collision", std::vector<int>(cells, 0)});
    solid_.assign(cells, 0);
}

std::size_t Tilemap::cellIndex(int x, int y) const
{
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
}

Tilemap Tilemap::fromRows(const std::vector<std::string>& rows, char solidChar, float tileSize)
{
    int width = 0;
    for (const std::string& row : rows) {
        width = std::max(width, static_cast<int>(row.size()));
    }

    Tilemap map(width, static_cast<int>(rows.size()), tileSize);
    for (int y = 0; y < static_cast<int>(rows.size()); ++y) {
        const std::string& row = rows[static_cast<std::size_t>(y)];
        for (int x = 0; x < static_cast<int>(row.size()); ++x) {
            if (row[static_cast<std::size_t>(x)] == solidChar) {
                map.setSolid(x, y, true);                       // solid -> ground me khali
            } else {
                map.setTile(kGroundLayer, x, y, 1);             // khula tile = ground gid 1
            }
        }
    }
    return map;
}

void Tilemap::setTileSize(float tileSize)
{
    if (tileSize > 0.0f) {
        tileSize_ = tileSize;
        tileSizeY_ = tileSize;       // square tile maan lo
    }
}

void Tilemap::resize(int width, int height)
{
    const int newWidth = width > 0 ? width : 0;
    const int newHeight = height > 0 ? height : 0;
    if (newWidth == width_ && newHeight == height_) { return; }

    const int copyWidth = std::min(width_, newWidth);
    const int copyHeight = std::min(height_, newHeight);

    for (Layer& layer : layers_) {
        std::vector<int> tiles(static_cast<std::size_t>(newWidth) * static_cast<std::size_t>(newHeight), 0);
        for (int y = 0; y < copyHeight; ++y) {
            for (int x = 0; x < copyWidth; ++x) {
                tiles[static_cast<std::size_t>(y) * static_cast<std::size_t>(newWidth) + static_cast<std::size_t>(x)] =
                        layer.tiles[cellIndex(x, y)];
            }
        }
        layer.tiles.swap(tiles);
    }

    std::vector<unsigned char> solid(static_cast<std::size_t>(newWidth) * static_cast<std::size_t>(newHeight), 0);
    for (int y = 0; y < copyHeight; ++y) {
        for (int x = 0; x < copyWidth; ++x) {
            solid[static_cast<std::size_t>(y) * static_cast<std::size_t>(newWidth) + static_cast<std::size_t>(x)] =
                    solid_[cellIndex(x, y)];
        }
    }
    solid_.swap(solid);

    width_ = newWidth;
    height_ = newHeight;
}

// ============================================================
//  layers
// ============================================================
int Tilemap::layerIndex(const std::string& name) const
{
    for (std::size_t i = 0; i < layers_.size(); ++i) {
        if (layers_[i].name == name) { return static_cast<int>(i); }
    }
    return -1;
}

int Tilemap::addLayer(const std::string& name, int defaultGid)
{
    std::string layerName = name;
    if (layerName.empty()) { layerName = "layer" + std::to_string(layers_.size()); }

    const int existing = layerIndex(layerName);
    if (existing >= 0) { return existing; }

    Layer layer;
    layer.name = layerName;
    layer.tiles.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_), defaultGid);
    layers_.push_back(std::move(layer));
    return static_cast<int>(layers_.size()) - 1;
}

std::string Tilemap::layerName(int layer) const
{
    if (layer < 0 || layer >= static_cast<int>(layers_.size())) { return std::string(); }
    return layers_[static_cast<std::size_t>(layer)].name;
}

std::vector<std::string> Tilemap::layerNames() const
{
    std::vector<std::string> names;
    names.reserve(layers_.size());
    for (const Layer& layer : layers_) { names.push_back(layer.name); }
    return names;
}

const std::vector<int>& Tilemap::layerTiles(int layer) const
{
    static const std::vector<int> empty;
    if (layer < 0 || layer >= static_cast<int>(layers_.size())) { return empty; }
    return layers_[static_cast<std::size_t>(layer)].tiles;
}

// ============================================================
//  tiles
// ============================================================
void Tilemap::setTile(int layer, int x, int y, int gid)
{
    if (layer < 0 || layer >= static_cast<int>(layers_.size())) { return; }
    if (!inBounds(x, y)) { return; }
    layers_[static_cast<std::size_t>(layer)].tiles[cellIndex(x, y)] = gid;
}

void Tilemap::setTile(const std::string& layer, int x, int y, int gid)
{
    setTile(layerIndex(layer), x, y, gid);
}

int Tilemap::getTile(int layer, int x, int y) const
{
    if (layer < 0 || layer >= static_cast<int>(layers_.size())) { return 0; }
    if (!inBounds(x, y)) { return 0; }
    return layers_[static_cast<std::size_t>(layer)].tiles[cellIndex(x, y)];
}

int Tilemap::getTile(const std::string& layer, int x, int y) const
{
    return getTile(layerIndex(layer), x, y);
}

void Tilemap::eraseTile(int layer, int x, int y)
{
    setTile(layer, x, y, 0);
}

void Tilemap::clearLayer(int layer)
{
    if (layer < 0 || layer >= static_cast<int>(layers_.size())) { return; }
    std::fill(layers_[static_cast<std::size_t>(layer)].tiles.begin(),
              layers_[static_cast<std::size_t>(layer)].tiles.end(), 0);
}

void Tilemap::clear()
{
    for (Layer& layer : layers_) { std::fill(layer.tiles.begin(), layer.tiles.end(), 0); }
    std::fill(solid_.begin(), solid_.end(), static_cast<unsigned char>(0));
}

// ============================================================
//  collision
// ============================================================
bool Tilemap::isSolid(int x, int y) const
{
    if (!inBounds(x, y)) { return false; }
    return solid_[cellIndex(x, y)] != 0;
}

void Tilemap::setSolid(int x, int y, bool value)
{
    if (!inBounds(x, y)) { return; }
    solid_[cellIndex(x, y)] = value ? static_cast<unsigned char>(1) : static_cast<unsigned char>(0);

    // "collision" layer solid ko mirror karti hai (gid 1 = solid)
    const int collision = layerIndex("collision");
    if (collision >= 0) {
        layers_[static_cast<std::size_t>(collision)].tiles[cellIndex(x, y)] = value ? 1 : 0;
    }
}

std::size_t Tilemap::solidCount() const
{
    std::size_t count = 0;
    for (unsigned char cell : solid_) {
        if (cell != 0) { ++count; }
    }
    return count;
}

// ============================================================
//  coordinates
// ============================================================
bool Tilemap::inBounds(int x, int y) const
{
    return x >= 0 && y >= 0 && x < width_ && y < height_;
}

Vec2 Tilemap::tileToWorld(int x, int y) const
{
    return Vec2((static_cast<float>(x) + 0.5f) * tileSize_,
                (static_cast<float>(y) + 0.5f) * tileSizeY_);
}

GridPos Tilemap::worldToTile(const Vec2& world) const
{
    if (!(tileSize_ > 0.0f) || !(tileSizeY_ > 0.0f)) { return GridPos{0, 0}; }

    // bahut bade values par int cast UB ho jata hai — pehle clamp
    const float limit = 1.0e6f;
    float fx = world.x / tileSize_;
    float fy = world.y / tileSizeY_;
    if (fx < -limit) { fx = -limit; }
    if (fx > limit) { fx = limit; }
    if (fy < -limit) { fy = -limit; }
    if (fy > limit) { fy = limit; }

    return GridPos{static_cast<int>(std::floor(fx)), static_cast<int>(std::floor(fy))};
}

bool Tilemap::containsWorld(const Vec2& world) const
{
    const GridPos tile = worldToTile(world);
    return inBounds(tile.x, tile.y);
}

NavGrid Tilemap::toNavGrid() const
{
    NavGrid grid(width_, height_, 1.0f);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            if (isSolid(x, y)) { grid.setWall(GridPos{x, y}); }
        }
    }
    return grid;
}

// ============================================================
//  Tiled .tmx
// ============================================================
bool Tilemap::loadTmx(const std::string& xml)
{
    XmlNode root;
    try {
        root = Xml::parse(xml);
    } catch (const std::exception& error) {
        lastError_ = std::string("TMX XML parse fail: ") + error.what();
        return false;
    }

    if (root.name != "map") {
        lastError_ = "TMX ka root <map> hona chahiye (mila: <" + root.name + ">)";
        return false;
    }

    int mapWidth = 0;
    int mapHeight = 0;
    float tileWidth = 0.0f;
    float tileHeight = 0.0f;
    if (!parseInt(root.attribute("width"), mapWidth) || !parseInt(root.attribute("height"), mapHeight) ||
        !parseFloat(root.attribute("tilewidth"), tileWidth) || !parseFloat(root.attribute("tileheight"), tileHeight)) {
        lastError_ = "TMX <map> me width/height/tilewidth/tileheight nahi mile";
        return false;
    }
    if (mapWidth <= 0 || mapHeight <= 0 || !(tileWidth > 0.0f) || !(tileHeight > 0.0f)) {
        lastError_ = "TMX <map> ke width/height/tilewidth/tileheight galat hain";
        return false;
    }

    // naya map alag banate hain — fail hone par purana map waisa hi rehta hai
    Tilemap result(mapWidth, mapHeight, tileWidth);
    result.tileSizeY_ = tileHeight;          // tileheight alag ho sakti hai
    result.layers_.clear();
    result.lastError_.clear();

    const std::vector<XmlNode> layerNodes = root.childrenNamed("layer");
    if (layerNodes.empty()) {
        lastError_ = "TMX me koi <layer> nahi mila";
        return false;
    }

    for (std::size_t li = 0; li < layerNodes.size(); ++li) {
        const XmlNode& node = layerNodes[li];

        std::string name = node.attribute("name", "");
        if (name.empty()) { name = "layer" + std::to_string(li); }
        if (result.hasLayer(name)) { name += "_" + std::to_string(li); }
        const int layerIndex = result.addLayer(name);

        // layer ka apna width (Tiled likhta hai); na ho to map ki width
        int layerWidth = mapWidth;
        int layerWidthAttribute = 0;
        if (parseInt(node.attribute("width"), layerWidthAttribute) && layerWidthAttribute > 0) {
            layerWidth = layerWidthAttribute;
        }

        const XmlNode* data = node.firstChild("data");
        if (data == nullptr) {
            lastError_ = "TMX layer '" + name + "' me <data> nahi mila";
            return false;
        }

        const std::string encoding = toLower(trim(data->attribute("encoding", "")));
        if (encoding == "base64") {
            lastError_ = "TMX layer '" + name + "': base64 encoding support nahi hai (csv ya <tile gid=\"..\"> use karo)";
            return false;
        }

        std::vector<int> values;
        if (encoding == "csv") {
            std::string text = data->text;
            if (trim(text).empty()) { text = data->innerText(); }
            std::string csvError;
            if (!parseCsvGids(text, values, csvError)) {
                lastError_ = "TMX layer '" + name + "': " + csvError;
                return false;
            }
        } else {
            const std::vector<XmlNode> tileNodes = data->childrenNamed("tile");
            if (tileNodes.empty()) {
                lastError_ = "TMX layer '" + name + "': <data> khaali hai ya encoding '" +
                             data->attribute("encoding", "") + "' support nahi hai";
                return false;
            }
            values.reserve(tileNodes.size());
            for (const XmlNode& tileNode : tileNodes) {
                int gid = 0;
                const std::string gidText = tileNode.attribute("gid", "0");
                if (!parseGid(gidText, gid)) {
                    lastError_ = "TMX layer '" + name + "': galat gid '" + gidText + "'";
                    return false;
                }
                values.push_back(gid);
            }
        }

        for (std::size_t k = 0; k < values.size(); ++k) {
            const int x = static_cast<int>(k % static_cast<std::size_t>(layerWidth));
            const int y = static_cast<int>(k / static_cast<std::size_t>(layerWidth));
            if (x >= mapWidth || y >= mapHeight) { continue; }     // extra cells ignore
            result.layers_[static_cast<std::size_t>(layerIndex)].tiles[result.cellIndex(x, y)] = values[k];
        }

        // layer par "collides" property -> uske bhare hue tiles solid
        bool collides = false;
        if (const XmlNode* properties = node.firstChild("properties")) {
            for (const XmlNode& property : properties->childrenNamed("property")) {
                if (property.attribute("name", "") != "collides") { continue; }
                const std::string value = toLower(trim(property.attribute("value", "true")));
                collides = (value == "true" || value == "1" || value == "yes");
            }
        }
        if (collides) {
            for (int y = 0; y < mapHeight; ++y) {
                for (int x = 0; x < mapWidth; ++x) {
                    if (result.layers_[static_cast<std::size_t>(layerIndex)].tiles[result.cellIndex(x, y)] != 0) {
                        result.setSolid(x, y, true);
                    }
                }
            }
        }
    }

    // <objectgroup> ke objects = collision rectangles (tile ke hisaab se)
    for (const XmlNode& group : root.childrenNamed("objectgroup")) {
        for (const XmlNode& object : group.childrenNamed("object")) {
            float x = 0.0f;
            float y = 0.0f;
            float width = 0.0f;
            float height = 0.0f;
            if (!parseFloat(object.attribute("x", "0"), x) || !parseFloat(object.attribute("y", "0"), y)) {
                lastError_ = "TMX objectgroup me object ka x/y galat hai";
                return false;
            }
            if (!parseFloat(object.attribute("width", "0"), width)) { width = 0.0f; }
            if (!parseFloat(object.attribute("height", "0"), height)) { height = 0.0f; }
            if (width < 0.0f) { width = 0.0f; }
            if (height < 0.0f) { height = 0.0f; }

            // float -> int cast se pehle clamp (NaN/inf/bada TMX value par UB na ho)
            const float tileSize = result.tileSize_ > 0.0f ? result.tileSize_ : 1.0f;
            const float tileSizeY = result.tileSizeY_ > 0.0f ? result.tileSizeY_ : tileSize;
            auto clampTile = [](float v) {
                const float limit = 1.0e6f;
                if (!(v == v)) { return 0; }
                if (v < -limit) { v = -limit; }
                if (v > limit) { v = limit; }
                return static_cast<int>(v);
            };
            int x0 = clampTile(std::floor(x / tileSize));
            int y0 = clampTile(std::floor(y / tileSizeY));
            int x1 = width > 0.0f ? clampTile(std::ceil((x + width) / tileSize)) - 1 : x0;
            int y1 = height > 0.0f ? clampTile(std::ceil((y + height) / tileSizeY)) - 1 : y0;
            if (x1 < x0) { x1 = x0; }
            if (y1 < y0) { y1 = y0; }

            // map ke andar tak seemit
            x0 = std::max(x0, 0);
            y0 = std::max(y0, 0);
            x1 = std::min(x1, mapWidth - 1);
            y1 = std::min(y1, mapHeight - 1);
            for (int ty = y0; ty <= y1; ++ty) {
                for (int tx = x0; tx <= x1; ++tx) {
                    result.setSolid(tx, ty, true);
                }
            }
        }
    }

    *this = std::move(result);
    lastError_.clear();
    return true;
}

} // namespace nova
