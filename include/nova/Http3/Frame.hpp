#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

#include <nova/Http3/Varint.hpp>

namespace nova {
namespace Http3 {

// ============================================================
//  nova::Http3 — HTTP/3 frames (RFC 9114 §7)
//
//  Frame ka shape:
//      +--------------------------+
//      |  Type (varint)           |
//      |  Length (varint)         |
//      |  Frame Payload (*)       |   <- Length bytes
//      +--------------------------+
//
//  Type + Length dono QUIC varints hain (isliye Varint.hpp pehle aata hai).
//  Unknown frame type aane par FrameReader use chup-chaap skip kar deta hai
//  (RFC 9114 §9: unknown frame types ignore karne padte hain).
//
//  Usage:
//      std::string raw = nova::Http3::encodeFrame(nova::Http3::FrameType::Settings, payload);
//      nova::Http3::FrameReader reader;
//      reader.feed(raw);
//      nova::Http3::Frame frame;
//      while (reader.next(frame)) { ... }
// ============================================================

// RFC 9114 §7.2 ki frame types (jo HTTP/3 me define hain).
enum class FrameType : std::uint64_t {
    Data = 0x0,
    Headers = 0x1,
    CancelPush = 0x3,
    Settings = 0x4,
    PushPromise = 0x5,
    Goaway = 0x7,
    MaxPushId = 0xd
};

// Frame type ka naam (debug/log ke liye). Unknown par "UNKNOWN".
const char* frameTypeName(std::uint64_t type);

// Ek decoded frame — type aur payload (type unknown bhi ho sakta hai).
struct Frame {
    std::uint64_t type = 0;
    std::string payload;

    bool is(FrameType expected) const
    {
        return type == static_cast<std::uint64_t>(expected);
    }
};

// ---- encode ----

// Frame header: type varint + length varint.
std::string encodeFrameHeader(std::uint64_t type, std::uint64_t length);
// Poora frame (header + payload).
std::string encodeFrame(std::uint64_t type, const std::string& payload);

// Ready-made frame helpers (call site saaf rehta hai).
std::string encodeDataFrame(const std::string& payload);
std::string encodeHeadersFrame(const std::string& payload);
std::string encodeGoawayFrame(std::uint64_t streamIdOrPushId);
std::string encodeMaxPushIdFrame(std::uint64_t pushId);
std::string encodeCancelPushFrame(std::uint64_t pushId);
std::string encodeSettingsFrame(const std::string& settingsPayload);

// ---- decode header ----

// Frame header padho. true = mil gaya (pos aage badha), false = incomplete.
// `pos` sirf true par badhta hai.
bool decodeFrameHeader(const std::string& data, std::size_t& pos,
                       std::uint64_t& type, std::uint64_t& length);

// ---- streaming reader ----

// Bytes aate jaate hain, frame ek-ek nikalta hai. Beech me adhura frame
// buffer me pada rehta hai — jab tak poora na ho, next() false deta hai.
class FrameReader {
public:
    FrameReader() = default;

    // Nayi bytes daalo (adhura frame buffer me jud jata hai).
    void feed(const std::string& bytes);

    // Agla poora frame. false = aur data chahiye.
    // Unknown frame types bhi frame ke roop me nikalte hain — skip karna
    // caller (ya nextKnown) ka kaam hai.
    bool next(Frame& out);

    // Unknown frame types ko skip karke agla *known* frame do.
    // skipCount me kitne unknown skip hue (optional).
    bool nextKnown(Frame& out, std::size_t* skipCount = nullptr);

    // Kitni bytes abhi bhi buffer me padi hain.
    std::size_t buffered() const { return buffer_.size() - offset_; }
    void clear();

    // Ye frame type HTTP/3 me defined hai ya nahi.
    static bool isKnownType(std::uint64_t type);

private:
    std::string buffer_;
    std::size_t offset_ = 0;
};

// ---- SETTINGS (RFC 9114 §7.2.4) ----

// RFC 9114 + RFC 9204 ke setting identifiers.
enum class SettingId : std::uint64_t {
    QpackMaxTableCapacity = 0x1,
    MaxFieldSectionSize = 0x6,
    QpackBlockedStreams = 0x7
};

// SETTINGS payload ke andar: har setting = varint id + varint value.
// Jo setting samajh nahi aati use ignore kar diya jata hai (par
// `unknown` map me dekhne ke liye rakh li jati hai).
struct Settings {
    std::uint64_t qpackMaxTableCapacity = 0;
    std::uint64_t maxFieldSectionSize = 0;   // 0 = koi limit nahi
    std::uint64_t qpackBlockedStreams = 0;
    std::map<std::uint64_t, std::uint64_t> unknown;

    std::uint64_t get(std::uint64_t id) const;
    Settings& set(std::uint64_t id, std::uint64_t value);
};

// SETTINGS frame ka *payload* encode/decode (frame header alag se).
std::string encodeSettings(const Settings& settings);
bool decodeSettings(const std::string& payload, Settings& out);

// poora SETTINGS frame (header + payload) ek line me.
std::string encodeSettingsFrame(const Settings& settings);

} // namespace Http3
} // namespace nova
