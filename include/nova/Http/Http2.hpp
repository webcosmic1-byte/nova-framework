#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <nova/Http/Hpack.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>

namespace nova {
namespace Http {
namespace Http2 {

// ============================================================
//  nova::Http::Http2 — HTTP/2 (RFC 7540) frame codec + h2c server
//                        session + chhota client
//
//  Frame format (9-byte header + payload):
//      +-----------------------------------------------+
//      | R | Length (24) | Type (8) | Flags (8) |
//      +-+-------------+-----------+-----------+
//      | R | Stream Identifier (31) |
//      +---------------------------+
//
//  Server side h2c prior-knowledge:
//      client "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n" bhejta hai, phir SETTINGS.
//      nova::Server ise pehchaan leta hai (Server.cpp) aur Http2::ServerSession
//      ko bytes deta hai; response wahi Router handler banata hai jo HTTP/1.1
//      me chalta hai.
//
//  Usage (server ke andar):
//      Http2::ServerSession s([&](const std::string& bytes) { queueOutput(c, bytes); },
//                              [&](Http::Request& req, Http::Response& res) { router.handle(req, res); });
//      s.start();
//      s.feed(c->in);          // raw bytes, preface ke saath
// ============================================================

constexpr std::uint32_t kDefaultMaxFrameSize = 16384;
constexpr std::uint32_t kDefaultWindowSize = 65535;
constexpr std::size_t kPrefaceSize = 24;

// apna advertised SETTINGS_MAX_CONCURRENT_STREAMS — ab sach me enforce hota hai
constexpr std::size_t kMaxConcurrentStreams = 100;
// ek header block (HEADERS + CONTINUATION) ka cap — buffer blow-up se bachne ke liye
constexpr std::size_t kMaxHeaderBlockSize = 64u * 1024u;
// ek stream ka request body cap — HTTP/1 server ka NOVA_MAX_BODY default (8 MiB)
// jaisa hi. Isse zyada DATA aane par stream RST_STREAM(ENHANCE_YOUR_CALM) se band.
constexpr std::size_t kMaxRequestBodySize = 8u * 1024u * 1024u;

// "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"
const std::string& preface();

enum FrameType : std::uint8_t {
    FrameData = 0x0,
    FrameHeaders = 0x1,
    FramePriority = 0x2,
    FrameRstStream = 0x3,
    FrameSettings = 0x4,
    FramePushPromise = 0x5,
    FramePing = 0x6,
    FrameGoaway = 0x7,
    FrameWindowUpdate = 0x8,
    FrameContinuation = 0x9
};

enum FrameFlags : std::uint8_t {
    FlagEndStream = 0x01,
    FlagAck = 0x01,            // SETTINGS / PING me same bit
    FlagEndHeaders = 0x04,
    FlagPadded = 0x08,
    FlagPriority = 0x20
};

enum ErrorCode : std::uint32_t {
    ErrNoError = 0x0,
    ErrProtocolError = 0x1,
    ErrInternalError = 0x2,
    ErrFlowControlError = 0x3,
    ErrSettingsTimeout = 0x4,
    ErrStreamClosed = 0x5,
    ErrFrameSizeError = 0x6,
    ErrRefusedStream = 0x7,
    ErrCancel = 0x8,
    ErrCompressionError = 0x9,
    ErrEnhanceYourCalm = 0xb
};

enum SettingId : std::uint16_t {
    SettingHeaderTableSize = 0x1,
    SettingEnablePush = 0x2,
    SettingMaxConcurrentStreams = 0x3,
    SettingInitialWindowSize = 0x4,
    SettingMaxFrameSize = 0x5,
    SettingMaxHeaderListSize = 0x6
};

// ---- frame ----
struct Frame {
    std::uint8_t type = 0;
    std::uint8_t flags = 0;
    std::uint32_t streamId = 0;
    std::string payload;

