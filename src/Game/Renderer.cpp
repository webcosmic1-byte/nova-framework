// ============================================================
//  nova::Renderer — software 2D + 3D renderer (nova::Canvas par)
// ============================================================

#include <nova/Game/Renderer.hpp>

#include <algorithm>
#include <cmath>

namespace nova {

namespace {

constexpr float kNoDepth = 1e30f;     // z-buffer ka "kuch nahi" (infinity)
constexpr float kDepthEps = 1e-4f;    // do depth barabar maano
constexpr float kCoordLimit = 1e5f;   // bahut bade screen coord clamp

// triangle ka signed area (b-a) x (c-a)
float edge(const Vec2& a, const Vec2& b, float px, float py)
{
    return (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x);
}

// Liang-Barsky — segment ko rect ke andar kaat do. false = poora bahar.
bool clipSegment(float& x0, float& y0, float& x1, float& y1, float xmin, float ymin,
                 float xmax, float ymax)
{
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    float t0 = 0.0f;
    float t1 = 1.0f;

    const float p[4] = {-dx, dx, -dy, dy};
    const float q[4] = {x0 - xmin, xmax - x0, y0 - ymin, ymax - y0};

    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0.0f) {
            if (q[i] < 0.0f) { return false; }      // is kinare ke bahar
            continue;
        }
        const float t = q[i] / p[i];
        if (p[i] < 0.0f) {
            if (t > t1) { return false; }
            if (t > t0) { t0 = t; }
        } else {
            if (t < t0) { return false; }
            if (t < t1) { t1 = t; }
        }
    }

    const float nx0 = x0 + dx * t0;
    const float ny0 = y0 + dy * t0;
    const float nx1 = x0 + dx * t1;
    const float ny1 = y0 + dy * t1;
    x0 = nx0;
    y0 = ny0;
    x1 = nx1;
    y1 = ny1;
    return true;
}

// Pixel ka centre round: floor(x + 0.5) — lround() nahi, kyunki lround(-0.5) = -1
// deta hai (away from zero) aur clip ke baad x theek -0.5 par baith sakta hai —
// phir kinare wala pixel chhoot jaata tha (Windows par 15 pixel nikle, 16 nahi).
int roundToInt(float value)
{
    // cast se pehle clamp: bahut bade / NaN float ka int cast UB hota hai
    if (!(value == value)) { return 0; }
    if (value < -kCoordLimit) { value = -kCoordLimit; }
    if (value > kCoordLimit) { value = kCoordLimit; }
    return static_cast<int>(std::floor(static_cast<double>(value) + 0.5));
}

// floor/ceil wale float -> int: pehle ±kCoordLimit par clamp (project() bhi
// yahi karta hai, warna bada world coord seedha cast karne par UB ho jaata hai)
int clampToInt(float value)
{
    if (!(value == value)) { return 0; }
    if (value < -kCoordLimit) { value = -kCoordLimit; }
    if (value > kCoordLimit) { value = kCoordLimit; }
    return static_cast<int>(value);
}

} // namespace

// ============================================================
//  CanvasTarget
// ============================================================
void CanvasTarget::clear(Rgba color)
{
    if (canvas_ == nullptr) { return; }
    canvas_->clear(color);
}

void CanvasTarget::putPixel(int x, int y, Rgba color)
{
    if (canvas_ == nullptr || !canvas_->image().inBounds(x, y)) { return; }
    if (color.a == 255) {
        canvas_->setPixel(x, y, color);
        return;
    }
    canvas_->setPixel(x, y, blendOver(canvas_->pixel(x, y), color));
}

Rgba CanvasTarget::getPixel(int x, int y) const
{
    if (canvas_ == nullptr) { return kTransparent; }
    // putPixel() ki tarah yahan bhi bounds check (bahar ka pixel = transparent,
    // warna out-of-range coord par seedha pixel array me read chala jata tha)
    if (!canvas_->image().inBounds(x, y)) { return kTransparent; }
    return canvas_->pixel(x, y);
}

bool CanvasTarget::blitSprite(const Sprite& sprite, int x, int y)
{
    if (canvas_ == nullptr) { return false; }
    return canvas_->blit(sprite, x, y);
}

