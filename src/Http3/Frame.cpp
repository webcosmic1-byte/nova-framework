#include <nova/Http3/Frame.hpp>

#include <cstddef>
#include <cstdint>
#include <string>

namespace nova {
namespace Http3 {

const char* frameTypeName(std::uint64_t type)
{
    switch (type) {
    case 0x0: return "DATA";
    case 0x1: return "HEADERS";
    case 0x3: return "CANCEL_PUSH";
    case 0x4: return "SETTINGS";
    case 0x5: return "PUSH_PROMISE";
    case 0x7: return "GOAWAY";
    case 0xd: return "MAX_PUSH_ID";
    default: return "UNKNOWN";
    }
}

bool FrameReader::isKnownType(std::uint64_t type)
{
    switch (type) {
    case 0x0:
    case 0x1:
    case 0x3:
    case 0x4:
    case 0x5:
    case 0x7:
    case 0xd:
        return true;
    default:
        return false;
    }
}

// ---- encode ----

std::string encodeFrameHeader(std::uint64_t type, std::uint64_t length)
{
    std::string out;
    out.reserve(16);
    encodeVarint(type, out);
    encodeVarint(length, out);
    return out;
}

std::string encodeFrame(std::uint64_t type, const std::string& payload)
{
    std::string out = encodeFrameHeader(type, static_cast<std::uint64_t>(payload.size()));
    out += payload;
    return out;
}

std::string encodeDataFrame(const std::string& payload)
{
    return encodeFrame(static_cast<std::uint64_t>(FrameType::Data), payload);
}

std::string encodeHeadersFrame(const std::string& payload)
{
    return encodeFrame(static_cast<std::uint64_t>(FrameType::Headers), payload);
}

std::string encodeGoawayFrame(std::uint64_t streamIdOrPushId)
{
    std::string payload;
    encodeVarint(streamIdOrPushId, payload);
    return encodeFrame(static_cast<std::uint64_t>(FrameType::Goaway), payload);
}

std::string encodeMaxPushIdFrame(std::uint64_t pushId)
{
    std::string payload;
    encodeVarint(pushId, payload);
    return encodeFrame(static_cast<std::uint64_t>(FrameType::MaxPushId), payload);
}

std::string encodeCancelPushFrame(std::uint64_t pushId)
{
    std::string payload;
    encodeVarint(pushId, payload);
    return encodeFrame(static_cast<std::uint64_t>(FrameType::CancelPush), payload);
}

std::string encodeSettingsFrame(const std::string& settingsPayload)
{
    return encodeFrame(static_cast<std::uint64_t>(FrameType::Settings), settingsPayload);
}

// ---- decode ----

bool decodeFrameHeader(const std::string& data, std::size_t& pos,
                       std::uint64_t& type, std::uint64_t& length)
{
    std::size_t at = pos;
    std::uint64_t t = 0;
    std::uint64_t l = 0;
    if (!tryDecodeVarint(data, at, t)) {
        return false;
    }
    if (!tryDecodeVarint(data, at, l)) {
        return false;
    }
    type = t;
    length = l;
    pos = at;
    return true;
}

// ---- FrameReader ----

void FrameReader::feed(const std::string& bytes)
{
    if (offset_ > 0 && offset_ == buffer_.size()) {
        buffer_.clear();
        offset_ = 0;
    }
    buffer_ += bytes;
}

bool FrameReader::next(Frame& out)
{
    if (offset_ >= buffer_.size()) {
        return false;
    }

    std::size_t pos = offset_;
    std::uint64_t type = 0;
    std::uint64_t length = 0;
    if (!decodeFrameHeader(buffer_, pos, type, length)) {
        return false;          // header adhura
    }

    if (length > 0x7FFFFFFFULL) {
        // Itna bada frame payload memory me nahi rakh sakte — corrupt maano.
        clear();
        return false;
    }

    const std::size_t payloadSize = static_cast<std::size_t>(length);
    if (buffer_.size() - pos < payloadSize) {
        return false;          // payload adhura
    }

    out.type = type;
    out.payload.assign(buffer_, pos, payloadSize);
    offset_ = pos + payloadSize;
    return true;
}

bool FrameReader::nextKnown(Frame& out, std::size_t* skipCount)
{
    std::size_t skipped = 0;
    Frame frame;
    while (next(frame)) {
        if (isKnownType(frame.type)) {
            out = frame;
            if (skipCount != nullptr) {
                *skipCount = skipped;
            }
            return true;
        }
        ++skipped;
    }
    if (skipCount != nullptr) {
        *skipCount = skipped;
    }
    return false;
}

void FrameReader::clear()
{
    buffer_.clear();
    offset_ = 0;
}

// ---- SETTINGS ----

std::uint64_t Settings::get(std::uint64_t id) const
{
    switch (id) {
    case static_cast<std::uint64_t>(SettingId::QpackMaxTableCapacity):
        return qpackMaxTableCapacity;
    case static_cast<std::uint64_t>(SettingId::MaxFieldSectionSize):
        return maxFieldSectionSize;
    case static_cast<std::uint64_t>(SettingId::QpackBlockedStreams):
        return qpackBlockedStreams;
    default:
        break;
    }
    const auto it = unknown.find(id);
    return it == unknown.end() ? 0 : it->second;
}

Settings& Settings::set(std::uint64_t id, std::uint64_t value)
{
    switch (id) {
    case static_cast<std::uint64_t>(SettingId::QpackMaxTableCapacity):
        qpackMaxTableCapacity = value;
        return *this;
    case static_cast<std::uint64_t>(SettingId::MaxFieldSectionSize):
        maxFieldSectionSize = value;
        return *this;
    case static_cast<std::uint64_t>(SettingId::QpackBlockedStreams):
        qpackBlockedStreams = value;
        return *this;
    default:
        break;
    }
    unknown[id] = value;
    return *this;
}

std::string encodeSettings(const Settings& settings)
{
    std::string out;

    if (settings.qpackMaxTableCapacity != 0) {
        encodeVarint(static_cast<std::uint64_t>(SettingId::QpackMaxTableCapacity), out);
        encodeVarint(settings.qpackMaxTableCapacity, out);
    }
    if (settings.maxFieldSectionSize != 0) {
        encodeVarint(static_cast<std::uint64_t>(SettingId::MaxFieldSectionSize), out);
        encodeVarint(settings.maxFieldSectionSize, out);
    }
    if (settings.qpackBlockedStreams != 0) {
        encodeVarint(static_cast<std::uint64_t>(SettingId::QpackBlockedStreams), out);
        encodeVarint(settings.qpackBlockedStreams, out);
    }
    for (const auto& kv : settings.unknown) {
        encodeVarint(kv.first, out);
        encodeVarint(kv.second, out);
    }
    return out;
}

bool decodeSettings(const std::string& payload, Settings& out)
{
    Settings parsed;
    std::size_t pos = 0;
    while (pos < payload.size()) {
        std::uint64_t id = 0;
        std::uint64_t value = 0;
        if (!tryDecodeVarint(payload, pos, id)) {
            return false;
        }
        if (!tryDecodeVarint(payload, pos, value)) {
            return false;
        }
        // RFC 9114 §7.2.4: jo setting samajh na aaye, use ignore karo.
        // Hum use "unknown" me rakh lete hain taaki test me dikh sake,
        // par behaviour par koi asar nahi padta.
        parsed.set(id, value);
    }
    out = parsed;
    return true;
}

std::string encodeSettingsFrame(const Settings& settings)
{
    return encodeFrame(static_cast<std::uint64_t>(FrameType::Settings), encodeSettings(settings));
}

} // namespace Http3
} // namespace nova
