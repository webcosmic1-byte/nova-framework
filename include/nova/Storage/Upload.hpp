#pragma once

#include <cstdint>
#include <string>

#include <nova/Storage/Disk.hpp>
#include <nova/Storage/ImageInfo.hpp>

namespace nova {
namespace Storage {

// ============================================================
//  nova::Storage::storeUpload — user ke upload ko sambhalna
//
//  Usage:
//      auto stored = nova::Storage::storeUpload(disk, "../../etc/passwd",
//                                               bytes, "uploads");
//      stored.key;        // "uploads/passwd-1767....-0.txt" (unique + safe)
//      stored.filename;   // sanitised naam
//      stored.image;      // ImageInfo (image ho to width/height bhi)
//
//  Naam se path nikal diya jaata hai, illegal characters had jaate hain,
//  aur naam unique ban jaata hai (timestamp + counter).
// ============================================================
struct StoredUpload {
    std::string key;          // storage me kahan gaya
    std::string filename;     // sanitised + unique naam
    std::uintmax_t size = 0;  // bytes
    ImageInfo image;          // detect kiya hua format/dimensions
};

// sirf safe filename bachao ("../../a b?.png" -> "a-b-.png")
std::string sanitiseFilename(const std::string& filename);

// sanitised naam ko unique banao ("photo.png" -> "photo-1767...-0.png")
std::string uniqueFilename(const std::string& filename);

// filename + bytes ko disk par store karo; key lautata hai
StoredUpload storeUpload(const Disk& disk, const std::string& filename,
                         const std::string& bytes, const std::string& prefix = "uploads",
                         bool imagesOnly = false);

} // namespace Storage
} // namespace nova
