#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace nova {
namespace Storage {

// ============================================================
//  nova::Storage::Disk — local disk par file storage driver
//
//  Usage:
//      nova::Storage::Disk disk("/var/www/storage/app");
//      disk.put("uploads/a.txt", "hello");      // folder khud ban jaata hai
//      auto text = disk.get("uploads/a.txt");   // std::optional<std::string>
//      disk.exists("uploads/a.txt");            // true
//      disk.list("uploads/");                   // {"uploads/a.txt", ...}
//      disk.url("uploads/a.txt", "https://cdn.example.com");
//      disk.path("uploads/a.txt");              // poora local path
//
//  Key kabhi root se bahar nahi ja sakti: "..", "/etc/passwd" jaise
//  keys reject hote hain (isValidKey() se bina throw kiye check karo).
// ============================================================
class Disk {
public:
    explicit Disk(const std::string& root);

    const std::string& root() const { return root_; }

    // ---- key ----
    static bool isValidKey(const std::string& key);
    static std::string cleanKey(const std::string& key);   // "a//b" -> "a/b" (galat key -> StorageError)

    // ---- write ----
    bool put(const std::string& key, const std::string& data) const;
    bool putBytes(const std::string& key, const std::uint8_t* data, std::size_t size) const;
    bool putFile(const std::string& key, const std::string& sourcePath) const;   // copy

    // ---- read ----
    std::optional<std::string> get(const std::string& key) const;
    std::optional<std::vector<std::uint8_t>> getBytes(const std::string& key) const;

    // ---- meta ----
    bool exists(const std::string& key) const;
    bool remove(const std::string& key) const;          // true = hata diya
    std::uintmax_t size(const std::string& key) const;  // missing -> 0
    std::vector<std::string> list(const std::string& prefix = "") const;   // sorted keys
    std::size_t count(const std::string& prefix = "") const;

    // ---- paths / urls ----
    std::string path(const std::string& key) const;     // throws StorageError on bad key
    std::string url(const std::string& key, const std::string& baseUrl = "") const;

private:
    std::string root_;
};

} // namespace Storage
} // namespace nova
