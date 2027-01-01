#pragma once

#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::PdfError — PDF likhne/padhne me kuch galat
// ============================================================
class PdfError : public std::runtime_error {
public:
    explicit PdfError(const std::string& what) : std::runtime_error(what) {}
};

} // namespace nova
