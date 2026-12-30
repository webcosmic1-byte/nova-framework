// ============================================================
//  nova::Game sprite — implementation
// ============================================================

#include <nova/Game/Sprite.hpp>

#include <nova/Json/Json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace nova {

namespace {

// ek channel ko tint se multiply (0..255 me, round ke saath)
std::uint8_t scaleChannel(std::uint8_t value, std::uint8_t factor)
{
    return static_cast<std::uint8_t>((static_cast<int>(value) * factor + 127) / 255);
}

std::uint8_t clampByte(int value)
{
    if (value < 0) { return 0; }
    if (value > 255) { return 255; }
    return static_cast<std::uint8_t>(value);
}

// do rect ka intersection
SpriteRect intersectRect(const SpriteRect& a, const SpriteRect& b)
{
    const int x0 = std::max(a.x, b.x);
    const int y0 = std::max(a.y, b.y);
    const int x1 = std::min(a.right(), b.right());
    const int y1 = std::min(a.bottom(), b.bottom());
    if (x1 <= x0 || y1 <= y0) { return SpriteRect(); }
    return SpriteRect(x0, y0, x1 - x0, y1 - y0);
}

// ---- PPM (P6) header padhne ka chhota parser ----
struct PpmCursor {
    const std::vector<std::uint8_t>& bytes;
    std::size_t pos = 0;

    bool skipSpace()
    {
        bool skipped = false;
        while (pos < bytes.size()) {
            const std::uint8_t c = bytes[pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') {
                ++pos;
                skipped = true;
            } else if (c == '#') {
                // comment line: line ke ant tak
                while (pos < bytes.size() && bytes[pos] != '\n') { ++pos; }
                skipped = true;
            } else {
                break;
            }
        }
        return skipped;
    }

    bool nextInt(int& out)
    {
        skipSpace();
        if (pos >= bytes.size()) { return false; }
        if (bytes[pos] < '0' || bytes[pos] > '9') { return false; }
        int value = 0;
        while (pos < bytes.size() && bytes[pos] >= '0' && bytes[pos] <= '9') {
            value = value * 10 + static_cast<int>(bytes[pos] - '0');
            if (value > 100000000) { return false; }
            ++pos;
        }
        out = value;
        return true;
    }
};

} // namespace

// ============================================================
//  blendOver — "source over" (alpha compositing)
// ============================================================
Rgba blendOver(Rgba dst, Rgba src)
{
    if (src.a == 0) { return dst; }
    if (src.a == 255 || dst.a == 0) { return src; }

    const int sa = static_cast<int>(src.a);
    const int da = static_cast<int>(dst.a);

    // outA = sa + da * (255 - sa) / 255  (0..255)
    const int outA = (sa * 255 + da * (255 - sa) + 127) / 255;
    if (outA <= 0) { return Rgba(0, 0, 0, 0); }

    const long long den = static_cast<long long>(outA) * 255;
    auto mix = [&](int sc, int dc) -> std::uint8_t {
        const long long num = static_cast<long long>(sc) * sa * 255 +
                              static_cast<long long>(dc) * da * (255 - sa);
        return clampByte(static_cast<int>((num + den / 2) / den));
    };

    return Rgba(mix(src.r, dst.r), mix(src.g, dst.g), mix(src.b, dst.b),
                clampByte(outA));
}

// ============================================================
//  Image
// ============================================================
Image::Image(int width, int height, Rgba fillColor)
{
    width_ = std::max(0, width);
    height_ = std::max(0, height);
    pixels_.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4u,
                   static_cast<std::uint8_t>(0));
    if (!empty()) { fill(fillColor); }
}

Image Image::fromSize(int width, int height, Rgba fillColor)
{
    return Image(width, height, fillColor);
}

Image Image::fromRGBA(int width, int height, const std::vector<std::uint8_t>& rgba)
{
    Image image;
    if (width <= 0 || height <= 0) { return image; }
    const std::size_t need = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    if (rgba.size() < need) { return image; }
    image.width_ = width;
    image.height_ = height;
    image.pixels_.assign(rgba.begin(), rgba.begin() + static_cast<std::ptrdiff_t>(need));
    return image;
}

Image Image::fromPPM(const std::vector<std::uint8_t>& bytes, std::string* error)
{
    Image image;
    if (!image.loadPPM(bytes)) {
        if (error != nullptr) { *error = image.lastError(); }
        return Image();
    }
    return image;
}

