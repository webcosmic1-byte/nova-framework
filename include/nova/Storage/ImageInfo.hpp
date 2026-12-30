#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace nova {
namespace Storage {

// ============================================================
//  nova::Storage::ImageInfo — bytes se image ki pehchaan
//
//  Magic bytes se format (PNG / JPEG / GIF / WebP), aur PNG + JPEG
//  + GIF + WebP(VP8X) ke liye width/height.
//
//  Usage:
//      auto info = nova::Storage::ImageInfo::detect(bytes);
//      if (info.valid()) { info.width; info.height; info.formatName(); }
//      nova::Storage::ImageInfo::isImage(bytes);   // true/false
// ============================================================
enum class ImageFormat { Unknown, Png, Jpeg, Gif, Webp };

struct ImageInfo {
    ImageFormat format = ImageFormat::Unknown;
    int width = 0;
    int height = 0;
    std::size_t bytes = 0;

    bool valid() const { return format != ImageFormat::Unknown; }
    bool hasDimensions() const { return width > 0 && height > 0; }
    std::string formatName() const { return nameOf(format); }     // "png", "jpeg", ...
    std::string extension() const { return extensionOf(format); } // "png", "jpg", ...

    static ImageInfo detect(const std::string& data);
    static ImageInfo detect(const std::uint8_t* data, std::size_t size);
    static bool isImage(const std::string& data);
    static bool isImage(const std::uint8_t* data, std::size_t size);
    static ImageFormat formatOf(const std::string& data);

    static std::string nameOf(ImageFormat format);
    static std::string extensionOf(ImageFormat format);
};

} // namespace Storage
} // namespace nova
