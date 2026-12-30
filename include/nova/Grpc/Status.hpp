#pragma once

#include <string>

#include <nova/Grpc/Metadata.hpp>

namespace nova {
namespace Grpc {

// ============================================================
//  nova::Grpc::Status — gRPC status code + message
//
//  Codes wahi hain jo gRPC spec me hain (0..16). Wire par ye do tarah se
//  aate hain:
//      grpc-status:  <code number>
//      grpc-message: <percent-encoded text>
//  aur ye dono TRAILERS me jaate hain (response ke end me, END_STREAM ke
//  saath wala HEADERS frame).
//
//  Usage:
//      nova::Grpc::Status st = nova::Grpc::Status::success();
//      nova::Grpc::Status bad(nova::Grpc::Code::NotFound, "user nahi mila");
//      bad.ok();               // false
//      bad.codeValue();        // 5
//      bad.name();             // "NOT_FOUND"
//      nova::Grpc::Metadata t = bad.toTrailers();
//      nova::Grpc::Status back = nova::Grpc::Status::fromTrailers(t);
// ============================================================
enum class Code : int {
    Ok = 0,
    Cancelled = 1,
    Unknown = 2,
    InvalidArgument = 3,
    DeadlineExceeded = 4,
    NotFound = 5,
    AlreadyExists = 6,
    PermissionDenied = 7,
    ResourceExhausted = 8,
    FailedPrecondition = 9,
    Aborted = 10,
    OutOfRange = 11,
    Unimplemented = 12,
    Internal = 13,
    Unavailable = 14,
    DataLoss = 15,
    Unauthenticated = 16
};

// sabse last valid code ka number (16)
constexpr int kLastStatusCode = 16;

// 0 -> "OK", 5 -> "NOT_FOUND" (gRPC spec wale naam)
const char* codeName(Code code);

// int -> Code; range se bahar ho to false
bool codeFromValue(int value, Code& out);

// "NOT_FOUND" / "NotFound" / "not_found" -> Code; na pehchaane to false
bool codeFromName(const std::string& name, Code& out);

// grpc-message percent encoding (gRPC spec: %x20-%x7E chhod kar sab %XX)
std::string percentEncode(const std::string& text);
std::string percentDecode(const std::string& text);

class Status {
public:
    Status() = default;                                    // OK
    Status(Code code, const std::string& message = "");

    static Status success();   // OK status (predicate ok() se alag naam hai)
    static Status error(Code code, const std::string& message = "");

    bool ok() const { return code_ == Code::Ok; }
    Code code() const { return code_; }
    int codeValue() const { return static_cast<int>(code_); }
    const std::string& message() const { return message_; }
    std::string name() const { return std::string(codeName(code_)); }

    // "NOT_FOUND: user nahi mila" (message khaali ho to sirf naam)
    std::string toString() const;

    // ---- trailers ----
    // grpc-status + (message ho to) grpc-message
    Metadata toTrailers() const;

    // trailers se status nikalo. grpc-status hi na mile to UNKNOWN
    // ("missing grpc-status") — gRPC me ise UNKNOWN maana jata hai.
    static Status fromTrailers(const Metadata& trailers);

private:
    Code code_ = Code::Ok;
    std::string message_;
};

} // namespace Grpc
} // namespace nova