Rgba Image::pixel(int x, int y) const
{
    if (!inBounds(x, y)) { return Rgba(0, 0, 0, 0); }
    const std::size_t index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                               static_cast<std::size_t>(x)) * 4u;
    return Rgba(pixels_[index], pixels_[index + 1], pixels_[index + 2], pixels_[index + 3]);
}

void Image::setPixel(int x, int y, Rgba color)
{
    if (!inBounds(x, y)) { return; }
    const std::size_t index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                               static_cast<std::size_t>(x)) * 4u;
    pixels_[index] = color.r;
    pixels_[index + 1] = color.g;
    pixels_[index + 2] = color.b;
    pixels_[index + 3] = color.a;
}

void Image::fill(Rgba color)
{
    for (std::size_t i = 0; i + 3 < pixels_.size(); i += 4) {
        pixels_[i] = color.r;
        pixels_[i + 1] = color.g;
        pixels_[i + 2] = color.b;
        pixels_[i + 3] = color.a;
    }
}

Image Image::subImage(int x, int y, int w, int h) const
{
    Image out;
    if (empty() || w <= 0 || h <= 0) { return out; }
    const SpriteRect clipped =
        intersectRect(SpriteRect(x, y, w, h), SpriteRect(0, 0, width_, height_));
    if (clipped.empty()) { return out; }

    out.width_ = clipped.w;
    out.height_ = clipped.h;
    out.pixels_.assign(static_cast<std::size_t>(clipped.w) *
                           static_cast<std::size_t>(clipped.h) * 4u,
                       static_cast<std::uint8_t>(0));
    for (int row = 0; row < clipped.h; ++row) {
        const std::size_t srcIndex =
            (static_cast<std::size_t>(clipped.y + row) * static_cast<std::size_t>(width_) +
             static_cast<std::size_t>(clipped.x)) * 4u;
        const std::size_t dstIndex =
            static_cast<std::size_t>(row) * static_cast<std::size_t>(clipped.w) * 4u;
        std::memcpy(out.pixels_.data() + dstIndex, pixels_.data() + srcIndex,
                    static_cast<std::size_t>(clipped.w) * 4u);
    }
    return out;
}

bool Image::loadPPM(const std::vector<std::uint8_t>& bytes)
{
    lastError_.clear();
    width_ = 0;
    height_ = 0;
    pixels_.clear();

    PpmCursor cursor{bytes, 0};
    if (bytes.size() < 2 || bytes[0] != 'P' || bytes[1] != '6') {
        lastError_ = "PPM: magic 'P6' nahi mila";
        return false;
    }
    cursor.pos = 2;

    int w = 0;
    int h = 0;
    int maxValue = 0;
    if (!cursor.nextInt(w) || !cursor.nextInt(h) || !cursor.nextInt(maxValue)) {
        lastError_ = "PPM: header adhoora hai (width / height / maxval)";
        return false;
    }
    if (w <= 0 || h <= 0) {
        lastError_ = "PPM: width ya height <= 0";
        return false;
    }
    if (maxValue != 255) {
        lastError_ = "PPM: maxval sirf 255 support hai";
        return false;
    }
    // maxval ke baad ek hi whitespace byte hota hai, phir seedha pixel data
    if (cursor.pos >= bytes.size()) {
        lastError_ = "PPM: pixel data hi nahi hai";
        return false;
    }
    ++cursor.pos;

    const std::size_t need = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3u;
    if (bytes.size() - cursor.pos < need) {
        lastError_ = "PPM: pixel data chhota hai";
        return false;
    }

    width_ = w;
    height_ = h;
    pixels_.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u,
                   static_cast<std::uint8_t>(255));
    for (std::size_t i = 0; i < static_cast<std::size_t>(w) * static_cast<std::size_t>(h); ++i) {
        pixels_[i * 4u + 0] = bytes[cursor.pos + i * 3u + 0];
        pixels_[i * 4u + 1] = bytes[cursor.pos + i * 3u + 1];
        pixels_[i * 4u + 2] = bytes[cursor.pos + i * 3u + 2];
        pixels_[i * 4u + 3] = 255;
    }
    return true;
}

// ============================================================
//  Sprite
// ============================================================
Sprite::Sprite(const Image& image)
    : image_(std::make_shared<const Image>(image)),
      source_(0, 0, image.width(), image.height())
{
}

Sprite::Sprite(std::shared_ptr<const Image> image) : image_(std::move(image))
{
    if (image_ != nullptr) {
        source_ = SpriteRect(0, 0, image_->width(), image_->height());
    }
}