int CanvasTarget::drawText(const BitmapFont& font, const std::string& text, int x, int y,
                           Rgba color, BitmapFont::Align align)
{
    if (canvas_ == nullptr) { return 0; }
    return font.drawText(*canvas_, text, x, y, color, align);
}

// ============================================================
//  Renderer — target / frame
// ============================================================
Renderer::Renderer(Canvas& canvas) : Renderer()
{
    setTarget(canvas);
}

Renderer::Renderer(RenderTarget& target) : Renderer()
{
    setTarget(target);
}

void Renderer::setTarget(Canvas& canvas)
{
    ownedTarget_ = std::make_unique<CanvasTarget>(canvas);
    target_ = ownedTarget_.get();
    depth_.clear();
    depthWidth_ = 0;
    depthHeight_ = 0;
}

void Renderer::setTarget(RenderTarget& target)
{
    ownedTarget_.reset();
    target_ = &target;
    depth_.clear();
    depthWidth_ = 0;
    depthHeight_ = 0;
}

int Renderer::width() const
{
    return target_ != nullptr ? target_->width() : 0;
}

int Renderer::height() const
{
    return target_ != nullptr ? target_->height() : 0;
}

void Renderer::clear(Rgba color)
{
    if (target_ == nullptr) { return; }
    target_->clear(color);
}

void Renderer::beginFrame(Rgba clearColor)
{
    clear(clearColor);
    stats_.reset();
    clearDepth();
}

void Renderer::resetStats()
{
    stats_.reset();
}

// ============================================================
//  clipping
// ============================================================
void Renderer::setClip(const SpriteRect& rect)
{
    clipActive_ = true;
    clip_ = rect;
}

void Renderer::clearClip()
{
    clipActive_ = false;
    clip_ = SpriteRect();
}

SpriteRect Renderer::activeClip() const
{
    const SpriteRect full(0, 0, width(), height());
    if (!clipActive_) { return full; }

    const int x0 = std::max(full.x, clip_.x);
    const int y0 = std::max(full.y, clip_.y);
    const int x1 = std::min(full.right(), clip_.right());
    const int y1 = std::min(full.bottom(), clip_.bottom());
    if (x1 <= x0 || y1 <= y0) { return SpriteRect(); }
    return SpriteRect(x0, y0, x1 - x0, y1 - y0);
}

// ============================================================
//  Camera2D
// ============================================================
void Renderer::setCamera(const Camera2D& camera)
{
    camera2D_ = camera;
    cameraActive_ = true;
}

void Renderer::clearCamera()
{
    cameraActive_ = false;
}

bool Renderer::resolve2D(float& x, float& y) const
{
    if (target_ == nullptr) { return false; }
    if (!cameraActive_) { return true; }
    const Vec2 screen = camera2D_.worldToScreen(Vec2(x, y));
    x = screen.x;
    y = screen.y;
    return true;
}

// ============================================================
//  pixel likhna
// ============================================================
void Renderer::plot(int x, int y, Rgba color)
{
    if (target_ == nullptr) { return; }
    const SpriteRect clip = activeClip();
    if (x < clip.x || y < clip.y || x >= clip.right() || y >= clip.bottom()) { return; }
    target_->putPixel(x, y, color);
    ++stats_.pixels;
}

void Renderer::plotDepth(int x, int y, float depth, Rgba color)
{
    if (target_ == nullptr || depth_.empty()) { return; }
    const SpriteRect clip = activeClip();
    if (x < clip.x || y < clip.y || x >= clip.right() || y >= clip.bottom()) { return; }

    const std::size_t index = static_cast<std::size_t>(y) * static_cast<std::size_t>(depthWidth_) +
                              static_cast<std::size_t>(x);
    if (index >= depth_.size()) { return; }
    if (!(depth < depth_[index] - kDepthEps)) { return; }      // peeche hai -> chhod do

    depth_[index] = depth;
    target_->putPixel(x, y, color);
    ++stats_.pixels;
}

