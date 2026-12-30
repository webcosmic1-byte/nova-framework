// ============================================================
//  nova::Storage::Disk — implementation
// ============================================================

#include <nova/Storage/Disk.hpp>

#include <nova/File/FileSystem.hpp>
#include <nova/Storage/SignedUrl.hpp>
#include <nova/Storage/StorageError.hpp>

#include <algorithm>
#include <system_error>

namespace nova {
namespace Storage {

Disk::Disk(const std::string& root) : root_(root)
{
    while (root_.size() > 1 && (root_.back() == '/' || root_.back() == '\\')) root_.pop_back();
    if (root_.empty()) throw StorageError("storage root khali hai");
    try {
        if (!FileSystem::exists(root_)) FileSystem::createDirectories(root_);
    } catch (const std::exception& e) {
        throw StorageError(std::string("storage root nahi ban paya: ") + e.what());
    }
}

bool Disk::isValidKey(const std::string& key)
{
    if (key.empty() || key.size() > 1024) return false;
    if (key.front() == '/' || key.front() == '\\') return false;          // absolute key nahi
    if (key.find('\\') != std::string::npos) return false;                 // Windows separator bhi nahi
    if (key.find('\0') != std::string::npos) return false;
    if (key.find(':') != std::string::npos) return false;                  // C: drive jaisa kuch nahi

    // har segment check karo: ".." band, control chars band
    std::size_t start = 0;
    while (start <= key.size()) {
        const std::size_t slash = key.find('/', start);
        const std::string segment = key.substr(start, slash == std::string::npos
                                                          ? std::string::npos : slash - start);
        if (segment == "..") return false;
        for (unsigned char c : segment) {
            if (c < 0x20 || c == 0x7F) return false;
        }
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

std::string Disk::cleanKey(const std::string& key)
{
    if (!isValidKey(key)) throw StorageError("galat storage key: " + key);
    std::string out;
    bool lastSlash = false;
    for (char c : key) {
        if (c == '/') {
            if (!lastSlash && !out.empty()) out += c;
            lastSlash = true;
        } else {
            out += c;
            lastSlash = false;
        }
    }
    while (!out.empty() && out.back() == '/') out.pop_back();
    if (out.empty()) throw StorageError("galat storage key: " + key);
    return out;
}

std::string Disk::path(const std::string& key) const
{
    const std::string clean = cleanKey(key);
    const std::string full = root_ + "/" + clean;
    // extra safety: root ke andar hi rehna chahiye
    if (full.compare(0, root_.size(), root_) != 0) {
        throw StorageError("storage key root se bahar ja rahi hai: " + key);
    }
    return full;
}

bool Disk::put(const std::string& key, const std::string& data) const
{
    if (!isValidKey(key)) return false;
    try {
        const std::string full = path(key);
        const std::string parent = FileSystem::parentPath(full);
        if (!parent.empty() && !FileSystem::exists(parent)) FileSystem::createDirectories(parent);
        FileSystem::writeAll(full, data);
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

bool Disk::putBytes(const std::string& key, const std::uint8_t* data, std::size_t size) const
{
    if (!isValidKey(key)) return false;
    if (data == nullptr && size > 0) return false;
    try {
        const std::string full = path(key);
        const std::string parent = FileSystem::parentPath(full);
        if (!parent.empty() && !FileSystem::exists(parent)) FileSystem::createDirectories(parent);
        FileSystem::writeBytes(full, data, size);
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

bool Disk::putFile(const std::string& key, const std::string& sourcePath) const
{
    if (!isValidKey(key)) return false;
    try {
        if (!FileSystem::isFile(sourcePath)) return false;
        const std::string full = path(key);
        const std::string parent = FileSystem::parentPath(full);
        if (!parent.empty() && !FileSystem::exists(parent)) FileSystem::createDirectories(parent);
        FileSystem::copyFile(sourcePath, full);
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

std::optional<std::string> Disk::get(const std::string& key) const
{
    if (!isValidKey(key)) return std::nullopt;
    try {
        const std::string full = path(key);
        if (!FileSystem::isFile(full)) return std::nullopt;
        return FileSystem::readAll(full);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::optional<std::vector<std::uint8_t>> Disk::getBytes(const std::string& key) const
{
    if (!isValidKey(key)) return std::nullopt;
    try {
        const std::string full = path(key);
        if (!FileSystem::isFile(full)) return std::nullopt;
        return FileSystem::readBytes(full);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

bool Disk::exists(const std::string& key) const
{
    if (!isValidKey(key)) return false;
    try {
        const std::string full = path(key);
        return FileSystem::isFile(full);
    } catch (const std::exception&) {
        return false;
    }
}

bool Disk::remove(const std::string& key) const
{
    if (!isValidKey(key)) return false;
    try {
        const std::string full = path(key);
        if (!FileSystem::isFile(full)) return false;
        FileSystem::remove(full);
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

std::uintmax_t Disk::size(const std::string& key) const
{
    if (!isValidKey(key)) return 0;
    try {
        const std::string full = path(key);
        if (!FileSystem::isFile(full)) return 0;
        return FileSystem::size(full);
    } catch (const std::exception&) {
        return 0;
    }
}

std::vector<std::string> Disk::list(const std::string& prefix) const
{
    std::vector<std::string> out;
    // Windows par listRecursive() "C:\\...\\root\\hello.txt" jaisa backslash path
    // deta hai — pehle '/' par normalize karo, warna root prefix match hi nahi
    // hota aur list() hamesha khali aati thi (StorageTest wahan crash karta tha).
    std::string rootNorm = root_;
    std::replace(rootNorm.begin(), rootNorm.end(), '\\', '/');
    const std::string rootPrefix = rootNorm + "/";
    try {
        std::vector<std::string> entries;
        try {
            entries = FileSystem::listRecursive(root_);
        } catch (const std::exception&) {
            return out;                       // root hi nahi hai -> khali list
        }
        for (const std::string& rawEntry : entries) {
            if (!FileSystem::isFile(rawEntry)) continue;
            std::string entry = rawEntry;
            std::replace(entry.begin(), entry.end(), '\\', '/');
            if (entry.compare(0, rootPrefix.size(), rootPrefix) != 0) continue;
            std::string key = entry.substr(rootPrefix.size());
            if (!prefix.empty() && key.compare(0, prefix.size(), prefix) != 0) continue;
            out.push_back(key);
        }
    } catch (const std::exception&) {
        return out;
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::size_t Disk::count(const std::string& prefix) const
{
    return list(prefix).size();
}

std::string Disk::url(const std::string& key, const std::string& baseUrl) const
{
    std::string base = baseUrl;
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    const std::string clean = cleanKey(key);
    if (base.empty()) return "/" + SignedUrl::encodeComponent(clean, false);
    return base + "/" + SignedUrl::encodeComponent(clean, false);
}

} // namespace Storage
} // namespace nova