Sprite::Sprite(std::shared_ptr<const Image> image, const SpriteRect& source)
    : image_(std::move(image)), source_(source)
{
}

Sprite Sprite::fromImage(const Image& image)
{
    return Sprite(image);
}

Sprite Sprite::fromRegion(const Image& image, const SpriteRect& source)
{
    return Sprite(std::make_shared<const Image>(image), source);
}

Sprite Sprite::fromRegion(std::shared_ptr<const Image> image, const SpriteRect& source)
{
    return Sprite(std::move(image), source);
}

void Sprite::setSource(const SpriteRect& source)
{
    source_ = source;
}

SpriteRect Sprite::clippedSource() const
{
    if (image_ == nullptr || image_->empty()) { return SpriteRect(); }
    return intersectRect(source_, SpriteRect(0, 0, image_->width(), image_->height()));
}

bool Sprite::valid() const
{
    return hasImage() && !clippedSource().empty();
}

void Sprite::setFlip(bool flipX, bool flipY)
{
    flipX_ = flipX;
    flipY_ = flipY;
}

void Sprite::setOrigin(int x, int y)
{
    originX_ = x;
    originY_ = y;
}

void Sprite::setScale(float scale)
{
    if (std::isnan(scale) || scale <= 0.0f) {
        scale_ = 0.0f;
        return;
    }
    scale_ = scale;
}

int Sprite::drawnWidth() const
{
    if (scale_ <= 0.0f) { return 0; }
    const int w = clippedSource().w;
    if (w <= 0) { return 0; }
    return std::max(1, static_cast<int>(std::lround(static_cast<double>(w) * scale_)));
}

int Sprite::drawnHeight() const
{
    if (scale_ <= 0.0f) { return 0; }
    const int h = clippedSource().h;
    if (h <= 0) { return 0; }
    return std::max(1, static_cast<int>(std::lround(static_cast<double>(h) * scale_)));
}

// ============================================================
//  Canvas
// ============================================================
Canvas::Canvas(int width, int height, Rgba fillColor) : image_(width, height, fillColor)
{
}

void Canvas::fillRect(int x, int y, int w, int h, Rgba color)
{
    if (w <= 0 || h <= 0 || empty()) { return; }
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(width(), x + w);
    const int y1 = std::min(height(), y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            if (color.a == 255) {
                image_.setPixel(px, py, color);
            } else {
                image_.setPixel(px, py, blendOver(image_.pixel(px, py), color));
            }
        }
    }
}

bool Canvas::blit(const Sprite& sprite, int x, int y)
{
    if (empty() || !sprite.hasImage()) { return false; }
    const SpriteRect source = sprite.clippedSource();
    if (source.empty()) { return false; }

    const int dw = sprite.drawnWidth();
    const int dh = sprite.drawnHeight();
    if (dw <= 0 || dh <= 0) { return false; }

    const float scale = sprite.scale();
    const int destX = x - static_cast<int>(std::lround(sprite.originX() * scale));
    const int destY = y - static_cast<int>(std::lround(sprite.originY() * scale));

    const Image& sheet = *sprite.image();
    const Rgba tint = sprite.tint();
    const bool tinted = tint != kWhite;
    bool drew = false;

    // sirf canvas ke andar wala hissa
    const int dxBegin = std::max(0, -destX);
    const int dxEnd = std::min(dw, width() - destX);
    const int dyBegin = std::max(0, -destY);
    const int dyEnd = std::min(dh, height() - destY);

    for (int dy = dyBegin; dy < dyEnd; ++dy) {
        int sy = static_cast<int>((static_cast<long long>(dy) * source.h) / dh);
        if (sy >= source.h) { sy = source.h - 1; }
        if (sprite.flipY()) { sy = source.h - 1 - sy; }
        for (int dx = dxBegin; dx < dxEnd; ++dx) {
            int sx = static_cast<int>((static_cast<long long>(dx) * source.w) / dw);
            if (sx >= source.w) { sx = source.w - 1; }
            if (sprite.flipX()) { sx = source.w - 1 - sx; }

            Rgba color = sheet.pixel(source.x + sx, source.y + sy);
            if (tinted) {
                color.r = scaleChannel(color.r, tint.r);
                color.g = scaleChannel(color.g, tint.g);
                color.b = scaleChannel(color.b, tint.b);
                color.a = scaleChannel(color.a, tint.a);
            }
            if (color.a == 0) { continue; }

            const int cx = destX + dx;
            const int cy = destY + dy;
            image_.setPixel(cx, cy, blendOver(image_.pixel(cx, cy), color));
            drew = true;
        }
    }
    return drew;
}

