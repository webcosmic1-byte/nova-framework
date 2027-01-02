// ============================================================
//  nova::Http::Http2 — frame codec + h2c ServerSession + chhota client
// ============================================================

#include <nova/Http/Http2.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <cerrno>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <sys/time.h>
#  include <unistd.h>
#endif

namespace nova {
namespace Http {
namespace Http2 {

// ============================================================
//  chhote helpers
// ============================================================

namespace {

inline void put16(std::string& out, std::uint32_t v)
{
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
    out.push_back(static_cast<char>(v & 0xFF));
}

inline void put32(std::string& out, std::uint32_t v)
{
    out.push_back(static_cast<char>((v >> 24) & 0xFF));
    out.push_back(static_cast<char>((v >> 16) & 0xFF));
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
    out.push_back(static_cast<char>(v & 0xFF));
}

inline std::uint32_t get16(const std::string& s, std::size_t off)
{
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(s[off])) << 8) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(s[off + 1]));
}

inline std::uint32_t get32(const std::string& s, std::size_t off)
{
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(s[off])) << 24) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(s[off + 1])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(s[off + 2])) << 8) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(s[off + 3]));
}

std::string lowerAscii(const std::string& s)
{
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool isHopByHop(const std::string& name)
{
    return name == "connection" || name == "keep-alive" || name == "transfer-encoding" ||
           name == "upgrade" || name == "proxy-connection" || name == "content-length";
}

// CR / LF / NUL wale text se header injection hota hai
bool badFieldText(const std::string& text)
{
    return text.find('\r') != std::string::npos || text.find('\n') != std::string::npos ||
           text.find('\0') != std::string::npos;
}

// HPACK se decode hue field ko Request::addHeader() tak bhejne se pehle yahi
// check hota hai. Hpack::Decoder khaali name aur CR/LF wali value khushi se
// decode kar deta hai, par Request::addHeader() unhi par HttpError throw karta
// hai — aur feed() event-loop thread se chalta hai, to waha escape hua
// exception = std::terminate (ek HEADERS frame poora server uda deta tha).
bool badRequestField(const Hpack::HeaderField& h)
{
    if (h.name.empty()) return true;
    if (badFieldText(h.name) || badFieldText(h.value)) return true;
    // ':' sirf pseudo header ke shuru me allowed hai (":path"), naam me kabhi nahi
    const std::size_t colon = h.name.find(':');
    if (colon != std::string::npos && colon != 0) return true;
    return false;
}

} // namespace

const std::string& preface()
{
    static const std::string kPreface = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";
    return kPreface;
}

// ============================================================
//  frame header (9 bytes)
// ============================================================

std::string encodeFrameHeader(std::uint32_t length, std::uint8_t type, std::uint8_t flags,
                              std::uint32_t streamId)
{
    std::string out;
    out.reserve(9);
    out.push_back(static_cast<char>((length >> 16) & 0xFF));
    out.push_back(static_cast<char>((length >> 8) & 0xFF));
    out.push_back(static_cast<char>(length & 0xFF));
    out.push_back(static_cast<char>(type));
    out.push_back(static_cast<char>(flags));
    const std::uint32_t sid = streamId & 0x7FFFFFFFu;   // R bit hamesha 0
    out.push_back(static_cast<char>((sid >> 24) & 0x7F));
    out.push_back(static_cast<char>((sid >> 16) & 0xFF));
    out.push_back(static_cast<char>((sid >> 8) & 0xFF));
    out.push_back(static_cast<char>(sid & 0xFF));
    return out;
}

bool decodeFrameHeader(const char* data, std::size_t len, FrameHeader& out)
{
    if (data == nullptr || len < 9) return false;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(data);
    out.length = (static_cast<std::uint32_t>(p[0]) << 16) | (static_cast<std::uint32_t>(p[1]) << 8) |
                 static_cast<std::uint32_t>(p[2]);
    out.type = p[3];
    out.flags = p[4];
    out.streamId = (static_cast<std::uint32_t>(p[5] & 0x7Fu) << 24) |
                   (static_cast<std::uint32_t>(p[6]) << 16) |
                   (static_cast<std::uint32_t>(p[7]) << 8) | static_cast<std::uint32_t>(p[8]);
    return true;
}

int parseFrame(const std::string& buffer, Frame& out, std::size_t& consumed, std::uint32_t maxFrameSize)
{
    consumed = 0;
    if (buffer.size() < 9) return 0;
    FrameHeader header;
    if (!decodeFrameHeader(buffer.data(), buffer.size(), header)) return 0;
    if (header.length > maxFrameSize) return -1;            // FRAME_SIZE_ERROR
    if (buffer.size() < 9 + static_cast<std::size_t>(header.length)) return 0;
    out.type = header.type;
    out.flags = header.flags;
    out.streamId = header.streamId;
    out.payload = buffer.substr(9, header.length);
    consumed = 9 + static_cast<std::size_t>(header.length);
    return 1;
}

std::string Frame::serialize() const
{
    return encodeFrameHeader(length(), type, flags, streamId) + payload;
}

// ============================================================
//  payload parsing
// ============================================================

