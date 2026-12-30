// ============================================================
//  nova::Mime — implementation (extension <-> MIME table)
// ============================================================

#include <nova/Format/Mime.hpp>

#include <cctype>
#include <utility>
#include <vector>

namespace nova {

namespace {

struct MimeEntry {
    const char* ext;
    const char* mime;
};

const MimeEntry kMimeTable[] = {
        {"html", "text/html"},          {"htm", "text/html"},        {"css", "text/css"},
        {"js", "text/javascript"},      {"mjs", "text/javascript"},  {"json", "application/json"},
        {"xml", "application/xml"},     {"txt", "text/plain"},       {"csv", "text/csv"},
        {"md", "text/markdown"},        {"yaml", "application/yaml"}, {"yml", "application/yaml"},
        {"toml", "application/toml"},   {"ini", "text/plain"},       {"pdf", "application/pdf"},
        {"png", "image/png"},           {"jpg", "image/jpeg"},       {"jpeg", "image/jpeg"},
        {"gif", "image/gif"},           {"webp", "image/webp"},      {"svg", "image/svg+xml"},
        {"bmp", "image/bmp"},           {"ico", "image/x-icon"},     {"tiff", "image/tiff"},
        {"tif", "image/tiff"},          {"avif", "image/avif"},      {"heic", "image/heic"},
        {"mp3", "audio/mpeg"},          {"wav", "audio/wav"},        {"ogg", "audio/ogg"},
        {"flac", "audio/flac"},         {"aac", "audio/aac"},        {"m4a", "audio/mp4"},
        {"mp4", "video/mp4"},           {"webm", "video/webm"},      {"avi", "video/x-msvideo"},
        {"mov", "video/quicktime"},     {"mkv", "video/x-matroska"}, {"mpeg", "video/mpeg"},
        {"zip", "application/zip"},     {"gz", "application/gzip"},  {"tar", "application/x-tar"},
        {"7z", "application/x-7z-compressed"}, {"rar", "application/vnd.rar"},
        {"bz2", "application/x-bzip2"}, {"xz", "application/x-xz"},  {"zst", "application/zstd"},
        {"doc", "application/msword"},
        {"docx", "application/vnd.openxmlformats-officedocument.wordprocessingml.document"},
        {"xls", "application/vnd.ms-excel"},
        {"xlsx", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"},
        {"ppt", "application/vnd.ms-powerpoint"},
        {"pptx", "application/vnd.openxmlformats-officedocument.presentationml.presentation"},
        {"odt", "application/vnd.oasis.opendocument.text"},
        {"ods", "application/vnd.oasis.opendocument.spreadsheet"},
        {"rtf", "application/rtf"},     {"epub", "application/epub+zip"},
        {"woff", "font/woff"},          {"woff2", "font/woff2"},     {"ttf", "font/ttf"},
        {"otf", "font/otf"},            {"eot", "application/vnd.ms-fontobject"},
        {"wasm", "application/wasm"},   {"bin", "application/octet-stream"},
        {"exe", "application/octet-stream"}, {"dll", "application/octet-stream"},
        {"sh", "application/x-sh"},     {"bat", "application/x-msdownload"},
        {"c", "text/x-c"},              {"h", "text/x-c"},           {"hpp", "text/x-c++"},
        {"cpp", "text/x-c++"},          {"cc", "text/x-c++"},        {"py", "text/x-python"},
        {"java", "text/x-java"},        {"go", "text/x-go"},         {"rs", "text/x-rust"},
        {"php", "application/x-httpd-php"}, {"sql", "application/sql"},
        {"ics", "text/calendar"},       {"vcf", "text/vcard"},
};

std::string lowerCopy(std::string_view text)
{
    std::string out(text);
    for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

} // namespace

std::string Mime::fallback() { return "application/octet-stream"; }

std::string Mime::fromExtension(std::string_view extension)
{
    std::string ext(extension);
    if (!ext.empty() && ext[0] == '.') ext = ext.substr(1);
    ext = lowerCopy(ext);

    for (const auto& entry : kMimeTable) {
        if (ext == entry.ext) return entry.mime;
    }
    return fallback();
}

std::string Mime::fromFileName(std::string_view fileName)
{
    const std::size_t dot = fileName.rfind('.');
    if (dot == std::string_view::npos) return fallback();
    return fromExtension(fileName.substr(dot + 1));
}

std::string Mime::extensionFor(std::string_view mimeType)
{
    const std::string wanted = lowerCopy(mimeType);
    for (const auto& entry : kMimeTable) {
        if (wanted == entry.mime) return entry.ext;
    }
    return "";
}

// MIME type case-insensitive hai (RFC 2045) aur parameters (; charset=...) ignore hote hain
std::string Mime::normalize(std::string_view mimeType)
{
    const std::size_t semi = mimeType.find(';');
    std::string_view base = (semi == std::string_view::npos) ? mimeType : mimeType.substr(0, semi);
    while (!base.empty() && (base.front() == ' ' || base.front() == '\t')) base.remove_prefix(1);
    while (!base.empty() && (base.back() == ' ' || base.back() == '\t')) base.remove_suffix(1);
    std::string out;
    out.reserve(base.size());
    for (char ch : base) out += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool Mime::isImage(std::string_view mimeType) { return normalize(mimeType).rfind("image/", 0) == 0; }

bool Mime::isText(std::string_view mimeType)
{
    const std::string m = normalize(mimeType);
    if (m.rfind("text/", 0) == 0) return true;
    return m == "application/json" || m == "application/xml" || m == "application/yaml" ||
           m == "application/toml" || m == "application/javascript" ||
           m == "application/sql" || m == "application/x-www-form-urlencoded";
}

bool Mime::isAudio(std::string_view mimeType) { return normalize(mimeType).rfind("audio/", 0) == 0; }

bool Mime::isVideo(std::string_view mimeType) { return normalize(mimeType).rfind("video/", 0) == 0; }

bool Mime::isArchive(std::string_view mimeType)
{
    const std::string m = normalize(mimeType);
    return m == "application/zip" || m == "application/gzip" || m == "application/x-tar" ||
           m == "application/x-7z-compressed" || m == "application/vnd.rar" ||
           m == "application/x-bzip2" || m == "application/x-xz" || m == "application/zstd";
}

} // namespace nova
