#pragma once

#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::ImageError — nova::Image ka galat input / galat format
//  (toota hua PNG, unknown format, galat dimensions, ...)
// ============================================================
class ImageError : public std::runtime_error {
public:
    explicit ImageError(const std::string& what) : std::runtime_error(what) {}
};

} // namespace nova