bool parseDataPayload(const Frame& f, std::string& data)
{
    if (f.type != FrameData) return false;
    std::string payload = f.payload;
    if ((f.flags & FlagPadded) != 0) {
        if (payload.empty()) return false;
        const std::size_t pad = static_cast<unsigned char>(payload[0]);
        if (pad > payload.size() - 1) return false;
        payload = payload.substr(1, payload.size() - 1 - pad);
    }
    data = payload;
    return true;
}

bool parseHeadersPayload(const Frame& f, std::string& headerBlock, bool* hasPriority,
                         std::uint32_t* depStream, std::uint8_t* weight, bool* exclusive)
{
    if (f.type != FrameHeaders) return false;
    std::string payload = f.payload;
    if ((f.flags & FlagPadded) != 0) {
        if (payload.empty()) return false;
        const std::size_t pad = static_cast<unsigned char>(payload[0]);
        if (pad > payload.size() - 1) return false;
        payload = payload.substr(1, payload.size() - 1 - pad);
    }
    bool prio = false;
    if ((f.flags & FlagPriority) != 0) {
        if (payload.size() < 5) return false;
        prio = true;
        const std::uint32_t raw = get32(payload, 0);
        if (depStream != nullptr) *depStream = raw & 0x7FFFFFFFu;
        if (exclusive != nullptr) *exclusive = (raw & 0x80000000u) != 0;
        if (weight != nullptr) *weight = static_cast<std::uint8_t>(static_cast<unsigned char>(payload[4]));
        payload = payload.substr(5);
    }
    if (hasPriority != nullptr) *hasPriority = prio;
    headerBlock = payload;
    return true;
}

bool parseSettingsPayload(const std::string& payload,
                          std::vector<std::pair<std::uint16_t, std::uint32_t>>& out)
{
    out.clear();
    if (payload.size() % 6 != 0) return false;
    for (std::size_t i = 0; i + 6 <= payload.size(); i += 6) {
        const std::uint16_t id = static_cast<std::uint16_t>(get16(payload, i));
        const std::uint32_t value = get32(payload, i + 2);
        out.emplace_back(id, value);
    }
    return true;
}

bool parsePingPayload(const std::string& payload, std::uint64_t& opaque)
{
    if (payload.size() != 8) return false;
    opaque = (static_cast<std::uint64_t>(get32(payload, 0)) << 32) | get32(payload, 4);
    return true;
}

bool parseGoawayPayload(const std::string& payload, std::uint32_t& lastStreamId,
                        std::uint32_t& errorCode, std::string& debugData)
{
    if (payload.size() < 8) return false;
    lastStreamId = get32(payload, 0) & 0x7FFFFFFFu;
    errorCode = get32(payload, 4);
    debugData = payload.substr(8);
    return true;
}

bool parseWindowUpdatePayload(const std::string& payload, std::uint32_t& increment)
{
    if (payload.size() != 4) return false;
    increment = get32(payload, 0) & 0x7FFFFFFFu;
    return true;
}

bool parseRstStreamPayload(const std::string& payload, std::uint32_t& errorCode)
{
    if (payload.size() != 4) return false;
    errorCode = get32(payload, 0);
    return true;
}

bool parsePriorityPayload(const std::string& payload, std::uint32_t& depStream, std::uint8_t& weight,
                          bool& exclusive)
{
    if (payload.size() != 5) return false;
    const std::uint32_t raw = get32(payload, 0);
    depStream = raw & 0x7FFFFFFFu;
    exclusive = (raw & 0x80000000u) != 0;
    weight = static_cast<std::uint8_t>(static_cast<unsigned char>(payload[4]));
    return true;
}

// ============================================================
//  payload builders + frame factories
// ============================================================

std::string buildSettingsPayload(const std::vector<std::pair<std::uint16_t, std::uint32_t>>& settings)
{
    std::string out;
    for (const auto& s : settings) {
        put16(out, s.first);
        put32(out, s.second);
    }
    return out;
}

std::string buildPingPayload(std::uint64_t opaque)
{
    std::string out;
    put32(out, static_cast<std::uint32_t>(opaque >> 32));
    put32(out, static_cast<std::uint32_t>(opaque & 0xFFFFFFFFu));
    return out;
}

Frame makeSettings(const std::vector<std::pair<std::uint16_t, std::uint32_t>>& settings)
{
    Frame f;
    f.type = FrameSettings;
    f.streamId = 0;
    f.payload = buildSettingsPayload(settings);
    return f;
}

Frame makeSettingsAck()
{
    Frame f;
    f.type = FrameSettings;
    f.flags = FlagAck;
    f.streamId = 0;
    return f;
}

Frame makePing(std::uint64_t opaque, bool ack)
{
    Frame f;
    f.type = FramePing;
    f.flags = ack ? FlagAck : 0;
    f.streamId = 0;
    f.payload = buildPingPayload(opaque);
    return f;
}

Frame makeGoaway(std::uint32_t lastStreamId, std::uint32_t errorCode, const std::string& debugData)
{
    Frame f;
    f.type = FrameGoaway;
    f.streamId = 0;
    put32(f.payload, lastStreamId & 0x7FFFFFFFu);
    put32(f.payload, errorCode);
    f.payload += debugData;
    return f;
}

Frame makeRstStream(std::uint32_t streamId, std::uint32_t errorCode)
{
    Frame f;
    f.type = FrameRstStream;
    f.streamId = streamId;
    put32(f.payload, errorCode);
    return f;
}

