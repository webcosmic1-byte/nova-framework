// ============================================================
//  nova::Image — PNG codec (8-bit, non-interlaced)
//
//  zlib ke liye repo ka hi raw DEFLATE use karte hain
//  (src/Format/Deflate.hpp: deflateRaw / inflateRaw) — koi third-party
//  library nahi.
// ============================================================

#include <nova/Image/Image.hpp>

#include "../Format/Deflate.hpp"
#include "ImageCodec.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace nova {
namespace image_detail {

namespace {

const char kSignature[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1A', '\n'};

void putBE32(std::string& out, std::uint32_t value)
{
    out += static_cast<char>((value >> 24) & 0xFF);
    out += static_cast<char>((value >> 16) & 0xFF);
    out += static_cast<char>((value >> 8) & 0xFF);
    out += static_cast<char>(value & 0xFF);
}

std::uint32_t readBE32(const std::string& data, std::size_t pos)
{
    if (pos + 4 > data.size()) throw ImageError("PNG: data adhura (BE32)");
    return (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos])) << 24) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 1])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 2])) << 8) |
           static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 3]));
}

void putChunk(std::string& out, const char type[4], const std::string& body)
{
    putBE32(out, static_cast<std::uint32_t>(body.size()));
    out.append(type, 4);
    out += body;

    // CRC type + body par lagta hai
    std::string crcInput;
    crcInput.reserve(4 + body.size());
    crcInput.append(type, 4);
    crcInput += body;
    putBE32(out, format_detail::crc32(crcInput.data(), crcInput.size()));
}

std::uint32_t adler32(const std::string& data)
{
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (std::size_t i = 0; i < data.size(); ++i) {
        a = (a + static_cast<std::uint8_t>(data[i])) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

// raw deflate ko zlib stream me lapet do (PNG IDAT ko zlib chahiye)
std::string zlibWrap(const std::string& raw)
{
    std::string out;
    out += static_cast<char>(0x78);   // CMF: deflate, 32K window
    out += static_cast<char>(0x01);   // FLG: (0x78 * 256 + 0x01) % 31 == 0
    out += format_detail::deflateRaw(raw);
    putBE32(out, adler32(raw));
    return out;
}

// zlib stream ke andar ka raw deflate nikaal kar inflate karo
std::string zlibUnwrap(const std::string& zlibData)
{
    if (zlibData.size() < 6) throw ImageError("PNG: IDAT bahut chhota hai");
    const std::uint8_t cmf = static_cast<std::uint8_t>(zlibData[0]);
    const std::uint8_t flg = static_cast<std::uint8_t>(zlibData[1]);
    if ((cmf & 0x0F) != 8) throw ImageError("PNG: IDAT zlib compression method galat");
    if (((static_cast<std::uint32_t>(cmf) << 8) | flg) % 31u != 0) {
        throw ImageError("PNG: IDAT zlib header galat");
    }
    std::size_t start = 2;
    if (flg & 0x20) start += 4;   // FDICT (preset dictionary) — PNG me nahi hota
    if (start >= zlibData.size()) throw ImageError("PNG: IDAT header adhura");
    return format_detail::inflateRaw(zlibData.substr(start));
}

std::uint8_t paeth(int a, int b, int c)
{
    const int p = a + b - c;
    const int pa = p > a ? p - a : a - p;
    const int pb = p > b ? p - b : b - p;
    const int pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return static_cast<std::uint8_t>(a);
    if (pb <= pc) return static_cast<std::uint8_t>(b);
    return static_cast<std::uint8_t>(c);
}

int channelsForColorType(int colorType)
{
    switch (colorType) {
    case 0: return 1;   // grey
    case 2: return 3;   // RGB
    case 3: return 1;   // palette
    case 4: return 2;   // grey + alpha
    case 6: return 4;   // RGBA
    default: break;
    }
    throw ImageError("PNG: color type " + std::to_string(colorType) + " support nahi hai");
}

} // namespace

// ------------------------------------------------------------
//  encode
// ------------------------------------------------------------

std::string encodePng(const Image& img)
{
    if (img.empty()) throw ImageError("PNG encode: image khali hai");

    std::string raw;
    raw.reserve((static_cast<std::size_t>(img.width) * 4u + 1u) * static_cast<std::size_t>(img.height));
    for (int y = 0; y < img.height; ++y) {
        raw += static_cast<char>(0x00);   // filter type 0 (none)
        const std::size_t rowStart = static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width) * 4u;
        raw.append(reinterpret_cast<const char*>(img.pixels.data() + rowStart),
                   static_cast<std::size_t>(img.width) * 4u);
    }

    std::string out;
    out.append(kSignature, 8);

    std::string ihdr;
    putBE32(ihdr, static_cast<std::uint32_t>(img.width));
    putBE32(ihdr, static_cast<std::uint32_t>(img.height));
    ihdr += static_cast<char>(8);   // bit depth
    ihdr += static_cast<char>(6);   // colour type: RGBA
    ihdr += static_cast<char>(0);   // compression
    ihdr += static_cast<char>(0);   // filter
    ihdr += static_cast<char>(0);   // interlace: none
    putChunk(out, "IHDR", ihdr);

    putChunk(out, "IDAT", zlibWrap(raw));
    putChunk(out, "IEND", std::string());
    return out;
}