// ============================================================
//  z-buffer
// ============================================================
void Renderer::ensureDepth()
{
    const int w = width();
    const int h = height();
    if (w <= 0 || h <= 0) {
        depth_.clear();
        depthWidth_ = 0;
        depthHeight_ = 0;
        return;
    }
    if (depthWidth_ == w && depthHeight_ == h &&
        depth_.size() == static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {
        return;
    }
    depth_.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), kNoDepth);
    depthWidth_ = w;
    depthHeight_ = h;
}

void Renderer::clearDepth()
{
    if (depth_.empty()) { return; }
    std::fill(depth_.begin(), depth_.end(), kNoDepth);
}

float Renderer::depthAt(int x, int y) const
{
    if (depth_.empty() || x < 0 || y < 0 || x >= depthWidth_ || y >= depthHeight_) { return 0.0f; }
    const std::size_t index = static_cast<std::size_t>(y) * static_cast<std::size_t>(depthWidth_) +
                              static_cast<std::size_t>(x);
    if (index >= depth_.size()) { return 0.0f; }
    const float value = depth_[index];
    return value >= kNoDepth ? 0.0f : value;
}

// ============================================================
//  3D
// ============================================================
void Renderer::begin3D(const Camera3D& camera)
{
    camera3D_ = camera;
    in3D_ = true;
    ensureDepth();
    clearDepth();
}

void Renderer::end3D()
{
    in3D_ = false;
}

bool Renderer::project(const Mat4& viewProjection, const Vec3& point, Vec2& screen,
                       float& depth) const
{
    const Vec4 clip = viewProjection * Vec4(point.x, point.y, point.z, 1.0f);
    if (!(clip.w > 1e-6f)) { return false; }        // camera ke peeche / bilkul upar

    const float invW = 1.0f / clip.w;
    float sx = (clip.x * invW * 0.5f + 0.5f) * static_cast<float>(width());
    float sy = (1.0f - (clip.y * invW * 0.5f + 0.5f)) * static_cast<float>(height());
    if (!std::isfinite(sx) || !std::isfinite(sy)) { return false; }

    sx = std::max(-kCoordLimit, std::min(kCoordLimit, sx));
    sy = std::max(-kCoordLimit, std::min(kCoordLimit, sy));
    screen.x = sx;
    screen.y = sy;
    depth = clip.w;
    return true;
}

void Renderer::drawTriangle3D(const Vec3& a, const Vec3& b, const Vec3& c, Rgba color)
{
    if (!in3D_) { return; }
    drawTriangle3D(a, b, c, color, camera3D_);
}

void Renderer::drawTriangle3D(const Vec3& a, const Vec3& b, const Vec3& c, Rgba color,
                              const Camera3D& camera)
{
    if (target_ == nullptr) { return; }
    ++stats_.drawCalls;
    ensureDepth();
    if (depth_.empty()) { return; }

    const Mat4 viewProjection = camera.viewProjection();
    Vec2 sa;
    Vec2 sb;
    Vec2 sc;
    float da = 0.0f;
    float db = 0.0f;
    float dc = 0.0f;
    if (!project(viewProjection, a, sa, da)) { return; }
    if (!project(viewProjection, b, sb, db)) { return; }
    if (!project(viewProjection, c, sc, dc)) { return; }

    const float invDepth[3] = {1.0f / da, 1.0f / db, 1.0f / dc};
    rasterize(sa, sb, sc, color, invDepth);
}