bool Canvas::blitImage(const Image& image, int x, int y)
{
    if (image.empty()) { return false; }
    Sprite sprite(image);
    return blit(sprite, x, y);
}

// ============================================================
//  SpriteAtlas
// ============================================================
const Image& SpriteAtlas::emptyImage()
{
    static const Image kEmpty;
    return kEmpty;
}

SpriteAtlas::SpriteAtlas(const Image& image) : image_(std::make_shared<const Image>(image))
{
}

SpriteAtlas SpriteAtlas::fromGrid(const Image& image, int cellWidth, int cellHeight,
                                  const std::string& prefix)
{
    SpriteAtlas atlas(image);
    if (image.empty() || cellWidth <= 0 || cellHeight <= 0) { return atlas; }

    const int columns = image.width() / cellWidth;
    const int rows = image.height() / cellHeight;
    int index = 0;
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const SpriteRect rect(column * cellWidth, row * cellHeight, cellWidth, cellHeight);
            atlas.addRegion(prefix + std::to_string(index), rect);
            ++index;
        }
    }
    return atlas;
}

bool SpriteAtlas::addRegion(const std::string& name, const SpriteRect& rect)
{
    if (name.empty() || rect.empty()) { return false; }
    const int index = regionIndex(name);
    if (index >= 0) {
        rects_[static_cast<std::size_t>(index)] = rect;      // purana naam -> rect badal do
        return true;
    }
    names_.push_back(name);
    rects_.push_back(rect);
    return true;
}

bool SpriteAtlas::addRegion(const std::string& name, int x, int y, int w, int h)
{
    return addRegion(name, SpriteRect(x, y, w, h));
}

bool SpriteAtlas::removeRegion(const std::string& name)
{
    const int index = regionIndex(name);
    if (index < 0) { return false; }
    names_.erase(names_.begin() + index);
    rects_.erase(rects_.begin() + index);
    return true;
}

void SpriteAtlas::clearRegions()
{
    names_.clear();
    rects_.clear();
}

int SpriteAtlas::regionIndex(const std::string& name) const
{
    for (std::size_t i = 0; i < names_.size(); ++i) {
        if (names_[i] == name) { return static_cast<int>(i); }
    }
    return -1;
}

bool SpriteAtlas::hasRegion(const std::string& name) const
{
    return regionIndex(name) >= 0;
}

SpriteRect SpriteAtlas::region(const std::string& name) const
{
    const int index = regionIndex(name);
    if (index < 0) { return SpriteRect(); }
    return rects_[static_cast<std::size_t>(index)];
}

std::string SpriteAtlas::regionName(int index) const
{
    if (index < 0 || static_cast<std::size_t>(index) >= names_.size()) { return std::string(); }
    return names_[static_cast<std::size_t>(index)];
}

Sprite SpriteAtlas::sprite(const std::string& name) const
{
    const int index = regionIndex(name);
    if (index < 0 || image_ == nullptr || image_->empty()) { return Sprite(); }
    // sheet ka wahi ek shared pointer — poori image ki copy nahi hoti
    return Sprite::fromRegion(image_, rects_[static_cast<std::size_t>(index)]);
}

Sprite SpriteAtlas::sprite(const std::string& name, Rgba tint) const
{
    Sprite result = sprite(name);
    result.setTint(tint);
    return result;
}