Frame makeWindowUpdate(std::uint32_t streamId, std::uint32_t increment)
{
    Frame f;
    f.type = FrameWindowUpdate;
    f.streamId = streamId;
    put32(f.payload, increment & 0x7FFFFFFFu);
    return f;
}

Frame makeData(std::uint32_t streamId, const std::string& data, bool endStream)
{
    Frame f;
    f.type = FrameData;
    f.streamId = streamId;
    f.flags = endStream ? FlagEndStream : 0;
    f.payload = data;
    return f;
}

Frame makeHeaders(std::uint32_t streamId, const std::string& headerBlock, bool endStream, bool endHeaders)
{
    Frame f;
    f.type = FrameHeaders;
    f.streamId = streamId;
    f.flags = 0;
    if (endStream) f.flags |= FlagEndStream;
    if (endHeaders) f.flags |= FlagEndHeaders;
    f.payload = headerBlock;
    return f;
}

Frame makePriority(std::uint32_t streamId, std::uint32_t depStream, std::uint8_t weight, bool exclusive)
{
    Frame f;
    f.type = FramePriority;
    f.streamId = streamId;
    put32(f.payload, (depStream & 0x7FFFFFFFu) | (exclusive ? 0x80000000u : 0u));
    f.payload.push_back(static_cast<char>(weight));
    return f;
}

// ============================================================
//  ServerSession
// ============================================================

ServerSession::ServerSession(Emit emit, Handle handle)
    : emit_(std::move(emit)), handle_(std::move(handle))
{
}

void ServerSession::send(std::uint32_t streamId, std::uint8_t type, std::uint8_t flags,
                         const std::string& payload)
{
    if (!emit_) return;
    Frame f;
    f.type = type;
    f.flags = flags;
    f.streamId = streamId;
    f.payload = payload;
    emit_(f.serialize());
}

void ServerSession::start()
{
    if (started_) return;
    started_ = true;
    // apni settings: header table 4096, push band (h2c server push nahi karta),
    // max concurrent 100, initial window default, max frame 16384
    emit_(makeSettings({{SettingHeaderTableSize, 4096},
                        {SettingEnablePush, 0},
                        {SettingMaxConcurrentStreams, static_cast<std::uint32_t>(kMaxConcurrentStreams)},
                        {SettingMaxFrameSize, kDefaultMaxFrameSize}})
              .serialize());
}

void ServerSession::fail(std::uint32_t errorCode, const std::string& debug)
{
    if (failed_) return;
    failed_ = true;
    emit_(makeGoaway(lastStreamId_, errorCode, debug).serialize());
    goawaySent_ = true;
}

void ServerSession::sendError(std::uint32_t streamId, std::uint32_t code, const std::string& debug)
{
    emit_(makeRstStream(streamId, code).serialize());
    (void)debug;
}

void ServerSession::shutdown()
{
    if (goawaySent_) return;
    goawaySent_ = true;
    emit_(makeGoaway(lastStreamId_, ErrNoError, "shutdown").serialize());
}

void ServerSession::feed(const std::string& bytes)
{
    if (failed_) return;
    in_.append(bytes);

    if (!prefaceDone_) {
        // preface 24 bytes ka hota hai — pehle wahi kaato
        if (in_.size() < kPrefaceSize) return;
        if (in_.compare(0, kPrefaceSize, preface()) != 0) {
            fail(ErrProtocolError, "bad preface");
            return;
        }
        in_.erase(0, kPrefaceSize);
        prefaceDone_ = true;
        start();
    }

    for (;;) {
        Frame f;
        std::size_t consumed = 0;
        const int rc = parseFrame(in_, f, consumed, kDefaultMaxFrameSize);
        if (rc == 0) break;
        if (rc < 0) {
            fail(ErrFrameSizeError, "frame too large");
            return;
        }
        in_.erase(0, consumed);
        onFrame(f);
        if (failed_) return;
    }
}

std::uint32_t ServerSession::peerSetting(std::uint16_t id, std::uint32_t fallback) const
{
    const auto it = peerSettings_.find(id);
    return it == peerSettings_.end() ? fallback : it->second;
}

void ServerSession::onFrame(const Frame& f)
{
    // CONTINUATION ka wait chal raha ho to sirf wahi allowed hai
    if (pendingContinuationStream_ != 0) {
        if (f.type != FrameContinuation || f.streamId != pendingContinuationStream_) {
            fail(ErrProtocolError, "expected CONTINUATION");
            return;
        }
        onContinuation(f);
        return;
    }

    switch (f.type) {
    case FrameData: onData(f); break;
    case FrameHeaders: onHeaders(f); break;
    case FramePriority: break;                        // priority ignore (deprecated)
    case FrameRstStream: onRstStream(f); break;
    case FrameSettings: onSettings(f); break;
    case FramePing: onPing(f); break;
    case FrameGoaway: onGoaway(f); break;
    case FrameWindowUpdate: onWindowUpdate(f); break;
    case FrameContinuation: fail(ErrProtocolError, "unexpected CONTINUATION"); break;
    default: break;                                   // unknown type -> ignore (RFC 7540 §4.1)
    }
}

