#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include <nova/Game/Vec2.hpp>

namespace nova {

// ============================================================
//  nova::Game net — UDP socket, reliable-ordered channel, snapshot interpolation
//
//  Teen hisse hain:
//
//  1) nova::NetAddress + nova::UdpSocket — patla POSIX/Winsock wrapper.
//     bind(0) se OS khud port deta hai, phir localPort() se pata chalta hai.
//     recvFrom() kabhi block nahi karta (0 = kuch nahi aaya).
//
//         nova::UdpSocket socket;
//         socket.bind("127.0.0.1", 0);                  // OS port chune
//         socket.sendTo("hello", nova::NetAddress::localhost(9000));
//
//         nova::NetAddress from;
//         std::string text;
//         if (socket.recvFrom(text, from)) { /* from.toString() */ }
//
//  2) nova::ReliableChannel — UDP ke upar reliable-ordered messages.
//     Sequence number + ack bitfield + timeout par resend + duplicate /
//     out-of-order sambhalna. Transport ek callback hai, isliye socket ke
//     bina (packet loss / reorder / duplicate simulate karke) test ho jaata hai.
//
//         nova::ReliableChannel channel([](const std::vector<std::uint8_t>& packet) {
//             socket.sendTo(packet.data(), packet.size(), peer);
//         });
//         channel.send("hello");
//         channel.poll(dt);                             // har frame
//         channel.onPacket(bytes, delivered);           // aaya hua packet
//
//  3) nova::Snapshot + nova::SnapshotBuffer — timestamped game state aur
//     do snapshots ke beech interpolation (late aaye snapshot ke liye
//     "render time" thoda peeche rakhte hain).
//
//         nova::SnapshotBuffer buffer(32);
//         buffer.add(snapshot);                         // har network tick par
//         nova::Snapshot view = buffer.sample(renderTime);
//
//  Koi external library nahi — sirf C++17 + OS ke socket.
// ============================================================

// ============================================================
//  nova::NetAddress — host/ip + port
// ============================================================
struct NetAddress {
    std::string host = "127.0.0.1";     // IPv4 string ya hostname ("localhost")
    std::uint16_t port = 0;

    NetAddress() = default;
    NetAddress(const std::string& hostValue, std::uint16_t portValue)
        : host(hostValue), port(portValue)
    {
    }

    bool valid() const { return !host.empty() && port != 0; }

    std::string toString() const;       // "127.0.0.1:7777"

    static NetAddress localhost(std::uint16_t portValue) { return NetAddress("127.0.0.1", portValue); }
    static NetAddress any(std::uint16_t portValue = 0) { return NetAddress("0.0.0.0", portValue); }

    // "127.0.0.1:7777" / "localhost:7777" -> NetAddress (galat -> false)
    static bool parse(const std::string& text, NetAddress& out);

    bool operator==(const NetAddress& other) const
    {
        return host == other.host && port == other.port;
    }
    bool operator!=(const NetAddress& other) const { return !(*this == other); }
};

// ============================================================
//  nova::UdpSocket — ek UDP socket (POSIX + Windows)
//
//  - bind(port) / bind(host, port): port 0 = OS koi free port de dega,
//    bind ke baad localPort() se wahi port milta hai.
//  - sendTo / recvFrom: recvFrom non-blocking hai — >0 bytes, 0 = kuch
//    nahi aaya, -1 = error.
//  - close(): destructor bhi khud close kar deta hai.
//  - Koi bhi fail -> lastError() me wajah (English text, log ke liye).
// ============================================================
class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    // "0.0.0.0" (sab interface) par bind; port 0 = OS choose kare
    bool bind(std::uint16_t port = 0);
    bool bind(const std::string& host, std::uint16_t port);

    void close();
    bool isOpen() const { return handle_ >= 0; }

    // bind ke baad asli port (port 0 diya tha to yahi OS ka diya hua hai)
    std::uint16_t localPort() const { return localPort_; }
    std::string localHost() const { return localHost_; }

    bool sendTo(const void* data, std::size_t size, const NetAddress& to);
    bool sendTo(const std::string& bytes, const NetAddress& to)
    {
        return sendTo(bytes.data(), bytes.size(), to);
    }

    // non-blocking. return: >0 = padhe gaye bytes, 0 = kuch nahi aaya, -1 = error
    int recvFrom(void* buffer, std::size_t capacity, NetAddress& from);
    // shortcut: ek datagram string me. true = mila (khaali datagram ignore hota hai)
    bool recvFrom(std::string& out, NetAddress& from);

    bool setNonBlocking(bool on);
    bool setBroadcast(bool on);

    const std::string& lastError() const { return lastError_; }
    void clearError() { lastError_.clear(); }

private:
    std::intptr_t handle_ = -1;        // SOCKET / fd (dono me -1 = band)
    std::uint16_t localPort_ = 0;
    std::string localHost_;
    std::string lastError_;
#if defined(_WIN32)
    bool wsaStarted_ = false;          // Windows: is socket ne WSAStartup kiya tha
#endif
};