    std::uint32_t length() const { return static_cast<std::uint32_t>(payload.size()); }
    std::string serialize() const;   // 9-byte header + payload
};

struct FrameHeader {
    std::uint32_t length = 0;
    std::uint8_t type = 0;
    std::uint8_t flags = 0;
    std::uint32_t streamId = 0;
};

// 9-byte header
std::string encodeFrameHeader(std::uint32_t length, std::uint8_t type, std::uint8_t flags,
                              std::uint32_t streamId);
bool decodeFrameHeader(const char* data, std::size_t len, FrameHeader& out);

// Buffer se ek frame nikaalo.
//   1  = poora frame mila (out aur consumed set)
//   0  = abhi aur bytes chahiye
//  -1  = frame length maxFrameSize se bada (FRAME_SIZE_ERROR)
int parseFrame(const std::string& buffer, Frame& out, std::size_t& consumed,
               std::uint32_t maxFrameSize = kDefaultMaxFrameSize);

// ---- payload parsing ----
bool parseDataPayload(const Frame& f, std::string& data);
bool parseHeadersPayload(const Frame& f, std::string& headerBlock, bool* hasPriority = nullptr,
                         std::uint32_t* depStream = nullptr, std::uint8_t* weight = nullptr,
                         bool* exclusive = nullptr);
bool parseSettingsPayload(const std::string& payload,
                          std::vector<std::pair<std::uint16_t, std::uint32_t>>& out);
bool parsePingPayload(const std::string& payload, std::uint64_t& opaque);
bool parseGoawayPayload(const std::string& payload, std::uint32_t& lastStreamId,
                        std::uint32_t& errorCode, std::string& debugData);
bool parseWindowUpdatePayload(const std::string& payload, std::uint32_t& increment);
bool parseRstStreamPayload(const std::string& payload, std::uint32_t& errorCode);
bool parsePriorityPayload(const std::string& payload, std::uint32_t& depStream,
                          std::uint8_t& weight, bool& exclusive);

// ---- payload builders ----
std::string buildSettingsPayload(const std::vector<std::pair<std::uint16_t, std::uint32_t>>& settings);
std::string buildPingPayload(std::uint64_t opaque);

Frame makeSettings(const std::vector<std::pair<std::uint16_t, std::uint32_t>>& settings);
Frame makeSettingsAck();
Frame makePing(std::uint64_t opaque, bool ack);
Frame makeGoaway(std::uint32_t lastStreamId, std::uint32_t errorCode, const std::string& debugData = "");
Frame makeRstStream(std::uint32_t streamId, std::uint32_t errorCode);
Frame makeWindowUpdate(std::uint32_t streamId, std::uint32_t increment);
Frame makeData(std::uint32_t streamId, const std::string& data, bool endStream);
Frame makeHeaders(std::uint32_t streamId, const std::string& headerBlock, bool endStream,
                  bool endHeaders = true);
Frame makePriority(std::uint32_t streamId, std::uint32_t depStream, std::uint8_t weight,
                   bool exclusive = false);

// ============================================================
//  ServerSession — ek HTTP/2 connection ka server side
//
//  Transport se azaad: bytes `feed()` me do, jo bhejna hai wo `emit` callback
//  se bahar aata hai. Handler wahi Router ka handle() hota hai.
// ============================================================
class ServerSession {
public:
    using Emit = std::function<void(const std::string&)>;
    using Handle = std::function<void(Http::Request&, Http::Response&)>;

    ServerSession(Emit emit, Handle handle);

    // apna SETTINGS bhejo (preface ke turant baad)
    void start();

    // peer se aaye bytes (preface ke saath). Andar hi frames parse hote hain.
    void feed(const std::string& bytes);

    // GOAWAY bhejo (shutdown)
    void shutdown();

    bool prefaceSeen() const { return prefaceDone_; }
    bool failed() const { return failed_; }
    bool goawaySent() const { return goawaySent_; }
    std::uint32_t lastStreamId() const { return lastStreamId_; }
    std::size_t requestCount() const { return requestCount_; }
    // abhi kitne streams khule hain (MAX_CONCURRENT_STREAMS check ke liye)
    std::size_t activeStreams() const { return activeStreamCount(); }