void ServerSession::onSettings(const Frame& f)
{
    if (f.streamId != 0) {
        fail(ErrProtocolError, "SETTINGS on stream");
        return;
    }
    if ((f.flags & FlagAck) != 0) return;             // ACK — kuch nahi karna
    std::vector<std::pair<std::uint16_t, std::uint32_t>> settings;
    if (!parseSettingsPayload(f.payload, settings)) {
        fail(ErrFrameSizeError, "bad SETTINGS length");
        return;
    }
    for (const auto& s : settings) {
        if (s.first == SettingInitialWindowSize && s.second > 0x7FFFFFFFu) {
            fail(ErrFlowControlError, "bad INITIAL_WINDOW_SIZE");
            return;
        }
        if (s.first == SettingMaxFrameSize && (s.second < 16384 || s.second > 16777215)) {
            fail(ErrProtocolError, "bad MAX_FRAME_SIZE");
            return;
        }
    }

    // INITIAL_WINDOW_SIZE badla to har khuli stream ka send window delta se
    // adjust hota hai (RFC 7540 §6.9.2). Pehle ye setting store hi hoti thi
    // aur bhejne me use nahi hoti thi.
    std::int64_t windowDelta = 0;
    bool windowChanged = false;
    for (const auto& s : settings) {
        if (s.first == SettingInitialWindowSize) {
            windowDelta = static_cast<std::int64_t>(s.second) - peerInitialWindow_;
            peerInitialWindow_ = static_cast<std::int64_t>(s.second);
            windowChanged = true;
        }
        if (s.first == SettingMaxFrameSize) {
            peerMaxFrameSize_ = s.second;
        }
        peerSettings_[s.first] = s.second;
    }

    if (windowChanged && windowDelta != 0) {
        // window 2^31-1 se aage nahi ja sakta -> FLOW_CONTROL_ERROR
        for (const auto& kv : streams_) {
            if (kv.second.sendWindow + windowDelta > 0x7FFFFFFF) {
                fail(ErrFlowControlError, "stream window overflow");
                return;
            }
        }
        for (auto& kv : streams_) kv.second.sendWindow += windowDelta;
    }

    emit_(makeSettingsAck().serialize());

    // window khul gaya ho to jo body ruki thi wo ab bhejo
    if (windowChanged && windowDelta > 0) flushAll();
}

void ServerSession::onPing(const Frame& f)
{
    if (f.streamId != 0 || f.payload.size() != 8) {
        fail(ErrProtocolError, "bad PING");
        return;
    }
    if ((f.flags & FlagAck) != 0) return;
    send(0, FramePing, FlagAck, f.payload);           // wahi 8 bytes wapas
}

void ServerSession::onWindowUpdate(const Frame& f)
{
    std::uint32_t increment = 0;
    if (!parseWindowUpdatePayload(f.payload, increment)) {
        fail(ErrFrameSizeError, "bad WINDOW_UPDATE");
        return;
    }
    // RFC 7540 §6.9: increment 0 = PROTOCOL_ERROR. Pehle ye chup-chaap accept
    // ho jata tha. Connection (stream 0) par ye connection error hai, stream par
    // RST_STREAM.
    if (increment == 0) {
        if (f.streamId == 0) {
            fail(ErrProtocolError, "WINDOW_UPDATE increment 0");
            return;
        }
        sendError(f.streamId, ErrProtocolError, "WINDOW_UPDATE increment 0");
        streams_.erase(f.streamId);
        return;
    }
    if (f.streamId == 0) {
        // connection send window
        if (connSendWindow_ + static_cast<std::int64_t>(increment) > 0x7FFFFFFF) {
            fail(ErrFlowControlError, "connection window overflow");
            return;
        }
        connSendWindow_ += static_cast<std::int64_t>(increment);
        flushAll();
        return;
    }
    // band/unknown stream ka WINDOW_UPDATE — ignore (error nahi)
    auto it = streams_.find(f.streamId);
    if (it == streams_.end()) return;
    if (it->second.sendWindow + static_cast<std::int64_t>(increment) > 0x7FFFFFFF) {
        sendError(f.streamId, ErrFlowControlError, "stream window overflow");
        streams_.erase(it);
        return;
    }
    it->second.sendWindow += static_cast<std::int64_t>(increment);
    flushStream(f.streamId);
}

void ServerSession::onRstStream(const Frame& f)
{
    streams_.erase(f.streamId);
}

void ServerSession::onGoaway(const Frame& f)
{
    (void)f;
    goawaySent_ = true;                               // peer ne band kiya
}