// ============================================================
//  rasteriser (2D + 3D dono isi se hote hain)
// ============================================================
void Renderer::rasterize(const Vec2& a, const Vec2& b, const Vec2& c, Rgba color,
                         const float* invDepth)
{
    if (target_ == nullptr) { return; }
    const SpriteRect clip = activeClip();
    if (clip.empty()) { return; }

    Vec2 v0 = a;
    Vec2 v1 = b;
    Vec2 v2 = c;
    float d0 = invDepth != nullptr ? invDepth[0] : 0.0f;
    float d1 = invDepth != nullptr ? invDepth[1] : 0.0f;
    float d2 = invDepth != nullptr ? invDepth[2] : 0.0f;

    float area = edge(v1, v2, v0.x, v0.y);
    if (area < 0.0f) {
        std::swap(v1, v2);
        std::swap(d1, d2);
        area = -area;
    }
    if (!(area > 1e-6f)) { return; }        // degenerate / zero area

    ++stats_.triangles;

    const float minXf = std::min(v0.x, std::min(v1.x, v2.x));
    const float maxXf = std::max(v0.x, std::max(v1.x, v2.x));
    const float minYf = std::min(v0.y, std::min(v1.y, v2.y));
    const float maxYf = std::max(v0.y, std::max(v1.y, v2.y));

    const int x0 = std::max(clip.x, clampToInt(std::floor(minXf)) - 1);
    const int y0 = std::max(clip.y, clampToInt(std::floor(minYf)) - 1);
    const int x1 = std::min(clip.right() - 1, clampToInt(std::ceil(maxXf)) + 1);
    const int y1 = std::min(clip.bottom() - 1, clampToInt(std::ceil(maxYf)) + 1);

    for (int py = y0; py <= y1; ++py) {
        for (int px = x0; px <= x1; ++px) {
            // sample pixel ke coordinate (px, py) par — wahi convention jo
            // fillCircle/fillRect/drawLine use karte hain (pehle +0.5 tha,
            // isliye triangles aadha pixel shift ho jaate the)
            const float fx = static_cast<float>(px);
            const float fy = static_cast<float>(py);

            const float w0 = edge(v1, v2, fx, fy);
            if (w0 < 0.0f) { continue; }
            const float w1 = edge(v2, v0, fx, fy);
            if (w1 < 0.0f) { continue; }
            const float w2 = area - w0 - w1;
            if (w2 < 0.0f) { continue; }

            if (invDepth == nullptr) {
                plot(px, py, color);
                continue;
            }

            const float invW = (w0 * d0 + w1 * d1 + w2 * d2) / area;
            if (!(invW > 0.0f)) { continue; }
            plotDepth(px, py, 1.0f / invW, color);
        }
    }
}

// ============================================================
//  2D primitives
// ============================================================
void Renderer::drawLine(float x0, float y0, float x1, float y1, Rgba color)
{
    if (!resolve2D(x0, y0) || !resolve2D(x1, y1)) { return; }
    ++stats_.drawCalls;

    const SpriteRect clip = activeClip();
    if (clip.empty()) { return; }

    const float xmin = static_cast<float>(clip.x) - 0.5f;
    const float ymin = static_cast<float>(clip.y) - 0.5f;
    const float xmax = static_cast<float>(clip.right()) - 0.5f;
    const float ymax = static_cast<float>(clip.bottom()) - 0.5f;
    if (!clipSegment(x0, y0, x1, y1, xmin, ymin, xmax, ymax)) { return; }

    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float stepsF = std::max(std::fabs(dx), std::fabs(dy));
    const int steps = static_cast<int>(std::ceil(static_cast<double>(stepsF)));
    if (steps <= 0) {
        plot(roundToInt(x0), roundToInt(y0), color);
        return;
    }

    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        plot(roundToInt(x0 + dx * t), roundToInt(y0 + dy * t), color);
    }
}

void Renderer::fillRect(float x, float y, float w, float h, Rgba color)
{
    if (w <= 0.0f || h <= 0.0f) { return; }
    if (target_ == nullptr) { return; }

    // camera ghoom raha hai to rect ek tircha quad banta hai — chaaron corners
    // transform karke do triangles se bharo (pehle sirf 2 corners transform hote
    // the aur axis-aligned box galat size ka ban jaata tha)
    if (cameraActive_ && camera2D_.rotation != 0.0f) {
        const float cornerX[4] = {x, x + w, x + w, x};
        const float cornerY[4] = {y, y, y + h, y + h};
        Vec2 quad[4];
        for (int i = 0; i < 4; ++i) {
            float qx = cornerX[i];
            float qy = cornerY[i];
            if (!resolve2D(qx, qy)) { return; }
            quad[i] = Vec2(qx, qy);
        }
        ++stats_.drawCalls;
        rasterize(quad[0], quad[1], quad[2], color, nullptr);
        rasterize(quad[0], quad[2], quad[3], color, nullptr);
        return;
    }

    float ax = x;
    float ay = y;
    float bx = x + w;
    float by = y + h;
    if (!resolve2D(ax, ay) || !resolve2D(bx, by)) { return; }
    ++stats_.drawCalls;

    if (bx < ax) { std::swap(ax, bx); }
    if (by < ay) { std::swap(ay, by); }

    const SpriteRect clip = activeClip();
    if (clip.empty()) { return; }

    const int x0 = std::max(clip.x, roundToInt(ax));
    const int y0 = std::max(clip.y, roundToInt(ay));
    const int x1 = std::min(clip.right(), roundToInt(bx));
    const int y1 = std::min(clip.bottom(), roundToInt(by));
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            plot(px, py, color);
        }
    }
}

