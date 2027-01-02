// ============================================================
//  nova::Storage::storeUpload — implementation
// ============================================================

#include <nova/Storage/Upload.hpp>

#include <nova/Storage/StorageError.hpp>

#include <atomic>
#include <cctype>
#include <chrono>
#include <string>

namespace nova {
namespace Storage {

namespace {

std::atomic<unsigned long long>& counter()
{
    static std::atomic<unsigned long long> value{0};
    return value;
}

bool isSafeChar(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'
        || c == '_' || c == '.';
}

// "a/b/photo.png" -> "photo.png"
std::string baseName(const std::string& name)
{
    const std::size_t slash = name.find_last_of("/\\");
    return (slash == std::string::npos) ? name : name.substr(slash + 1);
}

std::string stemOf(const std::string& name)
{
    const std::size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot == 0) return name;
    return name.substr(0, dot);
}

std::string extOf(const std::string& name)
{
    const std::size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot + 1 >= name.size()) return "";
    return name.substr(dot + 1);
}

} // namespace

std::string sanitiseFilename(const std::string& filename)
{
    std::string name = baseName(filename);           // path hata do (../../etc/passwd -> passwd)

    std::string out;
    out.reserve(name.size());
    bool lastDash = false;
    for (unsigned char c : name) {
        if (isSafeChar(c)) {
            out += static_cast<char>(c);
            lastDash = false;
        } else if (!lastDash) {
            out += '-';                               // khali jagah / kachra -> ek '-'
            lastDash = true;
        }
    }

    // shuru / ant me dash ya dot nahi (hidden file / Windows trailing dot)
    while (!out.empty() && (out.front() == '-' || out.front() == '.')) out.erase(0, 1);
    while (!out.empty() && (out.back() == '-' || out.back() == '.')) out.pop_back();

    // bahut lamba naam nahi (har haalat me <= 100 chars)
    if (out.size() > 100) {
        const std::string ext = extOf(out);
        const std::string shortExt = ext.substr(0, 16);   // extension khud lamba ho to bhi cap
        // Budget pehle hi capped extension se nikalo. Pehle `100 - ext.size() - 1` poora
        // ext.size() use karta tha — ext >= 100 chars par size_t me underflow ho kar
        // substr ko huge count mil jata tha aur truncate hi nahi hota tha.
        const std::size_t suffix = shortExt.empty() ? 0 : shortExt.size() + 1;
        const std::size_t budget = (suffix >= 100) ? 0 : 100 - suffix;
        std::string stem = stemOf(out).substr(0, budget);
        // katne ke baad trailing dash/dot na bache (Windows par trailing dot galat hai)
        while (!stem.empty() && (stem.back() == '-' || stem.back() == '.')) stem.pop_back();
        out = stem;
        if (!shortExt.empty()) {
            if (!out.empty()) out += ".";                 // stem khali ho to leading dot na aaye
            out += shortExt;
        }
    }

    if (out.empty()) out = "file";
    return out;
}

std::string uniqueFilename(const std::string& filename)
{
    const std::string safe = sanitiseFilename(filename);
    const std::string stem = stemOf(safe);
    const std::string ext = extOf(safe);

    const auto point = std::chrono::system_clock::now();
    const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(
                            point.time_since_epoch()).count();
    const unsigned long long n = counter().fetch_add(1);

    std::string out = stem + "-" + std::to_string(micros) + "-" + std::to_string(n);
    if (!ext.empty()) out += "." + ext;
    return out;
}

StoredUpload storeUpload(const Disk& disk, const std::string& filename, const std::string& bytes,
                         const std::string& prefix, bool imagesOnly)
{
    StoredUpload out;
    out.image = ImageInfo::detect(bytes);
    if (imagesOnly && !out.image.valid()) {
        throw StorageError("upload image nahi hai: " + filename);
    }

    std::string name = sanitiseFilename(filename);
    if (extOf(name).empty() && out.image.valid()) name += "." + out.image.extension();
    out.filename = uniqueFilename(name);

    std::string folder = prefix;
    while (!folder.empty() && folder.back() == '/') folder.pop_back();
    while (!folder.empty() && folder.front() == '/') folder.erase(0, 1);
    out.key = folder.empty() ? out.filename : folder + "/" + out.filename;

    if (!disk.put(out.key, bytes)) {
        throw StorageError("upload save nahi hua: " + out.key);
    }
    out.size = static_cast<std::uintmax_t>(bytes.size());
    return out;
}

} // namespace Storage
} // namespace nova