void ServerSession::onHeaders(const Frame& f)
{
    if (f.streamId == 0) {
        fail(ErrProtocolError, "HEADERS on stream 0");
        return;
    }
    // client ke streams odd hote hain (RFC 7540 §5.1.1) — even id = PROTOCOL_ERROR
    if ((f.streamId & 1u) == 0) {
        fail(ErrProtocolError, "client stream id even");
        return;
    }
    std::string block;
    if (!parseHeadersPayload(f, block)) {
        fail(ErrProtocolError, "bad HEADERS payload");
        return;
    }

    auto existing = streams_.find(f.streamId);
    const bool isNew = (existing == streams_.end());
    if (isNew) {
        // naya stream purane lastStreamId se bada hona chahiye (monotonic)
        if (f.streamId <= lastStreamId_) {
            fail(ErrProtocolError, "stream id decreasing");
            return;
        }
        if (activeStreamCount() >= kMaxConcurrentStreams) {
            // apna advertised MAX_CONCURRENT_STREAMS — naya stream refuse karo.
            // Header block decode karna phir bhi zaroori hai (HPACK table sync),
            // isliye state rakh kar END_HEADERS par decode + RST_STREAM karte hain.
            StreamState& refused = streams_[f.streamId];
            refused.refused = true;
            refused.headerBlock += block;
            if (refused.headerBlock.size() > kMaxHeaderBlockSize) {
                fail(ErrEnhanceYourCalm, "header block too large");
                return;
            }
            if ((f.flags & FlagEndStream) != 0) refused.endStream = true;
            if ((f.flags & FlagEndHeaders) == 0) {
                pendingContinuationStream_ = f.streamId;
                return;
            }
            finishHeaderBlock(f.streamId);
            return;
        }
        lastStreamId_ = f.streamId;
    }

    StreamState& st = streams_[f.streamId];
    st.gotHeaders = true;
    // naya stream peer ke INITIAL_WINDOW_SIZE se shuru hota hai (RFC 7540 §6.9.2)
    if (isNew) st.sendWindow = peerInitialWindow_;
    st.headerBlock += block;
    if (st.headerBlock.size() > kMaxHeaderBlockSize) {
        // buffered header block ka cap — peer hume flood kar raha hai
        fail(ErrEnhanceYourCalm, "header block too large");
        return;
    }
    if ((f.flags & FlagEndStream) != 0) st.endStream = true;

    if ((f.flags & FlagEndHeaders) == 0) {
        pendingContinuationStream_ = f.streamId;      // CONTINUATION me baaki aayega
        return;
    }
    finishHeaderBlock(f.streamId);
}

void ServerSession::onContinuation(const Frame& f)
{
    StreamState& st = streams_[f.streamId];
    st.headerBlock += f.payload;
    if (st.headerBlock.size() > kMaxHeaderBlockSize) {
        fail(ErrEnhanceYourCalm, "header block too large");
        return;
    }
    if ((f.flags & FlagEndHeaders) != 0) {
        pendingContinuationStream_ = 0;
        finishHeaderBlock(f.streamId);
    }
}

// HPACK ki dynamic table poore connection me shared hai — block ka decode
// hamesha ARRIVAL order me hona chahiye. Pehle decode stream ke complete hone
// (endStream) par hota tha, to body ka intezaar karta stream baad ke stream se
// pehle decode ho jata tha -> index mismatch / galat headers. Ab block poora
// aate hi decode hota hai, dispatch baad me (jab stream complete ho).
void ServerSession::finishHeaderBlock(std::uint32_t streamId)
{
    auto it = streams_.find(streamId);
    if (it == streams_.end()) return;
    StreamState& st = it->second;
    if (st.refused) {
        std::vector<Hpack::HeaderField> ignored;
        if (!decoder_.decode(st.headerBlock, ignored)) {
            fail(ErrCompressionError, "bad header block");
            return;
        }
        st.headerBlock.clear();
        sendError(streamId, ErrRefusedStream, "too many concurrent streams");
        streams_.erase(it);
        return;
    }
    if (!st.decoded) {
        std::vector<Hpack::HeaderField> fields;
        if (!decoder_.decode(st.headerBlock, fields)) {
            fail(ErrCompressionError, "bad header block");
            return;
        }
        st.headerBlock.clear();
        // Decode ho gaya (HPACK table sync me rahega) — ab field ka text check
        // karo. Kharab field wale stream ko PROTOCOL_ERROR se band karo, poore
        // connection ko nahi.
        for (const Hpack::HeaderField& h : fields) {
            if (badRequestField(h)) {
                sendError(streamId, ErrProtocolError, "bad header field");
                streams_.erase(it);
                return;
            }
        }
        st.fields = std::move(fields);
        st.decoded = true;
        st.gotHeaders = true;
    } else {
        // trailers — decode karo (table sync) par ignore karo
        std::vector<Hpack::HeaderField> ignored;
        if (!decoder_.decode(st.headerBlock, ignored)) {
            fail(ErrCompressionError, "bad header block");
            return;
        }
        st.headerBlock.clear();
    }
    dispatch(streamId);
}

std::size_t ServerSession::activeStreamCount() const
{
    std::size_t count = 0;
    for (const auto& kv : streams_) {
        if (!kv.second.refused) ++count;
    }
    return count;
}

