#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Game sprite — software 2D sprite layer (RGBA8 pixels)
//
//  Usage:
//      nova::Image sheet = nova::Image::fromSize(64, 32, nova::Rgba(0, 0, 0, 0));
//      sheet.fill(nova::Rgba(255, 0, 0, 255));            // laal sheet
//
//      nova::SpriteAtlas atlas = nova::SpriteAtlas::fromGrid(sheet, 16, 16);
//      atlas.regionNames();                               // {"0", "1", ... "7"}
//
//      nova::Sprite s = atlas.sprite("2");                // image + region
//      s.setFlip(true, false);                            // mirror
//      s.setTint(nova::Rgba(255, 255, 255, 128));         // aadha transparent
//      s.setOrigin(8, 8);                                 // beech me anchor
//      s.setScale(2.0f);                                  // 2x bada
//
//      nova::Canvas canvas(80, 40);
//      canvas.blit(s, 40, 20);                            // origin (40,20) par
//      canvas.pixel(40, 20);                              // jo ban gaya wo padho
//
//  Kuch bhi window system nahi chahiye — sab kuch memory me pixels hain,
//  isliye unit test me seedha draw karke check kar sakte ho.
//
//  Sab pixel RGBA8 hain (row-major, har pixel 4 byte: R, G, B, A).
//  Coordinates: (0, 0) = top-left, y neeche ki taraf badhta hai.
// ============================================================

// ek rang (RGBA8). `a` alpha hai — 0 = poori tarah transparent, 255 = solid.
struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    constexpr Rgba() = default;
    constexpr Rgba(std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                   std::uint8_t alpha = 255)
        : r(red), g(green), b(blue), a(alpha) {}

    // 0xRRGGBB se rang (alpha alag se)
    static constexpr Rgba fromHex(std::uint32_t rgb, std::uint8_t alpha = 255)
    {
        return Rgba(static_cast<std::uint8_t>((rgb >> 16) & 0xFFu),
                    static_cast<std::uint8_t>((rgb >> 8) & 0xFFu),
                    static_cast<std::uint8_t>(rgb & 0xFFu), alpha);
    }

    // 0xRRGGBBAA — ek hi uint32 me
    constexpr std::uint32_t packed() const
    {
        return (static_cast<std::uint32_t>(r) << 24) | (static_cast<std::uint32_t>(g) << 16) |
               (static_cast<std::uint32_t>(b) << 8) | static_cast<std::uint32_t>(a);
    }

    constexpr bool operator==(const Rgba& other) const
    {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }
    constexpr bool operator!=(const Rgba& other) const { return !(*this == other); }
};

// safed (tint ke liye default) aur poori tarah transparent
inline constexpr Rgba kWhite = Rgba(255, 255, 255, 255);
inline constexpr Rgba kTransparent = Rgba(0, 0, 0, 0);

// ============================================================
//  nova::SpriteRect — image ke andar ka ek rectangle (pixels)
// ============================================================
struct SpriteRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    constexpr SpriteRect() = default;
    constexpr SpriteRect(int px, int py, int pw, int ph) : x(px), y(py), w(pw), h(ph) {}

    constexpr int right() const { return x + w; }
    constexpr int bottom() const { return y + h; }
    constexpr bool empty() const { return w <= 0 || h <= 0; }
    constexpr int area() const { return empty() ? 0 : w * h; }

    constexpr bool contains(int px, int py) const
    {
        return !empty() && px >= x && py >= y && px < right() && py < bottom();
    }

    constexpr bool operator==(const SpriteRect& other) const
    {
        return x == other.x && y == other.y && w == other.w && h == other.h;
    }
    constexpr bool operator!=(const SpriteRect& other) const { return !(*this == other); }
};

// ============================================================
//  nova::Image — ek RGBA8 pixel buffer
//
//  Sab access bounds-checked hai:
//    pixel()     -> bahar ka (x, y) = transparent (0, 0, 0, 0)
//    setPixel()  -> bahar ka (x, y) = chup-chaap ignore
//    subImage()  -> image ke andar jitna fit ho utna (clipped)
// ============================================================
class Image {
public:
    Image() = default;
    Image(int width, int height, Rgba fillColor = kTransparent);

    static Image fromSize(int width, int height, Rgba fillColor = kTransparent);
    // rgba: width * height * 4 byte (R, G, B, A). Kam/zyada ho to khaali image
    static Image fromRGBA(int width, int height, const std::vector<std::uint8_t>& rgba);
    // binary PPM (P6): "P6\n<w> <h>\n<maxval>\n" + RGB bytes. Galat ho to khaali image
    static Image fromPPM(const std::vector<std::uint8_t>& bytes, std::string* error = nullptr);

