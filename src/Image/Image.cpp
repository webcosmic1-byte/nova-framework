// ============================================================
//  nova::Image — core (pixel access, operations, codec dispatch)
// ============================================================

#include <nova/Image/Image.hpp>

#include <nova/Encoding/Base64.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/Storage/ImageInfo.hpp>

#include "ImageCodec.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace nova {

namespace {

// double -> 0..255, round karke clamp
std::uint8_t clampByte(double value)
{
    if (value <= 0.0) return 0;
    if (value >= 255.0) return 255;
    return static_cast<std::uint8_t>(value + 0.5);
}

int clampInt(int value, int lo, int hi)
{
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

} // namespace

// ------------------------------------------------------------
//  construction / pixel access
// ------------------------------------------------------------

Image::Image(int w, int h) : Image(w, h, Color{}) {}

Image::Image(int w, int h, Color fillColor)
    : width(w), height(h), channels(4)
{
    if (w < 0 || h < 0) throw ImageError("Image: width/height negative nahi ho sakta");
    if (w == 0 || h == 0) {
        width = 0;
        height = 0;
        return;
    }
    pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u, 0);
    fill(fillColor);
}

void Image::fill(Color c)
{
    if (empty()) return;
    for (std::size_t i = 0; i < pixelCount(); ++i) {
        pixels[i * 4 + 0] = c.r;
        pixels[i * 4 + 1] = c.g;
        pixels[i * 4 + 2] = c.b;
        pixels[i * 4 + 3] = c.a;
    }
}

Image::Color Image::getPixel(int x, int y) const
{
    if (x < 0 || y < 0 || x >= width || y >= height) {
        throw ImageError("Image::getPixel: (x, y) image ke bahar hai");
    }
    const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                           static_cast<std::size_t>(x)) * 4u;
    return Color{pixels[i], pixels[i + 1], pixels[i + 2], pixels[i + 3]};
}

void Image::setPixel(int x, int y, Color c)
{
    if (x < 0 || y < 0 || x >= width || y >= height) {
        throw ImageError("Image::setPixel: (x, y) image ke bahar hai");
    }
    const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                           static_cast<std::size_t>(x)) * 4u;
    pixels[i] = c.r;
    pixels[i + 1] = c.g;
    pixels[i + 2] = c.b;
    pixels[i + 3] = c.a;
}

Image::Color Image::getPixelClamped(int x, int y) const
{
    if (empty()) return Color{};
    return getPixel(clampInt(x, 0, width - 1), clampInt(y, 0, height - 1));
}

// ------------------------------------------------------------
//  operations — sab naya Image dete hain
// ------------------------------------------------------------

Image Image::resize(int newW, int newH) const
{
    if (empty()) throw ImageError("Image::resize: image khali hai");
    if (newW <= 0 || newH <= 0) throw ImageError("Image::resize: naye dimensions galat hain");

    if (newW == width && newH == height) {
        Image same = *this;
        return same;
    }

    Image out(newW, newH);
    const double scaleX = static_cast<double>(width) / static_cast<double>(newW);
    const double scaleY = static_cast<double>(height) / static_cast<double>(newH);

    for (int y = 0; y < newH; ++y) {
        // pixel centre par sample karte hain (0.5 shift) — isse edges saaf rehte hain
        const double sy = (static_cast<double>(y) + 0.5) * scaleY - 0.5;
        const int y0 = static_cast<int>(std::floor(sy));
        const double fy = sy - static_cast<double>(y0);
        const int y1 = clampInt(y0 + 1, 0, height - 1);
        const int cy0 = clampInt(y0, 0, height - 1);

        for (int x = 0; x < newW; ++x) {
            const double sx = (static_cast<double>(x) + 0.5) * scaleX - 0.5;
            const int x0 = static_cast<int>(std::floor(sx));
            const double fx = sx - static_cast<double>(x0);
            const int x1 = clampInt(x0 + 1, 0, width - 1);
            const int cx0 = clampInt(x0, 0, width - 1);

            const Color c00 = getPixel(cx0, cy0);
            const Color c10 = getPixel(x1, cy0);
            const Color c01 = getPixel(cx0, y1);
            const Color c11 = getPixel(x1, y1);

            const std::uint8_t ch00[4] = {c00.r, c00.g, c00.b, c00.a};
            const std::uint8_t ch10[4] = {c10.r, c10.g, c10.b, c10.a};
            const std::uint8_t ch01[4] = {c01.r, c01.g, c01.b, c01.a};
            const std::uint8_t ch11[4] = {c11.r, c11.g, c11.b, c11.a};

            std::uint8_t mixed[4] = {0, 0, 0, 0};
            for (int c = 0; c < 4; ++c) {
                const double top = ch00[c] * (1.0 - fx) + ch10[c] * fx;
                const double bottom = ch01[c] * (1.0 - fx) + ch11[c] * fx;
                mixed[c] = clampByte(top * (1.0 - fy) + bottom * fy);
            }
            out.setPixel(x, y, Color{mixed[0], mixed[1], mixed[2], mixed[3]});
        }
    }
    return out;
}