bool SpriteAtlas::loadJson(const std::string& jsonText)
{
    lastError_.clear();

    Json root;
    if (!Json::tryParse(jsonText, root)) {
        lastError_ = "JSON parse nahi hua";
        return false;
    }
    if (!root.isObject()) {
        lastError_ = "JSON root object hona chahiye";
        return false;
    }

    // "regions" ya "frames" — object (naam -> rect) ya array ([{name, x, y, w, h}])
    // (dono ko function scope me rakhna zaroori hai — container inhi me se ek par point karta hai)
    Json regionsValue = root["regions"];
    Json framesValue = root["frames"];
    const Json* container = nullptr;
    if (regionsValue.isObject() || regionsValue.isArray()) {
        container = &regionsValue;
    } else if (framesValue.isObject() || framesValue.isArray()) {
        container = &framesValue;
    }
    if (container == nullptr) {
        lastError_ = "JSON me 'regions' ya 'frames' nahi mila";
        return false;
    }

    struct Parsed {
        std::string name;
        SpriteRect rect;
    };
    std::vector<Parsed> parsed;

    auto readRect = [this](const Json& node, SpriteRect& out) -> bool {
        if (!node.isObject()) {
            lastError_ = "region object hona chahiye";
            return false;
        }
        const Json x = node["x"];
        const Json y = node["y"];
        const Json w = node["w"];
        const Json h = node["h"];
        if (!x.isNumber() || !y.isNumber() || !w.isNumber() || !h.isNumber()) {
            lastError_ = "region me x/y/w/h numbers hone chahiye";
            return false;
        }
        out = SpriteRect(x.toInt(), y.toInt(), w.toInt(), h.toInt());
        if (out.empty()) {
            lastError_ = "region khaali hai (w ya h <= 0)";
            return false;
        }
        return true;
    };

    if (container->isObject()) {
        for (const auto& item : container->items()) {
            Parsed entry;
            entry.name = item.first;
            if (!readRect(item.second, entry.rect)) { return false; }
            parsed.push_back(entry);
        }
    } else {
        for (std::size_t i = 0; i < container->size(); ++i) {
            const Json node = (*container)[i];
            if (!node.isObject()) {
                lastError_ = "frames ka element object hona chahiye";
                return false;
            }
            const Json nameValue = node["name"];
            if (!nameValue.isString()) {
                lastError_ = "frame me 'name' string chahiye";
                return false;
            }
            Parsed entry;
            entry.name = nameValue.asString();
            if (!readRect(node, entry.rect)) { return false; }
            parsed.push_back(entry);
        }
    }

    if (parsed.empty()) {
        lastError_ = "JSON me ek bhi region nahi hai";
        return false;
    }

    for (const Parsed& entry : parsed) {
        addRegion(entry.name, entry.rect);
    }
    return true;
}

// ============================================================
//  SpriteAnimation
// ============================================================
SpriteAnimation::SpriteAnimation(float fps, bool loop) : fps_(fps > 0.0f ? fps : 0.0f), loop_(loop)
{
}

bool SpriteAnimation::addFrame(const Sprite& sprite)
{
    if (!sprite.valid()) { return false; }
    frames_.push_back(sprite);
    return true;
}

bool SpriteAnimation::addFrame(const SpriteAtlas& atlas, const std::string& region)
{
    return addFrame(atlas.sprite(region));
}

void SpriteAnimation::clearFrames()
{
    frames_.clear();
    time_ = 0.0f;
    finished_ = false;
    playing_ = false;
}

const Sprite& SpriteAnimation::frame(int index) const
{
    static const Sprite emptySprite;
    if (index < 0 || static_cast<std::size_t>(index) >= frames_.size()) { return emptySprite; }
    return frames_[static_cast<std::size_t>(index)];
}

void SpriteAnimation::setFps(float fps)
{
    fps_ = (fps > 0.0f && !std::isnan(fps)) ? fps : 0.0f;
}

void SpriteAnimation::play()
{
    if (finished_) {
        time_ = 0.0f;
        finished_ = false;
    }
    playing_ = true;
}

void SpriteAnimation::stop()
{
    playing_ = false;
}

void SpriteAnimation::restart()
{
    time_ = 0.0f;
    finished_ = false;
    playing_ = true;
}

float SpriteAnimation::duration() const
{
    if (frames_.empty() || fps_ <= 0.0f) { return 0.0f; }
    return static_cast<float>(frames_.size()) / fps_;
}

void SpriteAnimation::update(float dt)
{
    if (!playing_ || frames_.empty() || fps_ <= 0.0f || !(dt > 0.0f)) { return; }

    time_ += dt;
    const float total = duration();
    if (total <= 0.0f) { return; }

    if (loop_) {
        if (time_ >= total) { time_ = std::fmod(time_, total); }
    } else if (time_ >= total) {
        time_ = total;
        finished_ = true;
        playing_ = false;
    }
}

int SpriteAnimation::currentFrame() const
{
    if (frames_.empty()) { return -1; }
    if (fps_ <= 0.0f) { return 0; }

    const int count = static_cast<int>(frames_.size());
    long long index = static_cast<long long>(time_ * fps_);
    if (index < 0) { index = 0; }
    if (loop_) {
        index %= count;
    } else if (index >= count) {
        index = count - 1;
    }
    return static_cast<int>(index);
}

SpriteRect SpriteAnimation::currentRegion() const
{
    const int index = currentFrame();
    if (index < 0) { return SpriteRect(); }
    return frame(index).source();
}

const Sprite& SpriteAnimation::currentSprite() const
{
    return frame(currentFrame());
}

} // namespace nova