    // peer ki settings (SETTINGS frame se) — test/debug ke liye
    std::uint32_t peerSetting(std::uint16_t id, std::uint32_t fallback = 0) const;

private:
    struct StreamState {
        std::string headerBlock;
        std::string body;
        // header block jis order me aaya usi order me decode hote hi yahan rakha jata hai
        std::vector<Hpack::HeaderField> fields;
        bool gotHeaders = false;
        bool decoded = false;      // HPACK block decode ho chuka (arrival order me)
        bool endStream = false;
        bool responded = false;
        bool refused = false;      // MAX_CONCURRENT_STREAMS se zyada -> RST_STREAM
        // ---- outbound flow control (RFC 7540 §6.9) ----
        // response ka jo hissa peer ke window me abhi fit nahi hua wo yahan
        // queue rehta hai; WINDOW_UPDATE aane par flushStream() ise bhejta hai
        std::string pendingBody;
        std::size_t pendingOffset = 0;
        // is stream ka send window — peer ke SETTINGS_INITIAL_WINDOW_SIZE se
        // shuru, stream WINDOW_UPDATE se badhta hai, DATA bhejne par ghatta hai
        std::int64_t sendWindow = kDefaultWindowSize;
    };

    Emit emit_;
    Handle handle_;
    Hpack::Decoder decoder_;
    Hpack::Encoder encoder_;

    std::string in_;
    std::map<std::uint32_t, StreamState> streams_;
    std::map<std::uint16_t, std::uint32_t> peerSettings_;

    // ---- outbound flow control (connection level) ----
    std::int64_t connSendWindow_ = kDefaultWindowSize;   // stream 0 ka send window
    std::int64_t peerInitialWindow_ = kDefaultWindowSize; // peer ka INITIAL_WINDOW_SIZE
    std::uint32_t peerMaxFrameSize_ = kDefaultMaxFrameSize; // peer ka MAX_FRAME_SIZE

    std::uint32_t pendingContinuationStream_ = 0;   // CONTINUATION ka wait
    std::uint32_t lastStreamId_ = 0;
    std::size_t requestCount_ = 0;
    bool prefaceDone_ = false;
    bool started_ = false;
    bool failed_ = false;
    bool goawaySent_ = false;

    void onFrame(const Frame& f);
    void onHeaders(const Frame& f);
    void onData(const Frame& f);
    void onSettings(const Frame& f);
    void onPing(const Frame& f);
    void onWindowUpdate(const Frame& f);
    void onRstStream(const Frame& f);
    void onGoaway(const Frame& f);
    void onContinuation(const Frame& f);

    void dispatch(std::uint32_t streamId);
    // ek stream ka queued body jitna window allow kare utna bhejo
    void flushStream(std::uint32_t streamId);
    // sab pending streams ke liye flush (connection WINDOW_UPDATE / SETTINGS ke baad)
    void flushAll();
    // header block poora aaya (END_HEADERS) — turant, arrival order me decode karo
    void finishHeaderBlock(std::uint32_t streamId);
    std::size_t activeStreamCount() const;
    void sendError(std::uint32_t streamId, std::uint32_t code, const std::string& debug);
    void fail(std::uint32_t errorCode, const std::string& debug);
    void send(std::uint32_t streamId, std::uint8_t type, std::uint8_t flags, const std::string& payload);
};

// ============================================================
//  Client — chhota blocking HTTP/2 client (h2c prior-knowledge)
//
//  Usage:
//      nova::Http::Http2::Client client;
//      client.setHost("127.0.0.1").setPort(8080).setTimeout(3000);
//      nova::Http::Http2::ClientResponse res;
//      if (client.request("GET", "/hello", "", res)) {
//          res.status; res.body; res.header("content-type");
//      }
// ============================================================
struct ClientResponse {
    int status = 0;
    std::vector<Hpack::HeaderField> headers;
    std::string body;

    std::string header(const std::string& name) const;   // case-insensitive
};

class Client {
public:
    Client();
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    Client& setHost(const std::string& host);
    Client& setPort(int port);
    Client& setTimeout(int milliseconds);

    // ek request bhejo (HEADERS + optional DATA), response padho
    bool request(const std::string& method, const std::string& path, const std::string& body,
                 ClientResponse& out);

    // pichhli galti ka text
    const std::string& lastError() const { return lastError_; }

private:
    std::string host_ = "127.0.0.1";
    int port_ = 8080;
    int timeoutMs_ = 5000;
    std::string lastError_;
};

} // namespace Http2
} // namespace Http
} // namespace nova
