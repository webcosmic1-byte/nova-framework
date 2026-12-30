#include <nova/Grpc/Codec.hpp>

#include <nova/Format/FormatError.hpp>

namespace nova {
namespace Grpc {
namespace Codec {

std::string encode(const Protobuf::Schema& schema, const Json& message)
{
    return Protobuf::encode(schema, message);
}

Json decode(const Protobuf::Schema& schema, std::string_view bytes)
{
    return Protobuf::decode(schema, bytes);
}

std::string encodeMessage(const Protobuf::Schema& schema, const Json& message)
{
    return Grpc::encodeMessage(Protobuf::encode(schema, message));
}

Json decodeMessage(const Protobuf::Schema& schema, const std::string& framed)
{
    std::string payload;
    std::size_t consumed = 0;
    const FrameStatus status = Grpc::decodeMessage(framed, payload, consumed);
    if (status != FrameStatus::Ok) {
        throw FormatError(std::string("grpc frame: ") + frameStatusName(status));
    }
    return Protobuf::decode(schema, payload);
}

} // namespace Codec
} // namespace Grpc
} // namespace nova
