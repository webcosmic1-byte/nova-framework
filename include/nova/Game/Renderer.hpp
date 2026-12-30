#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <nova/Game/Camera.hpp>
#include <nova/Game/Font.hpp>
#include <nova/Game/Sprite.hpp>
#include <nova/Game/Vec2.hpp>
#include <nova/Game/Vec3.hpp>
#include <nova/Game/Vec4.hpp>

namespace nova {

// ============================================================
//  nova::Game renderer — software renderer (2D + 3D) on a Canvas
//
//  Usage:
//      nova::Canvas canvas(64, 48);
//      nova::Renderer r(canvas);
//
//      r.clear(nova::Rgba(20, 20, 20, 255));
//      r.drawLine(0, 0, 63, 47, nova::kWhite);
//      r.fillRect(4, 4, 20, 10, nova::Rgba(255, 0, 0, 255));
//      r.drawRect(4, 4, 20, 10, nova::kWhite);            // outline
//      r.fillCircle(40, 30, 6, nova::Rgba(0, 200, 255, 255));
//      r.drawCircle(40, 30, 8, nova::kWhite);
//      r.drawTriangle(a, b, c, nova::kWhite);             // filled
//      r.drawSprite(sprite, 8, 8);                        // flip/tint/alpha
//      r.drawText(nova::BitmapFont::standard(), "hi", 2, 2, nova::kWhite);
//
//      // clip — is rectangle ke bahar kuch nahi banta
//      r.setClip(nova::SpriteRect(10, 10, 20, 20));
//      r.fillRect(0, 0, 100, 100, nova::Rgba(0, 255, 0, 255));
//      r.clearClip();
//
//      // camera: ab jo coordinates doge wo WORLD coordinates hain
//      nova::Camera2D cam;
//      cam.setViewport(64.0f, 48.0f);
//      cam.zoom = 2.0f;
//      r.setCamera(cam);
//      r.fillRect(10.0f, 10.0f, 4.0f, 4.0f, nova::kWhite);   // world me
//      r.clearCamera();
//
//      // 3D: z-buffered flat triangles
//      nova::Camera3D cam3;
//      cam3.position = nova::Vec3(0.0f, 0.0f, 5.0f);
//      cam3.setViewport(64.0f, 48.0f);
//      r.begin3D(cam3);
//      r.drawTriangle3D(nova::Vec3(-1, -1, 0), nova::Vec3(1, -1, 0),
//                       nova::Vec3(0, 1, 0), nova::kWhite);
//      r.end3D();
//
//      r.stats();       // {triangles, pixels, drawCalls}
//
//  Sab kuch memory me pixels hai — koi SDL/OpenGL/window system nahi,
//  isliye unit test me seedha pixel padh ke check kar sakte ho.
// ============================================================

// ============================================================
//  nova::RenderTarget — pixel sink ka interface
//
//  Renderer isi interface se baat karta hai, isliye aage chal ke ek
//  SDL/OpenGL backend isi ko implement kar sakta hai (aaj sirf
//  `CanvasTarget` hai jo software `Canvas` par likhta hai).
//
//  putPixel() source-over blend karke likhta hai aur bounds khud
//  check karta hai (bahar ka pixel chup-chaap ignore).
// ============================================================
class RenderTarget {
public:
    virtual ~RenderTarget() = default;

    virtual int width() const = 0;
    virtual int height() const = 0;

    virtual void clear(Rgba color) = 0;
    virtual void putPixel(int x, int y, Rgba color) = 0;
    virtual Rgba getPixel(int x, int y) const = 0;

    // sprite ko (x, y) par — bina clipping (Renderer clip khud sambhalta hai)
    virtual bool blitSprite(const Sprite& sprite, int x, int y) = 0;

    // text ko (x, y) par — return = kitni lines likhi gayi
    virtual int drawText(const BitmapFont& font, const std::string& text, int x, int y,
                         Rgba color, BitmapFont::Align align) = 0;
};

// ============================================================
//  nova::CanvasTarget — software backend (nova::Canvas par likhta hai)
//
//  Canvas renderer ke bahar bhi reh sakta hai (jaise test me):
//      nova::Canvas canvas(32, 32);
//      nova::CanvasTarget target(canvas);
//      nova::Renderer r(target);
// ============================================================
class CanvasTarget final : public RenderTarget {
public:
    explicit CanvasTarget(Canvas& canvas) : canvas_(&canvas) {}

    int width() const override { return canvas_ != nullptr ? canvas_->width() : 0; }
    int height() const override { return canvas_ != nullptr ? canvas_->height() : 0; }

    void clear(Rgba color) override;
    void putPixel(int x, int y, Rgba color) override;
    Rgba getPixel(int x, int y) const override;
    bool blitSprite(const Sprite& sprite, int x, int y) override;
    int drawText(const BitmapFont& font, const std::string& text, int x, int y, Rgba color,
                 BitmapFont::Align align) override;

