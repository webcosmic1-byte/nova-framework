#pragma once

#include <stdexcept>
#include <string>

namespace nova {
namespace Xlsx {

// ============================================================
//  nova::Xlsx::XlsxError — .xlsx likhne/padhne me kuch galat
// ============================================================
class XlsxError : public std::runtime_error {
public:
    explicit XlsxError(const std::string& what) : std::runtime_error(what) {}
};

} // namespace Xlsx
} // namespace nova