// ============================================================
//  nova::ReliableConfig — ReliableChannel ki settings
// ============================================================
struct ReliableConfig {
    int windowSize = 32;             // ek time par kitne unacked messages (1..32)
    float resendTimeout = 0.2f;      // itne second bina ack -> phir se bhejo
    int maxResends = 32;             // itni baar bhejne ke baad message chhod do (<= 0 = kabhi nahi chhodo)
};

// ============================================================
//  nova::ReliableChannel — unreliable datagrams par reliable-ordered messages
//
//  Packet (little-endian, 18 byte header + payload):
//      'N' 'R' | version(1) | flags(1) | seq(u32) | ack(u32) | ackBits(u32) | len(u16) | payload
//
//    seq      — is packet ke andar wale message ka sequence number (1 se shuru)
//    ack      — ab tak ka sabse bada seq jo humein mila
//    ackBits  — usse pehle ke 32 seq: bit i = 1 -> (ack - 1 - i) mil chuka hai
//    flags    — bit 0 = payload hai
//
//  Rules:
//    - Sender sirf window ke andar wale messages bhejta hai (oldest unacked + windowSize).
//    - Ack na aaye to resendTimeout par wahi message dobara bheja jaata hai
//      (maxResends se zyada nahi).
//    - Receiver har naya seq window me mark karta hai, aur jab bhi shuru se
//      lagataar messages taiyaar ho jaate hain, unhe order me deliver karta hai.
//    - Purana / duplicate seq dobara deliver nahi hota (duplicatePackets() ginti).
//    - Har data packet ka jawab ek ack packet se jaata hai (ack packet ka payload
//      khaali hota hai, isliye ack ka ack nahi jaata — loop nahi banta).
//
//  Transport callback hai, isliye bina socket ke bhi test hota hai:
//      std::vector<std::vector<std::uint8_t>> wire;
//      nova::ReliableChannel a([&](const std::vector<std::uint8_t>& p) { wire.push_back(p); });
//      nova::ReliableChannel b([&](const std::vector<std::uint8_t>& p) { /* ... */ });
// ============================================================
class ReliableChannel {
public:
    // ek banaya hua packet kahan bhejna hai (socket, ya test ka wire vector)
    using SendFn = std::function<void(const std::vector<std::uint8_t>&)>;

    ReliableChannel() = default;
    explicit ReliableChannel(SendFn sendFn, const ReliableConfig& config = ReliableConfig());

    void setSendCallback(SendFn sendFn) { sendFn_ = std::move(sendFn); }
    void setConfig(const ReliableConfig& config);
    const ReliableConfig& config() const { return config_; }

    // message queue me daalo aur (window me ho to) turant bhej do.
    // return = us message ka sequence number (hamesha >= 1)
    // Payload ek UDP datagram me fit hona chahiye (header ke baad max 65489 byte);
    // usse bada payload chupchap katne ke bajaye std::length_error phenkta hai.
    // Khaali payload ("") bhi ek normal message hai — wo bhi seq leta hai aur
    // usi order me deliver hota hai.
    std::uint32_t send(const std::string& payload);
    std::uint32_t send(const std::vector<std::uint8_t>& payload);

    // aaya hua packet khaao; jo messages in-order deliver hue wo `out` me (purane pehle)
    void onPacket(const std::vector<std::uint8_t>& bytes, std::vector<std::string>& out);
    std::vector<std::string> onPacket(const std::vector<std::uint8_t>& bytes);

    // samay aage badhao + timeout wale messages dobara bhejo (har frame)
    void poll(float dt);

    // ---- stats ----
    std::size_t pendingCount() const { return pending_.size(); }   // unacked messages
    bool idle() const { return pending_.empty(); }
    std::uint32_t nextSendSeq() const { return nextSeq_; }
    std::uint32_t nextReceiveSeq() const { return deliverSeq_; }   // agli deliver hone wali seq
    std::uint32_t lastAckedSeq() const { return recvMax_; }
    std::uint64_t deliveredCount() const { return deliveredCount_; }
    std::uint64_t sentPackets() const { return sentPackets_; }
    std::uint64_t receivedPackets() const { return receivedPackets_; }
    int resentPackets() const { return resentPackets_; }
    int duplicatePackets() const { return duplicatePackets_; }
    int droppedPackets() const { return droppedPackets_; }
    int ackedMessages() const { return ackedMessages_; }
    float time() const { return static_cast<float>(now_); }

    void reset();   // sab state khaali (send callback waisa hi rehta hai)

private:
    struct Pending {
        std::string data;
        double lastSentAt = -1.0;   // -1 = abhi bheja hi nahi
        int sends = 0;
    };

    void transmit(std::uint32_t seq, const std::string& payload);
    void sendAck();
    void flush();
    bool isAcked(std::uint32_t seq, std::uint32_t ack, std::uint32_t ackBits) const;
    std::uint32_t buildAckBits() const;

    SendFn sendFn_;
    ReliableConfig config_;

    // ---- sender ----
    std::uint32_t nextSeq_ = 1;
    std::vector<std::pair<std::uint32_t, Pending>> pending_;   // seq ke order me
    double now_ = 0.0;

