#pragma once

#include <functional>
#include <stdexcept>
#include <string>

#include <nova/Http/Response.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Api {

// ============================================================
//  nova::Api — response envelope + error codes
//
//  Ek hi shape har response me:
//      success -> { "success": true,  "message": "OK",  "code": "OK",  "data": {...} }
//      failure -> { "success": false, "message": "...", "code": "NOT_FOUND", "errors": {...} }
//
//  Usage:
//      return nova::Api::success({{"id", 7}});
//      return nova::Api::failure(nova::Api::ErrorCode::NotFound, "User nahi mila");
//      return nova::Api::guarded([&] { return doKaam(); });   // exception -> JSON error
// ============================================================

enum class ErrorCode {
    Ok = 0,
    BadRequest,
    ValidationFailed,
    Unauthorized,
    Forbidden,
    NotFound,
    MethodNotAllowed,
    Conflict,
    TooManyRequests,
    InternalError,
    NotImplemented,
    BadGateway,
    ServiceUnavailable,
    WebhookSignatureInvalid,
    WebhookExpired
};

// "OK", "VALIDATION_FAILED", "NOT_FOUND", ...
const char* errorCodeName(ErrorCode code);
// enum -> HTTP status (ValidationFailed -> 422, NotFound -> 404, ...)
int errorCodeStatus(ErrorCode code);
// HTTP status -> enum (500 -> InternalError, ...)
ErrorCode errorCodeFromStatus(int status);

// ApiException: handler me throw karo, guarded() JSON error bana dega
class ApiException : public std::runtime_error {
public:
    ApiException(ErrorCode code, const std::string& message, const Json& errors = Json());
    ErrorCode code() const { return code_; }
    int status() const;
    const Json& errors() const { return errors_; }

private:
    ErrorCode code_;
    Json errors_;
};

// ---- envelope builders ----
Json envelope(const Json& data, const std::string& message = "OK",
              ErrorCode code = ErrorCode::Ok);
Json envelopeError(ErrorCode code, const std::string& message, const Json& errors = Json());

Http::Response success(const Json& data = Json::object(), const std::string& message = "OK",
                       ErrorCode code = ErrorCode::Ok);
Http::Response failure(ErrorCode code, const std::string& message, const Json& errors = Json());

// exception -> JSON error (ApiException apna code rakhta hai, baaki -> 500)
Http::Response fromException(const std::exception& error);

// fn chalao; jo bhi exception nikle usko JSON error response me badal do
Http::Response guarded(const std::function<Http::Response()>& fn);

} // namespace Api
} // namespace nova