Image Image::crop(int x, int y, int w, int h) const
{
    if (empty()) throw ImageError("Image::crop: image khali hai");
    if (w <= 0 || h <= 0) throw ImageError("Image::crop: width/height 0 se bada chahiye");

    // bounds clip — bahar ka hissa safed/pardarshi rehta hai
    const int x0 = clampInt(x, 0, width);
    const int y0 = clampInt(y, 0, height);
    const int x1 = clampInt(x + w, 0, width);
    const int y1 = clampInt(y + h, 0, height);
    if (x1 <= x0 || y1 <= y0) throw ImageError("Image::crop: crop area image ke andar nahi hai");

    Image out(x1 - x0, y1 - y0);
    for (int yy = y0; yy < y1; ++yy) {
        for (int xx = x0; xx < x1; ++xx) {
            out.setPixel(xx - x0, yy - y0, getPixel(xx, yy));
        }
    }
    return out;
}

Image Image::thumbnail(int maxW, int maxH) const
{
    if (empty()) throw ImageError("Image::thumbnail: image khali hai");
    if (maxW <= 0 || maxH <= 0) throw ImageError("Image::thumbnail: maxW/maxH galat hain");

    const double sx = static_cast<double>(maxW) / static_cast<double>(width);
    const double sy = static_cast<double>(maxH) / static_cast<double>(height);
    double scale = std::min(sx, sy);
    if (scale > 1.0) scale = 1.0;   // chhote image ko bada nahi karte

    int newW = static_cast<int>(std::floor(width * scale + 0.5));
    int newH = static_cast<int>(std::floor(height * scale + 0.5));
    if (newW < 1) newW = 1;
    if (newH < 1) newH = 1;
    return resize(newW, newH);
}

Image Image::rotate90() const
{
    if (empty()) throw ImageError("Image::rotate90: image khali hai");
    Image out(height, width);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            // clockwise: in(x, y) -> out(height - 1 - y, x)
            out.setPixel(height - 1 - y, x, getPixel(x, y));
        }
    }
    return out;
}

Image Image::flipH() const
{
    if (empty()) throw ImageError("Image::flipH: image khali hai");
    Image out(width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) out.setPixel(width - 1 - x, y, getPixel(x, y));
    }
    return out;
}

Image Image::flipV() const
{
    if (empty()) throw ImageError("Image::flipV: image khali hai");
    Image out(width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) out.setPixel(x, height - 1 - y, getPixel(x, y));
    }
    return out;
}

Image Image::grayscale() const
{
    if (empty()) throw ImageError("Image::grayscale: image khali hai");
    Image out(width, height);
    for (std::size_t i = 0; i < pixelCount(); ++i) {
        const double lum = 0.299 * pixels[i * 4 + 0] + 0.587 * pixels[i * 4 + 1] + 0.114 * pixels[i * 4 + 2];
        const std::uint8_t v = clampByte(lum);
        out.pixels[i * 4 + 0] = v;
        out.pixels[i * 4 + 1] = v;
        out.pixels[i * 4 + 2] = v;
        out.pixels[i * 4 + 3] = pixels[i * 4 + 3];
    }
    return out;
}

Image Image::blur(int radius) const
{
    if (empty()) throw ImageError("Image::blur: image khali hai");
    if (radius <= 0) return *this;
    if (radius > 64) radius = 64;   // bahut bada box blur = khali image, bekaar

    Image out(width, height);
    const int span = radius * 2 + 1;
    const int total = span * span;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int sum[4] = {0, 0, 0, 0};
            for (int dy = -radius; dy <= radius; ++dy) {
                for (int dx = -radius; dx <= radius; ++dx) {
                    const Color c = getPixelClamped(x + dx, y + dy);
                    sum[0] += c.r;
                    sum[1] += c.g;
                    sum[2] += c.b;
                    sum[3] += c.a;
                }
            }
            out.setPixel(x, y,
                         Color{static_cast<std::uint8_t>((sum[0] + total / 2) / total),
                               static_cast<std::uint8_t>((sum[1] + total / 2) / total),
                               static_cast<std::uint8_t>((sum[2] + total / 2) / total),
                               static_cast<std::uint8_t>((sum[3] + total / 2) / total)});
        }
    }
    return out;
}

// ------------------------------------------------------------
//  in-place: paste / blend
// ------------------------------------------------------------

void Image::paste(const Image& src, int x, int y)
{
    blend(src, x, y, 1.0);
}