// ------------------------------------------------------------
//  decode
// ------------------------------------------------------------

Image decodePng(const std::string& bytes)
{
    if (bytes.size() < 8) throw ImageError("PNG: file bahut chhoti hai");
    for (int i = 0; i < 8; ++i) {
        if (bytes[static_cast<std::size_t>(i)] != kSignature[i]) throw ImageError("PNG: signature galat");
    }

    int width = 0;
    int height = 0;
    int bitDepth = 8;
    int colorType = 0;
    bool haveIhdr = false;

    std::string idat;
    std::string palette;
    std::string trns;

    std::size_t pos = 8;
    while (pos + 8 <= bytes.size()) {
        const std::uint32_t length = readBE32(bytes, pos);
        const std::string type = bytes.substr(pos + 4, 4);
        if (pos + 12 + static_cast<std::size_t>(length) > bytes.size()) {
            throw ImageError("PNG: chunk adhura (" + type + ")");
        }
        const std::string body = bytes.substr(pos + 8, length);

        if (type == "IHDR") {
            if (body.size() < 13) throw ImageError("PNG: IHDR chhota hai");
            width = static_cast<int>(readBE32(body, 0));
            height = static_cast<int>(readBE32(body, 4));
            bitDepth = static_cast<std::uint8_t>(body[8]);
            colorType = static_cast<std::uint8_t>(body[9]);
            const int compression = static_cast<std::uint8_t>(body[10]);
            const int filterMethod = static_cast<std::uint8_t>(body[11]);
            const int interlace = static_cast<std::uint8_t>(body[12]);
            if (compression != 0) throw ImageError("PNG: compression method galat");
            if (filterMethod != 0) throw ImageError("PNG: filter method galat");
            if (interlace != 0) throw ImageError("PNG: interlaced PNG support nahi hai");
            if (bitDepth != 8 && bitDepth != 16) {
                throw ImageError("PNG: sirf 8-bit / 16-bit PNG chalte hain");
            }
            haveIhdr = true;
        } else if (type == "PLTE") {
            palette = body;
        } else if (type == "tRNS") {
            trns = body;
        } else if (type == "IDAT") {
            idat += body;
        } else if (type == "IEND") {
            break;
        }
        pos += 12 + static_cast<std::size_t>(length);
    }

    if (!haveIhdr) throw ImageError("PNG: IHDR chunk nahi mila");
    if (width <= 0 || height <= 0) throw ImageError("PNG: dimensions galat hain");
    if (idat.empty()) throw ImageError("PNG: IDAT chunk nahi mila");
    if (width > 65535 || height > 65535) throw ImageError("PNG: image bahut badi hai");

    const int channels = channelsForColorType(colorType);
    if (colorType == 3 && palette.empty()) throw ImageError("PNG: palette PNG me PLTE nahi hai");

    const int bytesPerSample = bitDepth / 8;
    const std::size_t bpp = static_cast<std::size_t>(channels) * static_cast<std::size_t>(bytesPerSample);
    const std::size_t stride = static_cast<std::size_t>(width) * bpp;

    const std::string raw = zlibUnwrap(idat);
    if (raw.size() < (stride + 1) * static_cast<std::size_t>(height)) {
        throw ImageError("PNG: pixel data adhura hai");
    }

    // ---- filters hatane ke baad per-scanline pixels ----
    std::vector<std::uint8_t> prev(stride, 0);
    std::vector<std::uint8_t> cur(stride, 0);
    Image out(width, height);

    for (int y = 0; y < height; ++y) {
        const std::size_t lineStart = static_cast<std::size_t>(y) * (stride + 1);
        const int filterType = static_cast<std::uint8_t>(raw[lineStart]);
        const std::uint8_t* src = reinterpret_cast<const std::uint8_t*>(raw.data() + lineStart + 1);

        for (std::size_t i = 0; i < stride; ++i) {
            const int left = i >= bpp ? cur[i - bpp] : 0;
            const int up = prev[i];
            const int upLeft = i >= bpp ? prev[i - bpp] : 0;
            int value = src[i];
            switch (filterType) {
            case 0: break;
            case 1: value += left; break;
            case 2: value += up; break;
            case 3: value += (left + up) / 2; break;
            case 4: value += paeth(left, up, upLeft); break;
            default: throw ImageError("PNG: filter type " + std::to_string(filterType) + " galat hai");
            }
            cur[i] = static_cast<std::uint8_t>(value & 0xFF);
        }

        // scanline -> RGBA
        for (int x = 0; x < width; ++x) {
            const std::size_t base = static_cast<std::size_t>(x) * bpp;
            std::uint8_t sample[4] = {0, 0, 0, 255};
            for (int c = 0; c < channels && c < 4; ++c) {
                // 16-bit me high byte lete hain (8-bit me hi kaam karte hain)
                sample[c] = bytesPerSample == 2 ? cur[base + static_cast<std::size_t>(c) * 2] : cur[base + static_cast<std::size_t>(c)];
            }

            Image::Color color;
            if (colorType == 0) {
                color = Image::Color{sample[0], sample[0], sample[0], 255};
                if (trns.size() >= 2) {
                    const int key = (static_cast<int>(static_cast<std::uint8_t>(trns[0])) << 8) |
                                    static_cast<std::uint8_t>(trns[1]);
                    if (key == sample[0]) color.a = 0;
                }
            } else if (colorType == 2) {
                color = Image::Color{sample[0], sample[1], sample[2], 255};
            } else if (colorType == 3) {
                const std::size_t index = static_cast<std::size_t>(sample[0]) * 3u;
                if (index + 2 >= palette.size()) throw ImageError("PNG: palette index bahar hai");
                color = Image::Color{static_cast<std::uint8_t>(palette[index]),
                                     static_cast<std::uint8_t>(palette[index + 1]),
                                     static_cast<std::uint8_t>(palette[index + 2]), 255};
                if (static_cast<std::size_t>(sample[0]) < trns.size()) {
                    color.a = static_cast<std::uint8_t>(trns[static_cast<std::size_t>(sample[0])]);
                }
            } else if (colorType == 4) {
                color = Image::Color{sample[0], sample[0], sample[0], sample[1]};
            } else {
                color = Image::Color{sample[0], sample[1], sample[2], sample[3]};
            }
            out.setPixel(x, y, color);
        }

        prev.swap(cur);
    }
    return out;
}

} // namespace image_detail
} // namespace nova