    Canvas* canvas() const { return canvas_; }

private:
    Canvas* canvas_ = nullptr;
};

// ============================================================
//  nova::RenderStats — ek frame me kitna kaam hua
// ============================================================
struct RenderStats {
    int triangles = 0;    // kitne filled triangle rasterise hue (2D + 3D)
    int pixels = 0;       // kitne pixel likhe gaye
    int drawCalls = 0;    // kitni draw call lagi

    void reset()
    {
        triangles = 0;
        pixels = 0;
        drawCalls = 0;
    }
};

// ============================================================
//  nova::Renderer — 2D primitives + sprite + text + z-buffered 3D
//
//  Coordinate system (2D): (0, 0) = top-left, y neeche.
//  Camera2D lagane par jo coordinates doge wo WORLD coordinates hain
//  (camera.worldToScreen se convert hote hain).
//
//  Camera2D::rotation vector primitives par lagta hai: drawLine/drawCircle/
//  fillCircle/drawTriangle aur fillRect (chaaron corners ghum kar quad banta
//  hai). drawSprite()/drawText() sirf anchor point ko transform karte hain —
//  zoom to lagta hai, par sprite/glyph axis-aligned hi rehte hain (rotate
//  nahi hote). Ye jaan-boojh kar rakha limitation hai.
//
//  3D: begin3D(camera) ke baad drawTriangle3D() view-projection se
//  project karta hai, camera ke peeche (w <= 0) wale triangles chhod
//  deta hai, aur depth buffer (z-buffer) se test karke flat colour
//  bharta hai. Chhota (nearer) depth jeetta hai.
// ============================================================
class Renderer {
public:
    Renderer() = default;
    explicit Renderer(Canvas& canvas);        // andar ka CanvasTarget
    explicit Renderer(RenderTarget& target);  // apna backend (ownership nahi)

    // ---- target ----
    void setTarget(Canvas& canvas);           // naya CanvasTarget
    void setTarget(RenderTarget& target);     // external backend
    RenderTarget* target() const { return target_; }
    bool hasTarget() const { return target_ != nullptr; }
    int width() const;
    int height() const;

    // ---- frame ----
    void clear(Rgba color = kTransparent);
    void beginFrame(Rgba clearColor = kTransparent);   // clear + stats reset + depth reset
    void resetStats();
    const RenderStats& stats() const { return stats_; }
    RenderStats& stats() { return stats_; }

    // ---- clipping ----
    void setClip(const SpriteRect& rect);     // khaali rect = kuch bhi nahi banega
    void clearClip();
    bool hasClip() const { return clipActive_; }
    SpriteRect clipRect() const { return clip_; }

    // ---- Camera2D (world coordinates) ----
    void setCamera(const Camera2D& camera);
    void clearCamera();
    bool hasCamera() const { return cameraActive_; }

    // ---- 2D primitives ----
    void drawLine(float x0, float y0, float x1, float y1, Rgba color);
    void drawRect(float x, float y, float w, float h, Rgba color);
    void fillRect(float x, float y, float w, float h, Rgba color);
    void drawCircle(float cx, float cy, float radius, Rgba color);
    void fillCircle(float cx, float cy, float radius, Rgba color);
    void drawTriangle(const Vec2& a, const Vec2& b, const Vec2& c, Rgba color);

    // ---- sprite / text ----
    bool drawSprite(const Sprite& sprite, float x, float y);
    int drawText(const BitmapFont& font, const std::string& text, float x, float y, Rgba color,
                 BitmapFont::Align align = BitmapFont::Align::Left);

    // ---- 3D ----
    void begin3D(const Camera3D& camera);     // z-buffer allocate/reset + camera set
    void end3D();
    bool in3D() const { return in3D_; }
    void clearDepth();                        // z-buffer wapas +inf
    float depthAt(int x, int y) const;        // 0 = wahan kuch draw nahi hua

    void drawTriangle3D(const Vec3& a, const Vec3& b, const Vec3& c, Rgba color);
    void drawTriangle3D(const Vec3& a, const Vec3& b, const Vec3& c, Rgba color,
                        const Camera3D& camera);

private:
    // clip + canvas ke andar ka asli rect (intersection)
    SpriteRect activeClip() const;
    bool resolve2D(float& x, float& y) const;

    void plot(int x, int y, Rgba color);                       // clip + blend + stats
    void plotDepth(int x, int y, float depth, Rgba color);     // z-test ke saath

    void rasterize(const Vec2& a, const Vec2& b, const Vec2& c, Rgba color,
                   const float* depths);
    bool project(const Mat4& viewProjection, const Vec3& point, Vec2& screen, float& depth) const;

    void ensureDepth();
    void ensureScratch(int w, int h);

    std::unique_ptr<CanvasTarget> ownedTarget_;
    RenderTarget* target_ = nullptr;

    bool clipActive_ = false;
    SpriteRect clip_;

    bool cameraActive_ = false;
    Camera2D camera2D_;

    bool in3D_ = false;
    Camera3D camera3D_;
    std::vector<float> depth_;
    int depthWidth_ = 0;
    int depthHeight_ = 0;

    Canvas scratch_;

    RenderStats stats_;
};

} // namespace nova
