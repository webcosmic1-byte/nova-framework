// ============================================================
//  nova::Api — response envelope + error codes (implementation)
// ============================================================

#include <nova/Api/Envelope.hpp>

namespace nova {
namespace Api {

const char* errorCodeName(ErrorCode code)
{
    switch (code) {
    case ErrorCode::Ok: return "OK";
    case ErrorCode::BadRequest: return "BAD_REQUEST";
    case ErrorCode::ValidationFailed: return "VALIDATION_FAILED";
    case ErrorCode::Unauthorized: return "UNAUTHORIZED";
    case ErrorCode::Forbidden: return "FORBIDDEN";
    case ErrorCode::NotFound: return "NOT_FOUND";
    case ErrorCode::MethodNotAllowed: return "METHOD_NOT_ALLOWED";
    case ErrorCode::Conflict: return "CONFLICT";
    case ErrorCode::TooManyRequests: return "TOO_MANY_REQUESTS";
    case ErrorCode::InternalError: return "INTERNAL_ERROR";
    case ErrorCode::NotImplemented: return "NOT_IMPLEMENTED";
    case ErrorCode::BadGateway: return "BAD_GATEWAY";
    case ErrorCode::ServiceUnavailable: return "SERVICE_UNAVAILABLE";
    case ErrorCode::WebhookSignatureInvalid: return "WEBHOOK_SIGNATURE_INVALID";
    case ErrorCode::WebhookExpired: return "WEBHOOK_EXPIRED";
    }
    return "UNKNOWN";
}

int errorCodeStatus(ErrorCode code)
{
    switch (code) {
    case ErrorCode::Ok: return Http::Status::OK;
    case ErrorCode::BadRequest: return Http::Status::BadRequest;
    case ErrorCode::ValidationFailed: return Http::Status::UnprocessableEntity;
    case ErrorCode::Unauthorized: return Http::Status::Unauthorized;
    case ErrorCode::WebhookSignatureInvalid: return Http::Status::Unauthorized;
    case ErrorCode::WebhookExpired: return Http::Status::Unauthorized;
    case ErrorCode::Forbidden: return Http::Status::Forbidden;
    case ErrorCode::NotFound: return Http::Status::NotFound;
    case ErrorCode::MethodNotAllowed: return Http::Status::MethodNotAllowed;
    case ErrorCode::Conflict: return Http::Status::Conflict;
    case ErrorCode::TooManyRequests: return Http::Status::TooManyRequests;
    case ErrorCode::InternalError: return Http::Status::InternalServerError;
    case ErrorCode::NotImplemented: return Http::Status::NotImplemented;
    case ErrorCode::BadGateway: return Http::Status::BadGateway;
    case ErrorCode::ServiceUnavailable: return Http::Status::ServiceUnavailable;
    }
    return Http::Status::InternalServerError;
}

ErrorCode errorCodeFromStatus(int status)
{
    switch (status) {
    case Http::Status::BadRequest: return ErrorCode::BadRequest;
    case Http::Status::Unauthorized: return ErrorCode::Unauthorized;
    case Http::Status::Forbidden: return ErrorCode::Forbidden;
    case Http::Status::NotFound: return ErrorCode::NotFound;
    case Http::Status::MethodNotAllowed: return ErrorCode::MethodNotAllowed;
    case Http::Status::Conflict: return ErrorCode::Conflict;
    case Http::Status::UnprocessableEntity: return ErrorCode::ValidationFailed;
    case Http::Status::TooManyRequests: return ErrorCode::TooManyRequests;
    case Http::Status::NotImplemented: return ErrorCode::NotImplemented;
    case Http::Status::BadGateway: return ErrorCode::BadGateway;
    case Http::Status::ServiceUnavailable: return ErrorCode::ServiceUnavailable;
    default: break;
    }
    if (status >= 400 && status < 500) return ErrorCode::BadRequest;
    return ErrorCode::InternalError;
}

ApiException::ApiException(ErrorCode code, const std::string& message, const Json& errors)
    : std::runtime_error(message), code_(code), errors_(errors)
{
}

int ApiException::status() const
{
    return errorCodeStatus(code_);
}

Json envelope(const Json& data, const std::string& message, ErrorCode code)
{
    Json body = Json::object();
    body["success"] = true;
    body["message"] = message;
    body["code"] = errorCodeName(code);
    body["data"] = data;
    return body;
}

Json envelopeError(ErrorCode code, const std::string& message, const Json& errors)
{
    Json body = Json::object();
    body["success"] = false;
    body["message"] = message;
    body["code"] = errorCodeName(code);
    if (errors.isObject() && !errors.empty()) body["errors"] = errors;
    return body;
}

Http::Response success(const Json& data, const std::string& message, ErrorCode code)
{
    return Http::Response::json(envelope(data, message, code), errorCodeStatus(code));
}

Http::Response failure(ErrorCode code, const std::string& message, const Json& errors)
{
    return Http::Response::json(envelopeError(code, message, errors), errorCodeStatus(code));
}

Http::Response fromException(const std::exception& error)
{
    if (const auto* api = dynamic_cast<const ApiException*>(&error)) {
        return failure(api->code(), api->what(), api->errors());
    }
    Json errors = Json::object();
    Json detail = Json::array();
    detail.pushBack(std::string(error.what()));
    errors["detail"] = detail;
    return failure(ErrorCode::InternalError, "Internal server error", errors);
}

Http::Response guarded(const std::function<Http::Response()>& fn)
{
    try {
        return fn();
    } catch (const std::exception& error) {
        return fromException(error);
    } catch (...) {
        return failure(ErrorCode::InternalError, "Internal server error");
    }
}

} // namespace Api
} // namespace nova
