#pragma once

#include <string>

#include <nova/Grpc/Metadata.hpp>
#include <nova/Grpc/Status.hpp>
#include <nova/Http/Http2.hpp>

namespace nova {
namespace Grpc {

// ============================================================
//  nova::Grpc::Client — Http2::Client ke upar ek unary gRPC call
//
//  Request:
//      HEADERS  :method POST, :path /pkg.Service/Method
//      DATA     encodeMessage(requestBytes)      (5 byte header + payload)
//  Response:
//      HEADERS  :status 200, content-type: application/grpc
//      DATA     encodeMessage(responseBytes)
//      HEADERS  grpc-status / grpc-message + END_STREAM   (trailers)
//
//  Usage:
//      nova::Grpc::Client client;
//      client.setHost("127.0.0.1").setPort(50051).setTimeout(3000);
//      std::string out;
//      nova::Grpc::Status st = client.call("/nova.echo.Echo/Say", "hello", out);
//      if (st.ok()) { /* out = response bytes */ }
//      else { st.name(); st.message(); }
//
//  Har call ek nayi TCP connection kholta hai (Http2::Client aisa hi hai).
//  Compression (grpc-encoding) supported nahi.
// ============================================================
class Client {
public:
    Client();

    Client& setHost(const std::string& host);
    Client& setPort(int port);
    Client& setTimeout(int milliseconds);

    // convenience: request bytes bhejo, response bytes lo, status wapas.
    // Transport error -> Code::Unavailable.
    Status call(const std::string& path, const std::string& requestBytes, std::string& responseOut);

    // transport ne kya kaha (aakhri call ka)
    const std::string& lastError() const { return lastError_; }
    int httpStatus() const { return httpStatus_; }
    // aakhri response ke trailers (grpc-status, grpc-message, ...)
    const Metadata& lastTrailers() const { return trailers_; }

private:
    Http::Http2::Client inner_;
    std::string lastError_;
    Metadata trailers_;
    int httpStatus_ = 0;
};

} // namespace Grpc
} // namespace nova
