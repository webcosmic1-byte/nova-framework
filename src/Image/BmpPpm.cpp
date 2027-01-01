// ============================================================
//  nova::Image — BMP (24-bit) + PPM (P6/P3) codecs
// ============================================================

#include <nova/Image/Image.hpp>

#include "ImageCodec.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace nova {
namespace image_detail {

namespace {

void putLE16(std::string& out, std::uint16_t value)
{
    out += static_cast<char>(value & 0xFF);
    out += static_cast<char>((value >> 8) & 0xFF);
}

void putLE32(std::string& out, std::uint32_t value)
{
    out += static_cast<char>(value & 0xFF);
    out += static_cast<char>((value >> 8) & 0xFF);
    out += static_cast<char>((value >> 16) & 0xFF);
    out += static_cast<char>((value >> 24) & 0xFF);
}

std::uint32_t readLE32(const std::string& data, std::size_t pos)
{
    if (pos + 4 > data.size()) throw ImageError("BMP: data adhura");
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos])) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 3])) << 24);
}

std::uint16_t readLE16(const std::string& data, std::size_t pos)
{
    if (pos + 2 > data.size()) throw ImageError("BMP: data adhura");
    return static_cast<std::uint16_t>(static_cast<std::uint8_t>(data[pos]) |
                                      (static_cast<std::uint8_t>(data[pos + 1]) << 8));
}

// ------------------------------------------------------------
//  PPM token reader (comments "#" se line ke aakhir tak)
// ------------------------------------------------------------

bool ppmNextToken(const std::string& data, std::size_t& pos, std::string& token)
{
    token.clear();
    while (pos < data.size()) {
        const char c = data[pos];
        if (c == '#') {
            while (pos < data.size() && data[pos] != '\n') ++pos;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            ++pos;
            continue;
        }
        break;
    }
    if (pos >= data.size()) return false;
    while (pos < data.size()) {
        const char c = data[pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') break;
        token += c;
        ++pos;
    }
    return true;
}

} // namespace

// ------------------------------------------------------------
//  BMP
// ------------------------------------------------------------

std::string encodeBmp(const Image& img)
{
    if (img.empty()) throw ImageError("BMP encode: image khali hai");

    const std::uint32_t rowBytes = (static_cast<std::uint32_t>(img.width) * 3u + 3u) & ~3u;   // 4 ka multiple
    const std::uint32_t pixelBytes = rowBytes * static_cast<std::uint32_t>(img.height);
    const std::uint32_t fileSize = 14u + 40u + pixelBytes;

    std::string out;
    out.reserve(fileSize);

    // BITMAPFILEHEADER (14 bytes)
    out += 'B';
    out += 'M';
    putLE32(out, fileSize);
    putLE16(out, 0);
    putLE16(out, 0);
    putLE32(out, 54);   // pixel data ka offset

    // BITMAPINFOHEADER (40 bytes)
    putLE32(out, 40);
    putLE32(out, static_cast<std::uint32_t>(img.width));
    putLE32(out, static_cast<std::uint32_t>(img.height));   // positive = bottom-up
    putLE16(out, 1);    // planes
    putLE16(out, 24);   // bits per pixel
    putLE32(out, 0);    // compression: BI_RGB
    putLE32(out, pixelBytes);
    putLE32(out, 2835); // 72 DPI
    putLE32(out, 2835);
    putLE32(out, 0);    // colours used
    putLE32(out, 0);    // important colours

    // rows bottom-up, BGR, har row 4-byte aligned
    for (int y = img.height - 1; y >= 0; --y) {
        std::uint32_t written = 0;
        for (int x = 0; x < img.width; ++x) {
            const Image::Color c = img.getPixel(x, y);
            out += static_cast<char>(c.b);
            out += static_cast<char>(c.g);
            out += static_cast<char>(c.r);
            written += 3;
        }
        while (written < rowBytes) {
            out += static_cast<char>(0);
            ++written;
        }
    }
    return out;
}