    int width() const { return width_; }
    int height() const { return height_; }
    bool empty() const { return width_ <= 0 || height_ <= 0; }
    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }

    const std::vector<std::uint8_t>& data() const { return pixels_; }

    Rgba pixel(int x, int y) const;              // out of bounds -> transparent
    void setPixel(int x, int y, Rgba color);     // out of bounds -> ignore
    void fill(Rgba color);

    // (x, y) se (w, h) ka tukda — bahar nikal jaye to clip ho jaata hai
    Image subImage(int x, int y, int w, int h) const;

    // binary PPM (P6) padho; fail -> false + lastError()
    bool loadPPM(const std::vector<std::uint8_t>& bytes);
    const std::string& lastError() const { return lastError_; }

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<std::uint8_t> pixels_;      // width * height * 4
    std::string lastError_;
};

// ============================================================
//  nova::Sprite — ek image ka ek tukda (region) + draw settings
//
//  Sprite khud image ki copy nahi rakhta — wo `std::shared_ptr<const Image>`
//  se sheet ko share karta hai (ek hi sheet, sau sprite).
//
//  Draw settings:
//    source()  — image me kaunsa rectangle (default = poori image)
//    flipX / flipY — mirror
//    tint      — har pixel ka rang isse multiply hota hai (default safed = no change)
//    origin    — anchor point, source rect ke andar ke pixel (default (0, 0) = top-left)
//    scale     — kitna bada (default 1.0, nearest-neighbour sampling)
//
//  Canvas::blit(sprite, x, y) me (x, y) = origin ka destination.
//  Origin (0,0) + scale 1 ho to (x, y) khud sprite ka top-left hai.
// ============================================================
class Sprite {
public:
    Sprite() = default;
    explicit Sprite(const Image& image);                          // poori image
    explicit Sprite(std::shared_ptr<const Image> image);          // poori image
    Sprite(std::shared_ptr<const Image> image, const SpriteRect& source);

    static Sprite fromImage(const Image& image);
    static Sprite fromRegion(const Image& image, const SpriteRect& source);
    static Sprite fromRegion(std::shared_ptr<const Image> image, const SpriteRect& source);

    const std::shared_ptr<const Image>& image() const { return image_; }
    bool hasImage() const { return image_ != nullptr && !image_->empty(); }
    bool valid() const;                        // image hai aur clipped source khaali nahi

    const SpriteRect& source() const { return source_; }
    void setSource(const SpriteRect& source);  // jaisa hai waisa hi rakha jaata hai
    SpriteRect clippedSource() const;          // image ke andar jitna fit ho

    bool flipX() const { return flipX_; }
    bool flipY() const { return flipY_; }
    void setFlip(bool flipX, bool flipY);
    void setFlipX(bool value) { flipX_ = value; }
    void setFlipY(bool value) { flipY_ = value; }

    Rgba tint() const { return tint_; }
    void setTint(Rgba tint) { tint_ = tint; }

    void setOrigin(int x, int y);
    int originX() const { return originX_; }
    int originY() const { return originY_; }

    void setScale(float scale);               // <= 0 -> 0 (kuch draw nahi hota)
    float scale() const { return scale_; }

    // scale ke baad canvas par kitne pixel banenge
    int drawnWidth() const;
    int drawnHeight() const;

private:
    std::shared_ptr<const Image> image_;
    SpriteRect source_;
    bool flipX_ = false;
    bool flipY_ = false;
    Rgba tint_ = kWhite;
    int originX_ = 0;
    int originY_ = 0;
    float scale_ = 1.0f;
};

// ============================================================
//  nova::Canvas — jahan sprites draw hote hain (RGBA8 buffer)
//
//  Blend "source over" hai: upar wala pixel neeche wale ke upar aata hai.
//    src alpha 255        -> seedha src
//    dst alpha 0          -> seedha src
//    beech me             -> dono ka mix
//  Canvas ke bahar ki drawing clip ho jaati hai (kabhi crash nahi).
// ============================================================
class Canvas {
public:
    Canvas() = default;
    Canvas(int width, int height, Rgba fillColor = kTransparent);

    int width() const { return image_.width(); }
    int height() const { return image_.height(); }
    bool empty() const { return image_.empty(); }

    const Image& image() const { return image_; }
    Image toImage() const { return image_; }

    Rgba pixel(int x, int y) const { return image_.pixel(x, y); }
    void setPixel(int x, int y, Rgba color) { image_.setPixel(x, y, color); }
    void clear(Rgba color = kTransparent) { image_.fill(color); }

    // (x, y) se (w, h) ka solid rectangle; canvas ke bahar clip
    void fillRect(int x, int y, int w, int h, Rgba color);

    // sprite ko (x, y) par draw karo — (x, y) = sprite ka origin
    // return = kuch draw hua ya nahi (khaali sprite / scale 0 / poora bahar -> false)
    bool blit(const Sprite& sprite, int x, int y);

    // seedha image draw karo (scale 1, no tint) — ek shortcut
    bool blitImage(const Image& image, int x, int y);

private:
    Image image_;
};

// do pixel ko "source over" se milao (dst ke upar src)
Rgba blendOver(Rgba dst, Rgba src);

