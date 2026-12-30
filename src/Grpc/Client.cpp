#include <nova/Grpc/Client.hpp>

#include <nova/Grpc/Message.hpp>

namespace nova {
namespace Grpc {

Client::Client() = default;

Client& Client::setHost(const std::string& host)
{
    inner_.setHost(host);
    return *this;
}

Client& Client::setPort(int port)
{
    inner_.setPort(port);
    return *this;
}

Client& Client::setTimeout(int milliseconds)
{
    inner_.setTimeout(milliseconds);
    return *this;
}

Status Client::call(const std::string& path, const std::string& requestBytes, std::string& responseOut)
{
    responseOut.clear();
    trailers_.clear();
    httpStatus_ = 0;
    lastError_.clear();

    // request ko gRPC frame me lapeto (5 byte header + protobuf bytes)
    const std::string framed = encodeMessage(requestBytes);

    Http::Http2::ClientResponse response;
    if (!inner_.request("POST", path, framed, response)) {
        lastError_ = inner_.lastError();
        return Status(Code::Unavailable, "grpc transport failed: " + lastError_);
    }

    httpStatus_ = response.status;
    // Http2::Client trailer HEADERS ko bhi headers list me daal deta hai,
    // isliye grpc-status/grpc-message yahi mil jate hain.
    for (const Http::Hpack::HeaderField& field : response.headers) {
        trailers_[field.name] = field.value;
    }

    if (response.status != 200) {
        return Status(Code::Internal, "unexpected http status " + std::to_string(response.status));
    }

    Status status = Status::fromTrailers(trailers_);
    if (!status.ok()) return status;   // error par body khaali hoti hai

    if (response.body.empty()) return status;   // OK, par response message nahi

    std::string payload;
    std::size_t consumed = 0;
    const FrameStatus framedStatus = decodeMessage(response.body, payload, consumed);
    if (framedStatus == FrameStatus::Compressed) {
        return Status(Code::Internal, "compressed responses are not supported");
    }
    if (framedStatus != FrameStatus::Ok) {
        return Status(Code::Internal, std::string("bad response frame: ") + frameStatusName(framedStatus));
    }
    responseOut = payload;
    return status;
}

} // namespace Grpc
} // namespace nova
