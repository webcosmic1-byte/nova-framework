#pragma once

#include <stdexcept>
#include <string>

namespace nova {
namespace Mail {

// ============================================================
//  nova::Mail::MailError — mail module ka har error
//
//  SMTP server ne 5xx/4xx diya ho to `code()` me wahi code aata hai
//  aur `reply()` me server ka poora reply text (multi-line bhi).
//
//  Usage:
//      try {
//          client.send(message);
//      } catch (const nova::Mail::MailError& e) {
//          nova::Log::error(e.what() + " | code=" + std::to_string(e.code()));
//      }
// ============================================================
class MailError : public std::runtime_error {
public:
    explicit MailError(const std::string& message, int code = 0, const std::string& reply = "")
        : std::runtime_error(message), code_(code), reply_(reply)
    {
    }

    int code() const noexcept { return code_; }            // 0 = local error (socket / input)
    const std::string& reply() const noexcept { return reply_; }   // server ka reply text

private:
    int code_ = 0;
    std::string reply_;
};

} // namespace Mail
} // namespace nova