    // ---- receiver ----
    std::uint32_t deliverSeq_ = 1;      // agli deliver hone wali seq
    std::uint32_t recvMax_ = 0;         // sabse bada seq jo mila
    std::uint32_t receivedMask_ = 0;    // bit i -> (deliverSeq_ + i) mil chuka hai
    std::vector<std::pair<std::uint32_t, std::string>> held_;  // out-of-order payloads

    // ---- stats ----
    std::uint64_t deliveredCount_ = 0;
    std::uint64_t sentPackets_ = 0;
    std::uint64_t receivedPackets_ = 0;
    int resentPackets_ = 0;
    int duplicatePackets_ = 0;
    int droppedPackets_ = 0;
    int ackedMessages_ = 0;
};

// ============================================================
//  nova::SnapshotEntity — ek entity ki state ek time par
// ============================================================
struct SnapshotEntity {
    std::uint32_t id = 0;
    Vec2 position;
    Vec2 velocity;              // extrapolation ke liye (aage badhne me kaam aata hai)
    float rotation = 0.0f;      // radians (linearly interpolate hota hai)
    float value = 0.0f;         // koi bhi scalar — health, score, animation time...

    bool operator==(const SnapshotEntity& other) const
    {
        return id == other.id && position == other.position && velocity == other.velocity &&
               rotation == other.rotation && value == other.value;
    }
    bool operator!=(const SnapshotEntity& other) const { return !(*this == other); }
};

// ============================================================
//  nova::Snapshot — ek time par poora game state
//
//  time second me hai (game ka apna time, koi wall clock nahi). tick
//  optional hai — server ka tick number, debugging ke liye.
// ============================================================
struct Snapshot {
    double time = 0.0;
    std::uint32_t tick = 0;
    // deque: set()/find() ka reference ya pointer naya entity add/remove karne
    // par bhi stable rehta hai (vector me realloc ho jaata tha)
    std::deque<SnapshotEntity> entities;

    bool empty() const { return entities.empty(); }
    std::size_t size() const { return entities.size(); }

    const SnapshotEntity* find(std::uint32_t id) const;
    SnapshotEntity* find(std::uint32_t id);

    // id ko add ya replace karo (jo entity mila usi ka reference — deque me
    // ye reference baad ke set()/remove() ke baad bhi valid rehta hai)
    SnapshotEntity& set(const SnapshotEntity& entity);
    bool remove(std::uint32_t id);
    void clear()
    {
        entities.clear();
        tick = 0;
        time = 0.0;
    }

    // compact binary (little-endian): version(1) + tick(4) + time(8) + count(2)
    // + per entity 28 byte (id, px, py, vx, vy, rotation, value)
    std::vector<std::uint8_t> toBytes() const;
    static bool fromBytes(const std::vector<std::uint8_t>& bytes, Snapshot& out);
};

// ============================================================
//  nova::SnapshotBuffer — snapshots ka window + interpolation
//
//  add() snapshots ko time ke hisaab se sorted rakhta hai (capacity se
//  zyada ho to sabse purana nikal jaata hai).
//
//  sample(t) ka rule:
//    - buffer khaali        -> khaali snapshot (time = t)
//    - ek hi snapshot hai   -> wahi, time = t
//    - t <= sabse purana    -> sabse purana (clamp, peeche extrapolate nahi)
//    - beech me hai         -> do snapshots ke beech lerp (position, velocity,
//                              rotation, value sab linear)
//    - t >= sabse naya      -> extrapolate: position += velocity * dt,
//                              dt = min(t - latest.time, extrapolationLimit)
//                              (default 0.25 second) — usse aage clamp
//
//  Ek entity jo sirf ek snapshot me hai use waisa hi rakha jaata hai
//  (gayab nahi hota, pop bhi nahi karta).
// ============================================================
class SnapshotBuffer {
public:
    static constexpr double kDefaultExtrapolationLimit = 0.25;

    SnapshotBuffer() = default;
    explicit SnapshotBuffer(std::size_t capacity, double extrapolationLimit = kDefaultExtrapolationLimit);

    void add(const Snapshot& snapshot);
    void clear();

    std::size_t size() const { return snapshots_.size(); }
    bool empty() const { return snapshots_.empty(); }
    std::size_t capacity() const { return capacity_; }
    void setCapacity(std::size_t capacity);      // kam karne par purane hat jaate hain

    const Snapshot& at(std::size_t index) const;   // galat index -> khaali snapshot
    const Snapshot& oldest() const;
    const Snapshot& latest() const;

    double oldestTime() const;
    double latestTime() const;

    void setExtrapolationLimit(double seconds);    // < 0 -> 0
    double extrapolationLimit() const { return extrapolationLimit_; }

    Snapshot sample(double time) const;
    bool sampleEntity(double time, std::uint32_t id, SnapshotEntity& out) const;

    std::size_t droppedSnapshots() const { return dropped_; }

private:
    std::vector<Snapshot> snapshots_;       // time ke hisaab se sorted (purana pehle)
    std::size_t capacity_ = 32;
    double extrapolationLimit_ = kDefaultExtrapolationLimit;
    std::size_t dropped_ = 0;
};

} // namespace nova