void ServerSession::onData(const Frame& f)
{
    if (f.streamId == 0) {
        fail(ErrProtocolError, "DATA on stream 0");
        return;
    }
    // client ke DATA par bhi even stream id illegal hai
    if ((f.streamId & 1u) == 0) {
        fail(ErrProtocolError, "client stream id even");
        return;
    }
    std::string data;
    if (!parseDataPayload(f, data)) {
        fail(ErrProtocolError, "bad DATA payload");
        return;
    }
    // RFC 7540 §5.1: jis stream ka HEADERS hi nahi aaya (idle) ya jo band ho
    // chuka hai, us par DATA = connection PROTOCOL_ERROR. Pehle yahan
    // `streams_[f.streamId]` har odd id ke liye naya state bana deta tha, to
    // junk streams activeStreamCount() me ginne lagte the aur 100 frames ke
    // baad har asli request REFUSED_STREAM ho jati thi.
    auto it = streams_.find(f.streamId);
    if (it == streams_.end() || !it->second.gotHeaders) {
        fail(ErrProtocolError, "DATA on idle stream");
        return;
    }
    StreamState& st = it->second;
    // body ka cap — bina iske ek stream me manmarzi se GBs bheje ja sakte the
    if (st.body.size() + data.size() > kMaxRequestBodySize) {
        sendError(f.streamId, ErrEnhanceYourCalm, "request body too large");
        streams_.erase(it);
        return;
    }
    // flow control: jitna aaya utna window wapas de do (connection + stream)
    if (!data.empty()) {
        emit_(makeWindowUpdate(0, static_cast<std::uint32_t>(data.size())).serialize());
        emit_(makeWindowUpdate(f.streamId, static_cast<std::uint32_t>(data.size())).serialize());
    }
    st.body += data;
    if ((f.flags & FlagEndStream) != 0) st.endStream = true;
    if (st.endStream && st.gotHeaders) dispatch(f.streamId);
}

// Ek stream ka request banao, handler chalao, response bhejo.
void ServerSession::dispatch(std::uint32_t streamId)
{
    auto it = streams_.find(streamId);
    if (it == streams_.end()) return;
    StreamState& st = it->second;
    if (st.responded || !st.gotHeaders || !st.decoded) return;
    if (!st.endStream) return;                        // body abhi aa rahi hai

    st.responded = true;
    ++requestCount_;

    // header block pehle hi (arrival order me) decode ho chuka hai
    const std::vector<Hpack::HeaderField> fields = st.fields;
    st.headerBlock.clear();

    std::string method = "GET";
    std::string path = "/";
    std::string scheme = "http";
    std::string authority;
    for (const Hpack::HeaderField& h : fields) {
        if (h.name == ":method") method = h.value;
        else if (h.name == ":path") path = h.value;
        else if (h.name == ":scheme") scheme = h.value;
        else if (h.name == ":authority") authority = h.value;
    }

    Http::Request request = Http::Request::create(method, path);
    request.setProtocol("HTTP/2");
    request.setSecure(scheme == "https");
    // upar validate ho chuka hai, phir bhi try/catch — yahan se nikla exception
    // event-loop thread ko maar deta.
    bool badFields = false;
    try {
        if (!authority.empty()) request.setHeader("Host", authority);
        for (const Hpack::HeaderField& h : fields) {
            if (!h.name.empty() && h.name[0] == ':') continue;
            if (lowerAscii(h.name) == "host" && !authority.empty()) continue;
            request.addHeader(h.name, h.value);
        }
        request.setBody(st.body);
    } catch (const std::exception&) {
        badFields = true;
    }

    Http::Response response;
    if (badFields) {
        response = Http::Response::badRequest("Bad Request");
    } else {
        try {
            if (handle_) handle_(request, response);
        } catch (const std::exception&) {
            response = Http::Response::serverError("Internal Server Error");
        } catch (...) {
            response = Http::Response::serverError("Internal Server Error");
        }
    }
    // HEAD/204/304 ke liye body ka size clearBody() se PEHLE lena hai —
    // content-length wahi original size hai.
    const int statusCode = response.status();
    const std::string fullBody = response.body();
    const bool noBodyStatus = (statusCode == 204 || statusCode == 304 ||
                               (statusCode >= 100 && statusCode < 200));
    if (method == "HEAD") response.clearBody();

    std::string explicitLength;
    for (const auto& kv : response.headers()) {
        if (lowerAscii(kv.first) == "content-length") explicitLength = kv.second;
    }

    std::vector<Hpack::HeaderField> out;
    out.emplace_back(":status", std::to_string(statusCode));
    for (const auto& kv : response.headers()) {
        const std::string name = lowerAscii(kv.first);
        if (isHopByHop(name)) continue;
        out.emplace_back(name, kv.second);
    }
    for (const std::string& cookie : response.cookieHeaders()) {
        // cookieHeaders() "name=value; Path=/..." deta hai — "Set-Cookie: " prefix
        // nahi hota. Pehle ':' dhoondh kar uske baad ka hissa liya jata tha, isliye
        // bina ':' wali cookie poori gayab ho jati thi aur value me ':' (Expires,
        // domain:port) ho to cookie kat jati thi.
        std::string value = cookie;
        if (value.size() >= 11 && lowerAscii(value.substr(0, 11)) == "set-cookie:") {
            value.erase(0, 11);
        }
        while (!value.empty() && value[0] == ' ') value.erase(0, 1);
        if (value.empty()) continue;
        out.emplace_back("set-cookie", value);
    }
    if (!noBodyStatus) {
        out.emplace_back("content-length",
                         explicitLength.empty() ? std::to_string(fullBody.size()) : explicitLength);
    }
    const std::string body = noBodyStatus ? std::string() : response.body();


    const std::string block = encoder_.encode(out);
    // peer ka MAX_FRAME_SIZE (default 16384) — HEADERS/CONTINUATION aur DATA
    // dono isi se bante hain
    const std::uint32_t maxFrame = peerMaxFrameSize_;
    const bool endStreamOnHeaders = body.empty();

    if (block.size() <= maxFrame) {
        std::uint8_t flags = FlagEndHeaders;
        if (endStreamOnHeaders) flags |= FlagEndStream;
        send(streamId, FrameHeaders, flags, block);
    } else {
        // bada header block -> HEADERS + CONTINUATION me todo
        std::size_t off = 0;
        std::uint8_t flags = 0;
        if (endStreamOnHeaders) flags |= FlagEndStream;
        send(streamId, FrameHeaders, flags, block.substr(0, maxFrame));
        off = maxFrame;
        while (off < block.size()) {
            const std::size_t chunk = std::min<std::size_t>(maxFrame, block.size() - off);
            const bool last = off + chunk >= block.size();
            send(streamId, FrameContinuation, last ? FlagEndHeaders : 0, block.substr(off, chunk));
            off += chunk;
        }
    }

    // ---- body -> DATA frames ----
    // Pehle poora body ek shot me chala jata tha. Ab peer ke flow-control
    // window (connection + stream) ke andar hi bhejte hain; bacha hua hissa
    // stream par queue rehta hai aur WINDOW_UPDATE / SETTINGS par flush hota hai.
    if (body.empty()) {
        streams_.erase(it);                        // kuch bhejna nahi hai
        return;
    }
    st.pendingBody = body;
    st.pendingOffset = 0;
    flushStream(streamId);
}