void Renderer::drawRect(float x, float y, float w, float h, Rgba color)
{
    if (w <= 0.0f || h <= 0.0f) { return; }
    drawLine(x, y, x + w, y, color);
    drawLine(x + w, y, x + w, y + h, color);
    drawLine(x + w, y + h, x, y + h, color);
    drawLine(x, y + h, x, y, color);
}

void Renderer::fillCircle(float cx, float cy, float radius, Rgba color)
{
    if (radius <= 0.0f) { return; }
    float wx = cx;
    float wy = cy;
    if (!resolve2D(wx, wy)) { return; }
    ++stats_.drawCalls;

    const float r = cameraActive_ ? radius * camera2D_.zoom : radius;
    if (r <= 0.0f) { return; }

    const SpriteRect clip = activeClip();
    if (clip.empty()) { return; }

    const int x0 = std::max(clip.x, clampToInt(std::floor(wx - r)));
    const int x1 = std::min(clip.right() - 1, clampToInt(std::ceil(wx + r)));
    const int y0 = std::max(clip.y, clampToInt(std::floor(wy - r)));
    const int y1 = std::min(clip.bottom() - 1, clampToInt(std::ceil(wy + r)));

    const float r2 = r * r;
    for (int py = y0; py <= y1; ++py) {
        for (int px = x0; px <= x1; ++px) {
            const float dx = static_cast<float>(px) - wx;
            const float dy = static_cast<float>(py) - wy;
            if (dx * dx + dy * dy <= r2) { plot(px, py, color); }
        }
    }
}

void Renderer::drawCircle(float cx, float cy, float radius, Rgba color)
{
    if (radius <= 0.0f) { return; }
    float wx = cx;
    float wy = cy;
    if (!resolve2D(wx, wy)) { return; }
    ++stats_.drawCalls;

    const float r = cameraActive_ ? radius * camera2D_.zoom : radius;
    if (r <= 0.0f) { return; }

    // bada radius -> steps int me overflow / laakhon iteration se bachao
    int steps = clampToInt(static_cast<float>(std::ceil(static_cast<double>(r) * 8.0)));
    if (steps < 16) { steps = 16; }
    if (steps > 4096) { steps = 4096; }
    for (int i = 0; i < steps; ++i) {
        const float angle = 6.28318530718f * static_cast<float>(i) / static_cast<float>(steps);
        const int px = roundToInt(wx + r * std::cos(angle));
        const int py = roundToInt(wy + r * std::sin(angle));
        plot(px, py, color);
    }
}

void Renderer::drawTriangle(const Vec2& a, const Vec2& b, const Vec2& c, Rgba color)
{
    float ax = a.x;
    float ay = a.y;
    float bx = b.x;
    float by = b.y;
    float cx = c.x;
    float cy = c.y;
    if (!resolve2D(ax, ay) || !resolve2D(bx, by) || !resolve2D(cx, cy)) { return; }
    ++stats_.drawCalls;

    rasterize(Vec2(ax, ay), Vec2(bx, by), Vec2(cx, cy), color, nullptr);
}

// ============================================================
//  sprite + text (clip ke saath)
// ============================================================
void Renderer::ensureScratch(int w, int h)
{
    if (scratch_.width() == w && scratch_.height() == h) { return; }
    scratch_ = Canvas(w, h, kTransparent);
}

