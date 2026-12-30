#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http3/Frame.hpp>
#include <nova/Http3/Message.hpp>
#include <nova/Http3/Qpack.hpp>

namespace nova {
namespace Http3 {

// ============================================================
//  nova::Http3::Transport — QUIC ka chhota abstract interface
//
//  HTTP/3 ko UDP/QUIC par chalane ke liye ek asli QUIC library chahiye
//  (msquic, quiche, picoquic, lsquic...). Ye layer sirf itna maangti hai:
//
//      send(streamId, bytes, fin)   — ek stream par bytes bhejo
//      receive(streamId, bytes, fin) — jo bytes aayi hain wo do
//
//  Isse HTTP/3 ka poora protocol (frames, QPACK, request/response) bina
//  UDP ke test ho jata hai. Aage jo bhi QUIC library plug hogi, use bas
//  ye do method implement karne hain (aur fin ka matlab "stream khatam").
//
//  Stream ids RFC 9000 §2.1 ke hisaab se:
//      0x00, 0x04, 0x08 ...  client-initiated bidirectional  (request)
//      0x02, 0x06, 0x0a ...  client-initiated unidirectional (control / qpack)
//      0x03, 0x07, 0x0b ...  server-initiated unidirectional (control / qpack)
// ============================================================

constexpr std::uint64_t kClientControlStream = 2;
constexpr std::uint64_t kServerControlStream = 3;
constexpr std::uint64_t kClientQpackEncoderStream = 6;
constexpr std::uint64_t kClientQpackDecoderStream = 10;
constexpr std::uint64_t kServerQpackEncoderStream = 7;
constexpr std::uint64_t kServerQpackDecoderStream = 11;

// Unidirectional stream ka pehla varint = stream type (RFC 9114 §6.2).
enum class StreamType : std::uint64_t {
    Control = 0x0,
    Push = 0x1,
    QpackEncoder = 0x2,
    QpackDecoder = 0x3
};

class Transport {
public:
    virtual ~Transport() = default;

    // Ek stream par data bhejo. fin=true -> stream ka aakhri tukda.
    virtual void send(std::uint64_t streamId, const std::string& data, bool fin) = 0;

    // Jo data pahuncha hai wo do. false = kuch pending nahi.
    virtual bool receive(std::uint64_t& streamId, std::string& data, bool& fin) = 0;

    // Kitne packets queue me hain (optional, test/debug ke liye).
    virtual std::size_t pending() const { return 0; }
};

// ---- in-memory loopback transport (test ke liye) ----
// Do sire (a aur b) ek hi queue se jude hote hain. a.send() -> b.receive().
class InMemoryTransport : public Transport {
public:
    void send(std::uint64_t streamId, const std::string& data, bool fin) override;
    bool receive(std::uint64_t& streamId, std::string& data, bool& fin) override;
    std::size_t pending() const override { return inbox_.size(); }

    void setPeer(InMemoryTransport* peer) { peer_ = peer; }

    // Kitne send hue (debug).
    std::size_t sentCount() const { return sentCount_; }

private:
    struct Packet {
        std::uint64_t streamId = 0;
        std::string data;
        bool fin = false;
    };
    std::deque<Packet> inbox_;
    InMemoryTransport* peer_ = nullptr;
    std::size_t sentCount_ = 0;
};

// Do judi hui transports: clientSide() aur serverSide().
class Loopback {
public:
    Loopback();
    Transport& clientSide() { return a_; }
    Transport& serverSide() { return b_; }

private:
    InMemoryTransport a_;
    InMemoryTransport b_;
};

// ---- client ----

// Ek HTTP/3 client. Request ko HEADERS (+ DATA) frames me badal kar
// transport par bhejta hai, aur response frames padh kar Http::Response
// banata hai. Ek hi request-stream par ek request/response (HTTP/3 me
// har request apne stream par hoti hai).
class Client {
public:
    explicit Client(Transport& transport);

    // SETTINGS bhejo (control stream 2 par). Ek baar kaafi hai.
    void sendSettings(const Settings& settings = Settings());

    // Request bhejo. streamId = 0, 4, 8 ... (default: agli khaali stream).
    std::uint64_t send(const nova::Http::Request& request);
    std::uint64_t send(const nova::Http::Request& request, std::uint64_t streamId);

    // Response padho. Jo packets transport me pade hain unhe process karta hai;
    // poora response (fin tak) mil gaya to true.
    bool receive(nova::Http::Response& out);
    // Us stream ka response jo `streamId` par aaya (multiple streams ke liye).
    bool receive(std::uint64_t streamId, nova::Http::Response& out);

    // Kitne responses ready hain.
    std::size_t responseCount() const { return completed_.size(); }

    // SETTINGS jo server se aaye (control stream 3 par).
    const Settings& serverSettings() const { return serverSettings_; }
    bool hasServerSettings() const { return gotServerSettings_; }

private:
    struct StreamState {
        FrameReader reader;
        bool headersDone = false;
        bool complete = false;
        nova::Http::Response response;
    };

    Transport& transport_;
    std::map<std::uint64_t, StreamState> streams_;
    std::deque<std::pair<std::uint64_t, nova::Http::Response>> completed_;
    std::uint64_t nextStreamId_ = 0;
    Settings serverSettings_;
    bool gotServerSettings_ = false;
    std::string controlBuffer_;
    FrameReader controlReader_;
    bool controlTypeRead_ = false;
    Qpack::Encoder encoder_;
    Qpack::Decoder decoder_;

    void pump();
    void processControl(const std::string& data, bool fin);
};

// ---- server ----

// Ek HTTP/3 server. Incoming streams padhta hai, request banata hai, handler
// call karta hai, aur response frames wapas bhejta hai.
class Server {
public:
    using Handler = std::function<void(const nova::Http::Request&, nova::Http::Response&)>;

    Server(Transport& transport, Handler handler);

    // SETTINGS bhejo (server control stream 3 par).
    void sendSettings(const Settings& settings = Settings());

    // Jo bhi input padi hai process karo. Kitne request handle hue, wo return.
    std::size_t poll();

    std::size_t requestsHandled() const { return requestsHandled_; }
    const Settings& clientSettings() const { return clientSettings_; }
    bool hasClientSettings() const { return gotClientSettings_; }

private:
    struct StreamState {
        FrameReader reader;
        std::string body;
        std::vector<Qpack::Field> fields;
        bool headersDone = false;
        bool dispatched = false;
    };

    Transport& transport_;
    Handler handler_;
    std::map<std::uint64_t, StreamState> streams_;
    std::size_t requestsHandled_ = 0;
    Settings clientSettings_;
    bool gotClientSettings_ = false;
    std::string controlBuffer_;
    FrameReader controlReader_;
    bool controlTypeRead_ = false;
    bool settingsSent_ = false;
    Qpack::Encoder encoder_;
    Qpack::Decoder decoder_;

    void processControl(const std::string& data);
    void dispatch(std::uint64_t streamId, StreamState& state);
};

} // namespace Http3
} // namespace nova