// ek stream ka queued response body jitna window allow kare utna bhejo
void ServerSession::flushStream(std::uint32_t streamId)
{
    auto it = streams_.find(streamId);
    if (it == streams_.end()) return;
    StreamState& st = it->second;
    if (!st.responded) return;

    const std::size_t total = st.pendingBody.size();
    while (st.pendingOffset < total) {
        // dono window positive honi chahiye — warna peer ka window khatam hai
        if (connSendWindow_ <= 0 || st.sendWindow <= 0) return;

        std::size_t chunk = total - st.pendingOffset;
        if (chunk > static_cast<std::size_t>(connSendWindow_)) {
            chunk = static_cast<std::size_t>(connSendWindow_);
        }
        if (chunk > static_cast<std::size_t>(st.sendWindow)) {
            chunk = static_cast<std::size_t>(st.sendWindow);
        }
        if (chunk > static_cast<std::size_t>(peerMaxFrameSize_)) {
            chunk = static_cast<std::size_t>(peerMaxFrameSize_);
        }
        if (chunk == 0) return;

        const bool last = (st.pendingOffset + chunk >= total);
        send(streamId, FrameData, last ? FlagEndStream : 0,
             st.pendingBody.substr(st.pendingOffset, chunk));
        st.pendingOffset += chunk;
        connSendWindow_ -= static_cast<std::int64_t>(chunk);
        st.sendWindow -= static_cast<std::int64_t>(chunk);
        if (last) {
            streams_.erase(it);                    // stream poora ho gaya
            return;
        }
    }
}

// sab pending streams ko flush karo (connection WINDOW_UPDATE / SETTINGS ke baad)
void ServerSession::flushAll()
{
    std::vector<std::uint32_t> ids;
    ids.reserve(streams_.size());
    for (const auto& kv : streams_) {
        if (kv.second.responded && kv.second.pendingOffset < kv.second.pendingBody.size()) {
            ids.push_back(kv.first);
        }
    }
    for (std::uint32_t id : ids) {
        if (connSendWindow_ <= 0) return;          // connection window khatam
        flushStream(id);
    }
}

// ============================================================
//  Client
// ============================================================

namespace {

#if defined(_WIN32)
using sock_t = SOCKET;
const sock_t kBadSock = INVALID_SOCKET;
void closeSock(sock_t s) { ::closesocket(s); }
bool initNet()
{
    static bool done = false;
    if (done) return true;
    WSADATA data;
    if (::WSAStartup(MAKEWORD(2, 2), &data) != 0) return false;
    done = true;
    return true;
}
#else
using sock_t = int;
const sock_t kBadSock = -1;
void closeSock(sock_t s) { ::close(s); }
bool initNet() { return true; }
#endif

bool connectTo(const std::string& host, int port, int timeoutMs, sock_t& outFd, std::string& error)
{
    if (!initNet()) {
        error = "winsock init failed";
        return false;
    }
    sock_t fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == kBadSock) {
        error = "socket() failed";
        return false;
    }
    // blocking + receive timeout (chhote client ke liye kaafi)
#if defined(_WIN32)
    DWORD tv = static_cast<DWORD>(timeoutMs);
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
#else
    timeval tv;
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
        closeSock(fd);
        error = "bad host";
        return false;
    }
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        closeSock(fd);
        error = "connect failed";
        return false;
    }
    outFd = fd;
    return true;
}

bool sendAll(sock_t fd, const std::string& bytes)
{
    std::size_t off = 0;
    while (off < bytes.size()) {
        const int n = static_cast<int>(::send(fd, bytes.data() + off,
                                              static_cast<int>(bytes.size() - off), 0));
        if (n <= 0) return false;
        off += static_cast<std::size_t>(n);
    }
    return true;
}

} // namespace

std::string ClientResponse::header(const std::string& name) const
{
    const std::string want = lowerAscii(name);
    for (const Hpack::HeaderField& h : headers) {
        if (lowerAscii(h.name) == want) return h.value;
    }
    return std::string();
}

Client::Client() = default;
Client::~Client() = default;