Image decodeBmp(const std::string& bytes)
{
    if (bytes.size() < 54) throw ImageError("BMP: file bahut chhoti hai");
    if (bytes[0] != 'B' || bytes[1] != 'M') throw ImageError("BMP: magic 'BM' nahi mila");

    const std::uint32_t dataOffset = readLE32(bytes, 10);
    const std::uint32_t headerSize = readLE32(bytes, 14);
    if (headerSize < 40) throw ImageError("BMP: sirf BITMAPINFOHEADER (40+) chalta hai");

    const int width = static_cast<int>(readLE32(bytes, 18));
    const int rawHeight = static_cast<int>(readLE32(bytes, 22));
    const int bitCount = static_cast<int>(readLE16(bytes, 28));
    const std::uint32_t compression = readLE32(bytes, 30);

    if (compression != 0) throw ImageError("BMP: compressed BMP support nahi hai");
    if (width <= 0 || rawHeight == 0) throw ImageError("BMP: dimensions galat hain");
    const bool topDown = rawHeight < 0;
    const int height = topDown ? -rawHeight : rawHeight;
    if (bitCount != 24 && bitCount != 32) {
        throw ImageError("BMP: sirf 24-bit / 32-bit BMP chalte hain");
    }

    const std::size_t bytesPerPixel = static_cast<std::size_t>(bitCount / 8);
    const std::size_t rowStride = (static_cast<std::size_t>(width) * bytesPerPixel + 3u) & ~static_cast<std::size_t>(3u);
    if (dataOffset + rowStride * static_cast<std::size_t>(height) > bytes.size()) {
        throw ImageError("BMP: pixel data adhura hai");
    }

    Image out(width, height);
    for (int y = 0; y < height; ++y) {
        const int srcRow = topDown ? y : (height - 1 - y);
        const std::size_t rowStart = dataOffset + static_cast<std::size_t>(srcRow) * rowStride;
        for (int x = 0; x < width; ++x) {
            const std::size_t p = rowStart + static_cast<std::size_t>(x) * bytesPerPixel;
            const std::uint8_t b = static_cast<std::uint8_t>(bytes[p]);
            const std::uint8_t g = static_cast<std::uint8_t>(bytes[p + 1]);
            const std::uint8_t r = static_cast<std::uint8_t>(bytes[p + 2]);
            std::uint8_t a = 255;
            if (bytesPerPixel == 4) {
                // 32-bit BI_RGB me alpha byte par bharosa nahi karte (aksar 0 hota hai)
                a = 255;
            }
            out.setPixel(x, y, Image::Color{r, g, b, a});
        }
    }
    return out;
}

// ------------------------------------------------------------
//  PPM (P6 likhte hain; P6 aur P3 padhte hain)
// ------------------------------------------------------------

std::string encodePpm(const Image& img)
{
    if (img.empty()) throw ImageError("PPM encode: image khali hai");

    std::string out = "P6\n" + std::to_string(img.width) + " " + std::to_string(img.height) + "\n255\n";
    out.reserve(out.size() + static_cast<std::size_t>(img.width) * static_cast<std::size_t>(img.height) * 3u);
    for (std::size_t i = 0; i < img.pixelCount(); ++i) {
        out += static_cast<char>(img.pixels[i * 4 + 0]);
        out += static_cast<char>(img.pixels[i * 4 + 1]);
        out += static_cast<char>(img.pixels[i * 4 + 2]);
    }
    return out;
}

Image decodePpm(const std::string& bytes)
{
    std::size_t pos = 0;
    std::string magic;
    if (!ppmNextToken(bytes, pos, magic)) throw ImageError("PPM: file khali hai");
    if (magic != "P6" && magic != "P3") throw ImageError("PPM: sirf P6 / P3 support hai");

    std::string tok;
    if (!ppmNextToken(bytes, pos, tok)) throw ImageError("PPM: width nahi mili");
    const int width = std::atoi(tok.c_str());
    if (!ppmNextToken(bytes, pos, tok)) throw ImageError("PPM: height nahi mili");
    const int height = std::atoi(tok.c_str());
    if (!ppmNextToken(bytes, pos, tok)) throw ImageError("PPM: maxval nahi mili");
    const int maxVal = std::atoi(tok.c_str());

    if (width <= 0 || height <= 0) throw ImageError("PPM: dimensions galat hain");
    if (maxVal <= 0 || maxVal > 255) throw ImageError("PPM: maxval 1..255 hona chahiye");

    Image out(width, height);
    const std::size_t total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    if (magic == "P6") {
        // header ke baad ek hi whitespace character, uske baad binary data
        ++pos;
        if (pos + total * 3u > bytes.size()) throw ImageError("PPM: pixel data adhura hai");
        for (std::size_t i = 0; i < total; ++i) {
            const std::uint8_t r = static_cast<std::uint8_t>(bytes[pos + i * 3 + 0]);
            const std::uint8_t g = static_cast<std::uint8_t>(bytes[pos + i * 3 + 1]);
            const std::uint8_t b = static_cast<std::uint8_t>(bytes[pos + i * 3 + 2]);
            out.pixels[i * 4 + 0] = r;
            out.pixels[i * 4 + 1] = g;
            out.pixels[i * 4 + 2] = b;
            out.pixels[i * 4 + 3] = 255;
        }
    } else {
        for (std::size_t i = 0; i < total; ++i) {
            for (int c = 0; c < 3; ++c) {
                if (!ppmNextToken(bytes, pos, tok)) throw ImageError("PPM: pixel data adhura hai");
                out.pixels[i * 4 + static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(std::atoi(tok.c_str()) & 0xFF);
            }
            out.pixels[i * 4 + 3] = 255;
        }
    }

    if (maxVal != 255) {
        // scale kar do 255 par
        for (std::size_t i = 0; i < total; ++i) {
            for (int c = 0; c < 3; ++c) {
                const int v = out.pixels[i * 4 + static_cast<std::size_t>(c)] * 255 / maxVal;
                out.pixels[i * 4 + static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(v > 255 ? 255 : v);
            }
        }
    }
    return out;
}

} // namespace image_detail
} // namespace nova
