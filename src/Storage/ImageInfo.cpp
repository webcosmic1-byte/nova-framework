// ============================================================
//  nova::Storage::ImageInfo — implementation
//  magic bytes se format + width/height
// ============================================================

#include <nova/Storage/ImageInfo.hpp>

#include <cstring>

namespace nova {
namespace Storage {

namespace {

const std::uint8_t* bytesOf(const std::string& data)
{
    return reinterpret_cast<const std::uint8_t*>(data.data());
}

bool startsWith(const std::uint8_t* data, std::size_t size, const char* magic, std::size_t n)
{
    if (size < n) return false;
    return std::memcmp(data, magic, n) == 0;
}

std::uint32_t readBig32(const std::uint8_t* p)
{
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16)
         | (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

std::uint16_t readBig16(const std::uint8_t* p)
{
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

std::uint32_t readLittle32(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8)
         | (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

// JPEG me SOFn segment dhoondho: FF C0..CF (C4 DHT, C8 JPG, CC DAC chhod kar)
bool jpegSize(const std::uint8_t* data, std::size_t size, int& width, int& height)
{
    std::size_t i = 2;
    while (i + 3 < size) {
        if (data[i] != 0xFF) {          // segment marker ki talash
            ++i;
            continue;
        }
        const std::uint8_t marker = data[i + 1];
        if (marker == 0xFF) {           // fill byte
            ++i;
            continue;
        }
        if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            i += 2;                     // standalone marker, length nahi
            continue;
        }
        if (marker == 0xD9 || marker == 0xDA) return false;   // EOI / SOS -> aage SOF nahi
        const std::size_t length = readBig16(data + i + 2);
        if (length < 2 || i + 2 + length > size) return false;
        const bool isSof = (marker >= 0xC0 && marker <= 0xCF) && marker != 0xC4 && marker != 0xC8
                        && marker != 0xCC;
        if (isSof) {
            if (length < 7) return false;
            height = static_cast<int>(readBig16(data + i + 5));
            width = static_cast<int>(readBig16(data + i + 7));
            return width > 0 && height > 0;
        }
        i += 2 + length;
    }
    return false;
}

} // namespace

ImageInfo ImageInfo::detect(const std::string& data)
{
    return detect(bytesOf(data), data.size());
}

ImageInfo ImageInfo::detect(const std::uint8_t* data, std::size_t size)
{
    ImageInfo info;
    info.bytes = size;
    if (data == nullptr || size < 8) return info;

    // ---- PNG ----
    static const char pngMagic[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1a', '\n'};
    if (std::memcmp(data, pngMagic, 8) == 0) {
        info.format = ImageFormat::Png;
        // 8 magic + 4 length + "IHDR" = 16 -> width, height (big-endian).
        // Bytes kam ho to format pata hai par dimensions 0 rehti hain.
        if (size >= 24) {
            info.width = static_cast<int>(readBig32(data + 16));
            info.height = static_cast<int>(readBig32(data + 20));
        }
        return info;
    }

    // ---- JPEG ----
    if (size >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) {
        info.format = ImageFormat::Jpeg;
        int width = 0;
        int height = 0;
        if (jpegSize(data, size, width, height)) {
            info.width = width;
            info.height = height;
        }
        return info;
    }

    // ---- GIF ----
    if (size >= 10 && (startsWith(data, size, "GIF87a", 6) || startsWith(data, size, "GIF89a", 6))) {
        info.format = ImageFormat::Gif;
        info.width = static_cast<int>(data[6] | (data[7] << 8));
        info.height = static_cast<int>(data[8] | (data[9] << 8));
        return info;
    }

    // ---- WebP ----
    if (size >= 12 && startsWith(data, size, "RIFF", 4) && startsWith(data + 8, size - 8, "WEBP", 4)) {
        info.format = ImageFormat::Webp;
        if (size >= 30 && startsWith(data + 12, size - 12, "VP8X", 4)) {
            // VP8X: 24-bit little-endian (width-1), (height-1)
            const std::uint8_t* p = data + 24;
            info.width = static_cast<int>(p[0] | (p[1] << 8) | (p[2] << 16)) + 1;
            info.height = static_cast<int>(p[3] | (p[4] << 8) | (p[5] << 16)) + 1;
        } else if (size >= 30 && startsWith(data + 12, size - 12, "VP8 ", 4)) {
            // lossy: chunk header (12..19) ke baad 3-byte frame tag, phir
            // start code 9D 01 2A — wo data+23 par hai, data+26 par nahi.
            const std::uint8_t* p = data + 23;
            if (p[0] == 0x9D && p[1] == 0x01 && p[2] == 0x2A) {
                info.width = static_cast<int>((p[3] | (p[4] << 8)) & 0x3FFF);
                info.height = static_cast<int>((p[5] | (p[6] << 8)) & 0x3FFF);
            }
        } else if (size >= 30 && startsWith(data + 12, size - 12, "VP8L", 4)) {
            // lossless: 14-bit w-1, 14-bit h-1
            const std::uint32_t bits = readLittle32(data + 21);
            info.width = static_cast<int>((bits & 0x3FFF) + 1);
            info.height = static_cast<int>(((bits >> 14) & 0x3FFF) + 1);
        }
        return info;
    }

    return info;
}

bool ImageInfo::isImage(const std::string& data)
{
    return detect(data).valid();
}

bool ImageInfo::isImage(const std::uint8_t* data, std::size_t size)
{
    return detect(data, size).valid();
}

ImageFormat ImageInfo::formatOf(const std::string& data)
{
    return detect(data).format;
}

std::string ImageInfo::nameOf(ImageFormat format)
{
    switch (format) {
        case ImageFormat::Png: return "png";
        case ImageFormat::Jpeg: return "jpeg";
        case ImageFormat::Gif: return "gif";
        case ImageFormat::Webp: return "webp";
        default: return "unknown";
    }
}

std::string ImageInfo::extensionOf(ImageFormat format)
{
    switch (format) {
        case ImageFormat::Png: return "png";
        case ImageFormat::Jpeg: return "jpg";
        case ImageFormat::Gif: return "gif";
        case ImageFormat::Webp: return "webp";
        default: return "";
    }
}

} // namespace Storage
} // namespace nova