// ============================================================
//  nova::SpriteAtlas — ek image ke andar ke naam wale regions
//
//  Usage:
//      nova::SpriteAtlas atlas = nova::SpriteAtlas::fromGrid(sheet, 16, 16);
//      atlas.hasRegion("3");              // true
//      atlas.region("3");                 // {48, 0, 16, 16}
//      atlas.sprite("3");                 // ready-to-draw Sprite
//
//      atlas.addRegion("hero", 0, 0, 16, 32);
//      atlas.addRegion("hero", nova::SpriteRect(0, 0, 16, 32));
//
//  JSON (optional):
//      nova::SpriteAtlas a(sheet);
//      a.loadJson(R"({ "regions": { "hero": {"x":0,"y":0,"w":16,"h":32} } })");
//
//  JSON me "regions" ek object (naam -> {x, y, w, h}) ya ek array
//  ([{"name": "hero", "x": 0, "y": 0, "w": 16, "h": 32}]) ho sakta hai.
// ============================================================
class SpriteAtlas {
public:
    SpriteAtlas() = default;
    explicit SpriteAtlas(const Image& image);

    void setImage(const Image& image) { image_ = std::make_shared<const Image>(image); }
    // ek hi shared sheet — sprite() isi pointer ko share karta hai (copy nahi hoti)
    const std::shared_ptr<const Image>& imagePtr() const { return image_; }
    const Image& image() const { return image_ != nullptr ? *image_ : emptyImage(); }
    bool hasImage() const { return image_ != nullptr && !image_->empty(); }

    // image ko cellWidth x cellHeight ke grid me kaato; naam = prefix + index
    // (row-major: pehli row pehle). Aakhri adhoora row/column chhod diya jaata hai.
    static SpriteAtlas fromGrid(const Image& image, int cellWidth, int cellHeight,
                                const std::string& prefix = "");

    bool addRegion(const std::string& name, const SpriteRect& rect);
    bool addRegion(const std::string& name, int x, int y, int w, int h);
    bool removeRegion(const std::string& name);
    void clearRegions();

    bool hasRegion(const std::string& name) const;
    SpriteRect region(const std::string& name) const;       // nahi mila -> khaali rect
    std::size_t regionCount() const { return names_.size(); }
    std::vector<std::string> regionNames() const { return names_; }
    int regionIndex(const std::string& name) const;         // -1 = nahi mila
    std::string regionName(int index) const;                // galat index -> ""

    Sprite sprite(const std::string& name) const;           // nahi mila -> invalid sprite
    Sprite sprite(const std::string& name, Rgba tint) const;

    bool loadJson(const std::string& jsonText);
    const std::string& lastError() const { return lastError_; }

private:
    static const Image& emptyImage();

    std::shared_ptr<const Image> image_;
    std::vector<std::string> names_;
    std::vector<SpriteRect> rects_;
    std::string lastError_;
};

// ============================================================
//  nova::SpriteAnimation — frames + fps + loop
//
//  Usage:
//      nova::SpriteAnimation run(12.0f, true);        // 12 fps, loop
//      run.addFrame(atlas, "0");
//      run.addFrame(atlas, "1");
//      run.addFrame(atlas, "2");
//      run.restart();
//
//      run.update(1.0f / 60.0f);                     // har frame
//      run.currentFrame();                           // 0..frameCount()-1
//      run.currentSprite();                          // jo abhi draw karna hai
//      run.finished();                               // loop=false aur khatam
//
//  Frame ka waqt = 1 / fps. loop=true ho to aakhir ke baad phir pehla frame.
//  loop=false ho to aakhri frame par ruk jaata hai aur finished() true ho jaata hai.
// ============================================================
class SpriteAnimation {
public:
    SpriteAnimation() = default;
    explicit SpriteAnimation(float fps, bool loop = true);

    bool addFrame(const Sprite& sprite);                        // khaali/invalid sprite -> false
    bool addFrame(const SpriteAtlas& atlas, const std::string& region);
    void clearFrames();
    std::size_t frameCount() const { return frames_.size(); }
    const Sprite& frame(int index) const;                       // galat index -> khaali sprite

    void setFps(float fps);                                     // <= 0 -> 0 (static)
    float fps() const { return fps_; }
    void setLoop(bool loop) { loop_ = loop; }
    bool loop() const { return loop_; }

    void play();                                                // chalu (finished reset)
    void stop();                                                // ruk gaya, frame wahi
    void restart();                                             // time 0 + frame 0 + play
    bool isPlaying() const { return playing_; }
    bool finished() const { return finished_; }

    void update(float dt);                                      // dt <= 0 -> kuch nahi
    int currentFrame() const;                                   // frames khaali -> -1
    SpriteRect currentRegion() const;
    const Sprite& currentSprite() const;
    float elapsed() const { return time_; }
    float duration() const;                                     // frameCount() / fps

private:
    std::vector<Sprite> frames_;
    float fps_ = 12.0f;
    bool loop_ = true;
    bool playing_ = false;
    bool finished_ = false;
    float time_ = 0.0f;
};

} // namespace nova
