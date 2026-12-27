// ============================================================
//  nova::Error — implementation
// ============================================================

#include <nova/Result.hpp>

namespace nova {

Error::Error(const char* message) : code_(0), message_(message == nullptr ? "" : message) {}

Error::Error(const std::string& message) : code_(0), message_(message) {}

Error::Error(int code, const std::string& message) : code_(code), message_(message) {}

std::string Error::toString() const
{
    if (code_ != 0) return "[" + std::to_string(code_) + "] " + message_;
    return message_;
}

} // namespace nova
