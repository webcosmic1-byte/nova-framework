#pragma once

#include <stdexcept>
#include <string>

namespace nova {
namespace Storage {

// ============================================================
//  nova::Storage::StorageError — Storage module ka error
//
//  Galat key (path traversal), disk par write fail, ya S3 ki
//  galat config — sab yahi throw karte hain.
// ============================================================
class StorageError : public std::runtime_error {
public:
    explicit StorageError(const std::string& what) : std::runtime_error(what) {}
};

} // namespace Storage
} // namespace nova