bool Renderer::drawSprite(const Sprite& sprite, float x, float y)
{
    if (target_ == nullptr) { return false; }
    ++stats_.drawCalls;
    if (!sprite.valid()) { return false; }

    float px = x;
    float py = y;
    if (!resolve2D(px, py)) { return false; }

    Sprite local = sprite;
    if (cameraActive_) { local.setScale(sprite.scale() * camera2D_.zoom); }
    if (local.scale() <= 0.0f) { return false; }

    const int ix = roundToInt(px);
    const int iy = roundToInt(py);

    if (!clipActive_) {
        const bool drew = target_->blitSprite(local, ix, iy);
        if (drew) { ++stats_.pixels; }
        return drew;
    }

    const SpriteRect clip = activeClip();
    if (clip.empty()) { return false; }

    ensureScratch(clip.w, clip.h);
    scratch_.clear(kTransparent);
    if (!scratch_.blit(local, ix - clip.x, iy - clip.y)) { return false; }

    bool drew = false;
    for (int sy = 0; sy < clip.h; ++sy) {
        for (int sx = 0; sx < clip.w; ++sx) {
            const Rgba p = scratch_.pixel(sx, sy);
            if (p.a == 0) { continue; }
            target_->putPixel(clip.x + sx, clip.y + sy, p);
            ++stats_.pixels;
            drew = true;
        }
    }
    return drew;
}

int Renderer::drawText(const BitmapFont& font, const std::string& text, float x, float y,
                       Rgba color, BitmapFont::Align align)
{
    if (target_ == nullptr) { return 0; }
    ++stats_.drawCalls;

    float px = x;
    float py = y;
    if (!resolve2D(px, py)) { return 0; }
    const int ix = roundToInt(px);
    const int iy = roundToInt(py);

    // camera zoom = text bhi world element jaisa bada/chhota hota hai
    // (drawSprite jaisa hi). 1x par seedha path — koi extra allocation nahi.
    const float zoom = cameraActive_ ? camera2D_.zoom : 1.0f;
    if (zoom > 0.0f && std::fabs(zoom - 1.0f) > 1e-4f) {
        const BitmapFont::TextSize size = font.measureText(text);
        if (size.width <= 0 || size.height <= 0) { return 0; }
        Canvas temp(size.width, size.height, kTransparent);
        const int lines = font.drawText(temp, text, 0, 0, color, BitmapFont::Align::Left);
        if (lines <= 0) { return 0; }

        Sprite glyphs = Sprite::fromImage(temp.toImage());
        glyphs.setScale(zoom);
        int dx = ix;
        if (align == BitmapFont::Align::Center) {
            dx = ix - static_cast<int>(std::lround(static_cast<double>(size.width) * zoom * 0.5));
        } else if (align == BitmapFont::Align::Right) {
            dx = ix - static_cast<int>(std::lround(static_cast<double>(size.width) * zoom));
        }

        if (!clipActive_) {
            const bool drew = target_->blitSprite(glyphs, dx, iy);
            if (drew) { ++stats_.pixels; }
            return drew ? lines : 0;
        }

        const SpriteRect clip = activeClip();
        if (clip.empty()) { return 0; }
        ensureScratch(clip.w, clip.h);
        scratch_.clear(kTransparent);
        if (!scratch_.blit(glyphs, dx - clip.x, iy - clip.y)) { return 0; }
        for (int sy = 0; sy < clip.h; ++sy) {
            for (int sx = 0; sx < clip.w; ++sx) {
                const Rgba p = scratch_.pixel(sx, sy);
                if (p.a == 0) { continue; }
                target_->putPixel(clip.x + sx, clip.y + sy, p);
                ++stats_.pixels;
            }
        }
        return lines;
    }

    if (!clipActive_) {
        return target_->drawText(font, text, ix, iy, color, align);
    }

    const SpriteRect clip = activeClip();
    if (clip.empty()) { return 0; }

    ensureScratch(clip.w, clip.h);
    scratch_.clear(kTransparent);
    const int lines = font.drawText(scratch_, text, ix - clip.x, iy - clip.y, color, align);

    for (int sy = 0; sy < clip.h; ++sy) {
        for (int sx = 0; sx < clip.w; ++sx) {
            const Rgba p = scratch_.pixel(sx, sy);
            if (p.a == 0) { continue; }
            target_->putPixel(clip.x + sx, clip.y + sy, p);
            ++stats_.pixels;
        }
    }
    return lines;
}

} // namespace nova