void Image::blend(const Image& src, int x, int y, double opacity)
{
    if (empty()) throw ImageError("Image::blend: target image khali hai");
    if (src.empty()) return;
    if (opacity < 0.0) opacity = 0.0;
    if (opacity > 1.0) opacity = 1.0;

    for (int sy = 0; sy < src.height; ++sy) {
        const int dy = y + sy;
        if (dy < 0 || dy >= height) continue;
        for (int sx = 0; sx < src.width; ++sx) {
            const int dx = x + sx;
            if (dx < 0 || dx >= width) continue;

            const Color s = src.getPixel(sx, sy);
            const double sa = (static_cast<double>(s.a) / 255.0) * opacity;
            if (sa <= 0.0) continue;

            const Color d = getPixel(dx, dy);
            const double da = static_cast<double>(d.a) / 255.0;
            const double outA = sa + da * (1.0 - sa);

            if (outA <= 0.0) {
                setPixel(dx, dy, Color{0, 0, 0, 0});
                continue;
            }
            const double r = (s.r * sa + d.r * da * (1.0 - sa)) / outA;
            const double g = (s.g * sa + d.g * da * (1.0 - sa)) / outA;
            const double b = (s.b * sa + d.b * da * (1.0 - sa)) / outA;
            setPixel(dx, dy, Color{clampByte(r), clampByte(g), clampByte(b), clampByte(outA * 255.0)});
        }
    }
}

// ------------------------------------------------------------
//  codecs
// ------------------------------------------------------------

std::string Image::toPng() const
{
    if (empty()) throw ImageError("Image::toPng: image khali hai");
    return image_detail::encodePng(*this);
}

std::string Image::toBmp() const
{
    if (empty()) throw ImageError("Image::toBmp: image khali hai");
    return image_detail::encodeBmp(*this);
}

std::string Image::toPpm() const
{
    if (empty()) throw ImageError("Image::toPpm: image khali hai");
    return image_detail::encodePpm(*this);
}

std::string Image::toJpeg(int quality) const
{
    if (empty()) throw ImageError("Image::toJpeg: image khali hai");
    return image_detail::encodeJpeg(*this, quality);
}

Image Image::load(const std::string& bytes)
{
    if (bytes.empty()) throw ImageError("Image::load: data khali hai");

    // pehle repo ka hi format sniffer — PNG / JPEG wahi se pehchante hain
    const Storage::ImageInfo info = Storage::ImageInfo::detect(bytes);

    if (info.format == Storage::ImageFormat::Png) return image_detail::decodePng(bytes);
    if (info.format == Storage::ImageFormat::Jpeg) {
        throw ImageError("Image::load: JPEG padhna support nahi hai (JPEG sirf likh sakte hain)");
    }

    // BMP ka magic "BM", PPM ka "P3"/"P6"
    if (bytes.size() >= 2 && bytes[0] == 'B' && bytes[1] == 'M') return image_detail::decodeBmp(bytes);
    if (bytes.size() >= 2 && bytes[0] == 'P' && (bytes[1] == '6' || bytes[1] == '3')) {
        return image_detail::decodePpm(bytes);
    }

    throw ImageError("Image::load: format pehchana nahi gaya (PNG / BMP / PPM chalta hai)");
}

Image Image::load(const std::vector<std::uint8_t>& bytes)
{
    return load(std::string(bytes.begin(), bytes.end()));
}

Image Image::loadFile(const std::string& path)
{
    const std::vector<std::uint8_t> data = FileSystem::readBytes(path);
    return load(data);
}

bool Image::savePng(const std::string& path) const
{
    const std::string bytes = toPng();
    FileSystem::writeBytes(path, bytes.data(), bytes.size());
    return true;
}

bool Image::saveBmp(const std::string& path) const
{
    const std::string bytes = toBmp();
    FileSystem::writeBytes(path, bytes.data(), bytes.size());
    return true;
}

bool Image::savePpm(const std::string& path) const
{
    const std::string bytes = toPpm();
    FileSystem::writeBytes(path, bytes.data(), bytes.size());
    return true;
}

bool Image::saveJpeg(const std::string& path, int quality) const
{
    const std::string bytes = toJpeg(quality);
    FileSystem::writeBytes(path, bytes.data(), bytes.size());
    return true;
}

bool Image::save(const std::string& path) const
{
    const std::size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) throw ImageError("Image::save: extension nahi mila: " + path);
    std::string ext = path.substr(dot + 1);
    for (std::size_t i = 0; i < ext.size(); ++i) {
        if (ext[i] >= 'A' && ext[i] <= 'Z') ext[i] = static_cast<char>(ext[i] - 'A' + 'a');
    }
    if (ext == "png") return savePng(path);
    if (ext == "bmp") return saveBmp(path);
    if (ext == "ppm") return savePpm(path);
    if (ext == "jpg" || ext == "jpeg") return saveJpeg(path);
    throw ImageError("Image::save: ye extension support nahi hai: " + ext);
}

std::string Image::toBase64Png() const
{
    return Base64::encode(toPng());
}

Image Image::fromBase64Png(const std::string& base64Text)
{
    const std::string raw = Base64::decode(base64Text);
    return load(raw);
}

} // namespace nova
