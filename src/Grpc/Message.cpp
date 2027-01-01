#include <nova/Grpc/Message.hpp>

#include <cstdint>

namespace nova {
namespace Grpc {

namespace {

std::uint32_t readBigEndian32(const std::string& buffer, std::size_t offset)
{
    const unsigned char* p = reinterpret_cast<const unsigned char*>(buffer.data() + offset);
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

void writeBigEndian32(std::string& out, std::uint32_t value)
{
    out.push_back(static_cast<char>((value >> 24) & 0xFF));
    out.push_back(static_cast<char>((value >> 16) & 0xFF));
    out.push_back(static_cast<char>((value >> 8) & 0xFF));
    out.push_back(static_cast<char>(value & 0xFF));
}

} // namespace

std::string encodeMessage(const std::string& payload)
{
    std::string out;
    out.reserve(kMessageHeaderSize + payload.size());
    out.push_back(static_cast<char>(0));   // compressed flag: 0 = nahi
    writeBigEndian32(out, static_cast<std::uint32_t>(payload.size()));
    out += payload;
    return out;
}

std::string encodeMessages(const std::vector<std::string>& payloads)
{
    std::string out;
    for (const std::string& payload : payloads) out += encodeMessage(payload);
    return out;
}

bool isCompressedFrame(const std::string& buffer)
{
    if (buffer.size() < kMessageHeaderSize) return false;
    return buffer[0] == 1;
}

FrameStatus decodeMessage(const std::string& buffer, std::string& payloadOut, std::size_t& consumed,
                          std::size_t maxSize)
{
    consumed = 0;
    if (buffer.size() < kMessageHeaderSize) return FrameStatus::Incomplete;
    // gRPC wire spec: compressed flag sirf 0 (uncompressed) ya 1 (compressed) ho
    // sakta hai. 2-255 protocol error hai — pehle har non-zero byte ko
    // "compressed" maan liya jata tha.
    const unsigned char flag = static_cast<unsigned char>(buffer[0]);
    if (flag == 1) return FrameStatus::Compressed;        // compression supported nahi
    if (flag != 0) return FrameStatus::InvalidFlag;

    const std::uint32_t length = readBigEndian32(buffer, 1);
    if (static_cast<std::size_t>(length) > maxSize) return FrameStatus::TooLarge;
    if (buffer.size() < kMessageHeaderSize + static_cast<std::size_t>(length)) {
        return FrameStatus::Incomplete;   // length bolta hai zyada, bytes kam
    }

    payloadOut = buffer.substr(kMessageHeaderSize, static_cast<std::size_t>(length));
    consumed = kMessageHeaderSize + static_cast<std::size_t>(length);
    return FrameStatus::Ok;
}

bool decodeMessages(const std::string& buffer, std::vector<std::string>& out, std::string* errorOut,
                    std::size_t maxSize)
{
    std::size_t offset = 0;
    while (offset < buffer.size()) {
        std::string payload;
        std::size_t consumed = 0;
        const FrameStatus status = decodeMessage(buffer.substr(offset), payload, consumed, maxSize);
        if (status != FrameStatus::Ok) {
            if (errorOut != nullptr) {
                *errorOut = std::string("frame ") + frameStatusName(status) + " at offset " +
                            std::to_string(offset);
            }
            return false;
        }
        out.push_back(std::move(payload));
        offset += consumed;
    }
    return true;
}

const char* frameStatusName(FrameStatus status)
{
    switch (status) {
    case FrameStatus::Ok: return "ok";
    case FrameStatus::Incomplete: return "incomplete";
    case FrameStatus::Compressed: return "compressed";
    case FrameStatus::TooLarge: return "too-large";
    case FrameStatus::InvalidFlag: return "invalid-flag";
    }
    return "unknown";
}

} // namespace Grpc
} // namespace nova