Client& Client::setHost(const std::string& host)
{
    host_ = host;
    return *this;
}

Client& Client::setPort(int port)
{
    port_ = port;
    return *this;
}

Client& Client::setTimeout(int milliseconds)
{
    timeoutMs_ = milliseconds;
    return *this;
}

bool Client::request(const std::string& method, const std::string& path, const std::string& body,
                     ClientResponse& out)
{
    out = ClientResponse();
    lastError_.clear();

    sock_t fd = kBadSock;
    if (!connectTo(host_, port_, timeoutMs_, fd, lastError_)) return false;

    // ---- request bhejo: preface + SETTINGS + HEADERS (+ DATA) ----
    std::string wire = preface();
    wire += makeSettings({{SettingHeaderTableSize, 4096}, {SettingEnablePush, 0}}).serialize();

    Hpack::Encoder encoder;
    std::vector<Hpack::HeaderField> fields;
    fields.emplace_back(":method", method);
    fields.emplace_back(":scheme", "http");
    fields.emplace_back(":path", path.empty() ? "/" : path);
    fields.emplace_back(":authority", host_ + ":" + std::to_string(port_));
    if (!body.empty()) fields.emplace_back("content-length", std::to_string(body.size()));
    wire += makeHeaders(1, encoder.encode(fields), body.empty()).serialize();
    if (!body.empty()) wire += makeData(1, body, true).serialize();

    if (!sendAll(fd, wire)) {
        closeSock(fd);
        lastError_ = "send failed";
        return false;
    }

    // ---- response padho ----
    Hpack::Decoder decoder;
    std::string in;
    std::string headerBlock;
    std::string pendingBlock;
    bool headersDone = false;
    bool done = false;
    char buffer[16384];

    while (!done) {
        Frame f;
        std::size_t consumed = 0;
        const int rc = parseFrame(in, f, consumed, kDefaultMaxFrameSize);
        if (rc == 0) {
            const int n = static_cast<int>(::recv(fd, buffer, static_cast<int>(sizeof(buffer)), 0));
            if (n <= 0) {
                closeSock(fd);
                lastError_ = "connection closed before response";
                return false;
            }
            in.append(buffer, static_cast<std::size_t>(n));
            continue;
        }
        if (rc < 0) {
            closeSock(fd);
            lastError_ = "frame too large";
            return false;
        }
        in.erase(0, consumed);

        switch (f.type) {
        case FrameSettings:
            if ((f.flags & FlagAck) == 0) sendAll(fd, makeSettingsAck().serialize());
            break;
        case FramePing:
            if ((f.flags & FlagAck) == 0) {
                // PING ACK me wahi 8-byte payload echo hota hai (RFC 7540 §6.7) —
                // pehle 8 zero bytes bhej dete the
                Frame ack;
                ack.type = FramePing;
                ack.flags = FlagAck;
                ack.streamId = 0;
                ack.payload = f.payload;
                sendAll(fd, ack.serialize());
            }
            break;
        case FrameWindowUpdate:
            break;
        case FrameHeaders: {
            std::string block;
            if (!parseHeadersPayload(f, block)) break;
            pendingBlock += block;
            if ((f.flags & FlagEndHeaders) != 0) {
                pendingBlock.clear();
                std::vector<Hpack::HeaderField> got;
                if (!decoder.decode(block, got)) {
                    closeSock(fd);
                    lastError_ = "bad header block";
                    return false;
                }
                for (Hpack::HeaderField& h : got) {
                    if (h.name == ":status") out.status = std::atoi(h.value.c_str());
                    else out.headers.push_back(std::move(h));
                }
                headersDone = true;
            }
            if ((f.flags & FlagEndStream) != 0) done = true;
            break;
        }
        case FrameContinuation:
            pendingBlock += f.payload;
            if ((f.flags & FlagEndHeaders) != 0) {
                std::vector<Hpack::HeaderField> got;
                if (!decoder.decode(pendingBlock, got)) {
                    closeSock(fd);
                    lastError_ = "bad header block";
                    return false;
                }
                pendingBlock.clear();
                for (Hpack::HeaderField& h : got) {
                    if (h.name == ":status") out.status = std::atoi(h.value.c_str());
                    else out.headers.push_back(std::move(h));
                }
                headersDone = true;
            }
            break;
        case FrameData: {
            std::string data;
            if (parseDataPayload(f, data)) out.body += data;
            // flow control: jitna DATA consume kiya utni window wapas do
            // (connection + stream) — warna 64 KB se bade response par peer atak jata hai
            if (!data.empty()) {
                const std::uint32_t inc = static_cast<std::uint32_t>(data.size());
                sendAll(fd, makeWindowUpdate(0, inc).serialize());
                sendAll(fd, makeWindowUpdate(f.streamId, inc).serialize());
            }
            if ((f.flags & FlagEndStream) != 0) done = true;
            break;
        }
        case FrameRstStream:
            closeSock(fd);
            lastError_ = "stream reset by peer";
            return false;
        case FrameGoaway:
            closeSock(fd);
            lastError_ = "peer sent GOAWAY";
            return false;
        default:
            break;
        }
    }

    closeSock(fd);
    if (!headersDone) {
        lastError_ = "no response headers";
        return false;
    }
    return true;
}

} // namespace Http2
} // namespace Http
} // namespace nova
