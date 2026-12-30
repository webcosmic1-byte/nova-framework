#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Mime — file extension <-> MIME type lookup
//
//  Usage:
//      nova::Mime::fromExtension("jpg");          // "image/jpeg"
//      nova::Mime::fromExtension(".png");         // "image/png"
//      nova::Mime::fromFileName("photo.JPG");     // "image/jpeg"
//      nova::Mime::fromFileName("unknown.xyz");   // "application/octet-stream"
//
//      nova::Mime::extensionFor("image/png");     // "png"
//      nova::Mime::isImage("image/jpeg");         // true
//      nova::Mime::isText("application/json");    // true
// ============================================================
class Mime {
public:
    static std::string fromExtension(std::string_view extension);
    static std::string fromFileName(std::string_view fileName);
    static std::string extensionFor(std::string_view mimeType);

    static bool isImage(std::string_view mimeType);
    static bool isText(std::string_view mimeType);
    static bool isAudio(std::string_view mimeType);
    static bool isVideo(std::string_view mimeType);
    static bool isArchive(std::string_view mimeType);

    // "TEXT/PLAIN; charset=utf-8" -> "text/plain" (sabhi predicates isi ko use karte hain)
    static std::string normalize(std::string_view mimeType);

    static std::string fallback();     // "application/octet-stream"
};

} // namespace nova
