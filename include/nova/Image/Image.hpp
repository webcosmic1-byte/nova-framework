#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nova/Image/ImageError.hpp>

namespace nova {

// ============================================================
//  nova::Image — memory me ek RGBA image
//
//  pixels hamesha RGBA (4 channel) hote hain, row-major, upar se neeche.
//  Isi liye channels field 4 rehta hai — PNG/BMP/PPM ka 3-channel data
//  load karte waqt RGBA me convert ho jata hai (alpha = 255).
//
//  Usage:
//      nova::Image img(4, 4, nova::Image::Color{255, 0, 0, 255});   // laal
//      img.setPixel(0, 0, {0, 255, 0, 255});
//      std::string png = img.toPng();
//      nova::Image back = nova::Image::load(png);
//      nova::Image small = back.thumbnail(64, 64);
//      small.savePng("small.png");
//
//  Codecs: PNG (read + write), BMP (read + write, 24/32-bit),
//          PPM (read + write, P6; read P3 bhi), JPEG (sirf write).
//  JPEG padhna support nahi hai -> ImageError (dekho docs/image.md).
// ============================================================
class Image {
public:
    struct Color {
        std::uint8_t r = 0;
        std::uint8_t g = 0;
        std::uint8_t b = 0;
        std::uint8_t a = 255;
    };

    int width = 0;
    int height = 0;
    int channels = 4;                      // hamesha 4 (RGBA)
    std::vector<std::uint8_t> pixels;      // width * height * 4

    Image() = default;
    // naya image — saare pixel kaale (0, 0, 0, 255)
    Image(int w, int h);
    // naya image, saare pixel fillColor se bhare hue
    Image(int w, int h, Color fillColor);

    bool empty() const { return width <= 0 || height <= 0 || pixels.empty(); }
    std::size_t pixelCount() const { return static_cast<std::size_t>(width) * static_cast<std::size_t>(height); }

    // ---- pixel access (bounds ke bahar -> ImageError) ----
    Color getPixel(int x, int y) const;
    void setPixel(int x, int y, Color c);
    // bounds ke bahar ho to default colour (throw nahi) — paste/blur ke liye
    Color getPixelClamped(int x, int y) const;
    void fill(Color c);

    // ---- operations (naya Image return karte hain, original waisa hi) ----
    Image resize(int newW, int newH) const;        // bilinear
    Image crop(int x, int y, int w, int h) const;  // bounds clip hote hain
    Image thumbnail(int maxW, int maxH) const;     // aspect barqarar, upscale nahi
    Image rotate90() const;                        // clockwise
    Image flipH() const;                           // left <-> right
    Image flipV() const;                           // upar <-> neeche
    Image grayscale() const;                       // luminance (ITU-R BT.601)
    Image blur(int radius = 1) const;              // box blur, radius pixels

    // ---- in-place ----
    // src ko (x, y) par chipka do; src ka alpha composite hota hai
    void paste(const Image& src, int x, int y);
    // same, par poore src par ek extra opacity (0.0 - 1.0)
    void blend(const Image& src, int x, int y, double opacity = 1.0);

    // ---- codecs: bytes ----
    static Image load(const std::string& bytes);
    static Image load(const std::vector<std::uint8_t>& bytes);
    static Image loadFile(const std::string& path);

    std::string toPng() const;
    std::string toBmp() const;
    std::string toPpm() const;
    std::string toJpeg(int quality = 85) const;

    // ---- codecs: file ----
    bool savePng(const std::string& path) const;
    bool saveBmp(const std::string& path) const;
    bool savePpm(const std::string& path) const;
    bool saveJpeg(const std::string& path, int quality = 85) const;
    // extension se format (.png / .bmp / .ppm / .jpg / .jpeg)
    bool save(const std::string& path) const;

    // ---- data URL / base64 helpers ----
    std::string toBase64Png() const;                          // base64(PNG bytes)
    static Image fromBase64Png(const std::string& base64Text); // base64 -> PNG -> Image
};

} // namespace nova
