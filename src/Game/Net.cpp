// ============================================================
//  nova::Game net — implementation (UDP socket + reliable channel + snapshots)
// ============================================================

#include <nova/Game/Net.hpp>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
// windows.h ke min/max macro std::min / std::max ko tod dete hain -> pehle NOMINMAX
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

namespace nova {

namespace {

// ---- platform socket chhote helpers (Http/Server.cpp wala hi tarika) ----
#if defined(_WIN32)
using socket_handle = SOCKET;
const socket_handle kInvalidHandle = INVALID_SOCKET;
using socklen_type = int;

void closeHandle(socket_handle handle) { ::closesocket(handle); }
int lastSocketError() { return ::WSAGetLastError(); }
bool isWouldBlock(int error)
{
    return error == WSAEWOULDBLOCK || error == WSAEINTR;
}
std::string socketErrorText(int error)
{
    return "socket error " + std::to_string(error);
}
bool setNonBlockingHandle(socket_handle handle)
{
    u_long mode = 1;
    return ::ioctlsocket(handle, FIONBIO, &mode) == 0;
}
#else
using socket_handle = int;
const socket_handle kInvalidHandle = -1;
using socklen_type = socklen_t;

void closeHandle(socket_handle handle) { ::close(handle); }
int lastSocketError() { return errno; }
bool isWouldBlock(int error)
{
    return error == EAGAIN || error == EWOULDBLOCK || error == EINTR;
}
std::string socketErrorText(int error)
{
    return std::strerror(error);
}
bool setNonBlockingHandle(socket_handle handle)
{
    const int flags = ::fcntl(handle, F_GETFL, 0);
    if (flags < 0) return false;
    return ::fcntl(handle, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

std::string ipToString(const in_addr& address)
{
    char text[INET_ADDRSTRLEN] = {0};
    if (::inet_ntop(AF_INET, &address, text, sizeof(text)) == nullptr) return std::string();
    return std::string(text);
}

// host -> sockaddr_in. Khaali / "0.0.0.0" / "*" = sab interface,
// "localhost" = loopback, warna inet_pton phir getaddrinfo (hostname).
bool resolveIpv4(const std::string& host, std::uint16_t port, sockaddr_in& out)
{
    std::memset(&out, 0, sizeof(out));
    out.sin_family = AF_INET;
    out.sin_port = htons(port);

    if (host.empty() || host == "*" || host == "0.0.0.0" || host == "any") {
        out.sin_addr.s_addr = htonl(INADDR_ANY);
        return true;
    }
    if (host == "localhost") {
        out.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        return true;
    }
    if (::inet_pton(AF_INET, host.c_str(), &out.sin_addr) == 1) return true;

    addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* result = nullptr;
    if (::getaddrinfo(host.c_str(), nullptr, &hints, &result) != 0 || result == nullptr) return false;
    out.sin_addr = reinterpret_cast<sockaddr_in*>(result->ai_addr)->sin_addr;
    ::freeaddrinfo(result);
    return true;
}

// ---- chhote little-endian pack/unpack (packet aur snapshot dono me) ----
void putU16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
}

void putU32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
}

void putU64(std::vector<std::uint8_t>& out, std::uint64_t value)
{
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<std::uint8_t>((value >> (i * 8)) & 0xFFu));
    }
}

void putF32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    putU32(out, bits);
}

void putF64(std::vector<std::uint8_t>& out, double value)
{
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    putU64(out, bits);
}

std::uint16_t getU16(const std::uint8_t* p)
{
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[0]) |
                                      (static_cast<std::uint16_t>(p[1]) << 8));
}

std::uint32_t getU32(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t getU64(const std::uint8_t* p)
{
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
        value |= static_cast<std::uint64_t>(p[i]) << (i * 8);
    }
    return value;
}

float getF32(const std::uint8_t* p)
{
    const std::uint32_t bits = getU32(p);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

double getF64(const std::uint8_t* p)
{
    const std::uint64_t bits = getU64(p);
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// ---- reliable channel ka packet header ----
constexpr std::uint8_t kMagic0 = 'N';
constexpr std::uint8_t kMagic1 = 'R';
constexpr std::uint8_t kProtocolVersion = 1;
constexpr std::size_t kHeaderSize = 18;
// UDP datagram ka payload 65507 byte se bada nahi ho sakta (IPv4 65535 - 20 IP - 8 UDP).
// Pehle 65535 se compare hota tha aur 65508..65535 wale packet sendto par EMSGSIZE se
// fail hote the — isliye datagram ki asli limit alag rakhi hai.
constexpr std::size_t kMaxDatagram = 65507;
// ek message ka payload = datagram limit - header (65489), taaki header ke baad bhi
// poora packet ek hi datagram me fit ho. (length field uint16 hai -> 65535 tak hota hai.)
constexpr std::size_t kMaxPayload = kMaxDatagram - kHeaderSize;
constexpr std::uint32_t kReceiveWindow = 32;   // ackBits 32 bit ka hai

} // namespace

// ============================================================
//  NetAddress
// ============================================================
std::string NetAddress::toString() const
{
    return host + ":" + std::to_string(static_cast<unsigned int>(port));
}

bool NetAddress::parse(const std::string& text, NetAddress& out)
{
    const std::size_t colon = text.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= text.size()) return false;

    const std::string hostPart = text.substr(0, colon);
    const std::string portPart = text.substr(colon + 1);
    if (portPart.size() > 5) return false;

    int portValue = 0;
    for (char c : portPart) {
        if (c < '0' || c > '9') return false;
        portValue = portValue * 10 + (c - '0');
    }
    if (portValue <= 0 || portValue > 65535) return false;

    out.host = hostPart;
    out.port = static_cast<std::uint16_t>(portValue);
    return true;
}

// ============================================================
//  UdpSocket
// ============================================================
UdpSocket::UdpSocket() = default;

UdpSocket::~UdpSocket()
{
    close();
}

bool UdpSocket::bind(std::uint16_t port)
{
    return bind("0.0.0.0", port);
}

bool UdpSocket::bind(const std::string& host, std::uint16_t port)
{
    if (isOpen()) close();
    lastError_.clear();

#if defined(_WIN32)
    WSADATA wsa;
    if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        lastError_ = "WSAStartup failed";
        return false;
    }
    wsaStarted_ = true;
#endif

    const socket_handle handle = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (handle == kInvalidHandle) {
        lastError_ = "socket() failed: " + socketErrorText(lastSocketError());
#if defined(_WIN32)
        if (wsaStarted_) {
            ::WSACleanup();
            wsaStarted_ = false;
        }
#endif
        return false;
    }

    // port turant dobara bind ho sake (test / restart me kaam aata hai)
    const int reuse = 1;
    ::setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse),
                 static_cast<socklen_type>(sizeof(reuse)));

    sockaddr_in address;
    if (!resolveIpv4(host, port, address)) {
        lastError_ = "host resolve nahi hua: " + host;
        closeHandle(handle);
#if defined(_WIN32)
        if (wsaStarted_) {
            ::WSACleanup();
            wsaStarted_ = false;
        }
#endif
        return false;
    }

    if (::bind(handle, reinterpret_cast<sockaddr*>(&address), static_cast<socklen_type>(sizeof(address))) != 0) {
        lastError_ = "bind() failed: " + socketErrorText(lastSocketError());
        closeHandle(handle);
#if defined(_WIN32)
        if (wsaStarted_) {
            ::WSACleanup();
            wsaStarted_ = false;
        }
#endif
        return false;
    }

    // recvFrom kabhi block na kare
    if (!setNonBlockingHandle(handle)) {
        lastError_ = "non-blocking set nahi hua: " + socketErrorText(lastSocketError());
        closeHandle(handle);
#if defined(_WIN32)
        if (wsaStarted_) {
            ::WSACleanup();
            wsaStarted_ = false;
        }
#endif
        return false;
    }

    // OS ne jo port diya wo pata karo (port 0 diya tha to yahi asli port hai)
    sockaddr_in actual;
    std::memset(&actual, 0, sizeof(actual));
    socklen_type actualLength = static_cast<socklen_type>(sizeof(actual));
    if (::getsockname(handle, reinterpret_cast<sockaddr*>(&actual), &actualLength) == 0) {
        localPort_ = ntohs(actual.sin_port);
        localHost_ = ipToString(actual.sin_addr);
    } else {
        localPort_ = port;
        localHost_ = host;
    }

    handle_ = static_cast<std::intptr_t>(handle);
    return true;
}

void UdpSocket::close()
{
    if (handle_ >= 0) {
        closeHandle(static_cast<socket_handle>(handle_));
        handle_ = -1;
    }
#if defined(_WIN32)
    if (wsaStarted_) {
        ::WSACleanup();
        wsaStarted_ = false;
    }
#endif
    localPort_ = 0;
    localHost_.clear();
}

bool UdpSocket::sendTo(const void* data, std::size_t size, const NetAddress& to)
{
    if (!isOpen()) {
        lastError_ = "socket band hai (pehle bind() karo)";
        return false;
    }
    if (size > kMaxDatagram) {
        lastError_ = "datagram bahut bada hai (max 65507 byte)";
        return false;
    }

    sockaddr_in address;
    if (!resolveIpv4(to.host, to.port, address)) {
        lastError_ = "host resolve nahi hua: " + to.host;
        return false;
    }

    const socket_handle handle = static_cast<socket_handle>(handle_);
    const int sent = static_cast<int>(::sendto(
        handle, static_cast<const char*>(data), static_cast<int>(size), 0,
        reinterpret_cast<const sockaddr*>(&address), static_cast<socklen_type>(sizeof(address))));
    if (sent < 0) {
        lastError_ = "sendto() failed: " + socketErrorText(lastSocketError());
        return false;
    }
    return true;
}

int UdpSocket::recvFrom(void* buffer, std::size_t capacity, NetAddress& from)
{
    if (!isOpen()) return -1;
    if (buffer == nullptr || capacity == 0) return -1;

    sockaddr_in address;
    std::memset(&address, 0, sizeof(address));
    socklen_type addressLength = static_cast<socklen_type>(sizeof(address));

    const socket_handle handle = static_cast<socket_handle>(handle_);
    const int received = static_cast<int>(::recvfrom(
        handle, static_cast<char*>(buffer), static_cast<int>(capacity), 0,
        reinterpret_cast<sockaddr*>(&address), &addressLength));

    if (received < 0) {
        const int error = lastSocketError();
        if (isWouldBlock(error)) return 0;      // kuch nahi aaya — koi error nahi
        lastError_ = "recvfrom() failed: " + socketErrorText(error);
        return -1;
    }

    from.host = ipToString(address.sin_addr);
    from.port = ntohs(address.sin_port);
    return received;
}

bool UdpSocket::recvFrom(std::string& out, NetAddress& from)
{
    std::uint8_t buffer[65536];
    const int received = recvFrom(buffer, sizeof(buffer), from);
    if (received <= 0) return false;            // 0 = kuch nahi, -1 = error
    out.assign(reinterpret_cast<const char*>(buffer), static_cast<std::size_t>(received));
    return true;
}

bool UdpSocket::setNonBlocking(bool on)
{
    if (!isOpen()) return false;
    const socket_handle handle = static_cast<socket_handle>(handle_);
#if defined(_WIN32)
    u_long mode = on ? 1 : 0;
    if (::ioctlsocket(handle, FIONBIO, &mode) != 0) {
        lastError_ = "ioctlsocket() failed: " + socketErrorText(lastSocketError());
        return false;
    }
    return true;
#else
    const int flags = ::fcntl(handle, F_GETFL, 0);
    if (flags < 0) return false;
    const int next = on ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    if (::fcntl(handle, F_SETFL, next) != 0) {
        lastError_ = "fcntl() failed: " + socketErrorText(lastSocketError());
        return false;
    }
    return true;
#endif
}

bool UdpSocket::setBroadcast(bool on)
{
    if (!isOpen()) return false;
    const int value = on ? 1 : 0;
    const socket_handle handle = static_cast<socket_handle>(handle_);
    if (::setsockopt(handle, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&value),
                     static_cast<socklen_type>(sizeof(value))) != 0) {
        lastError_ = "SO_BROADCAST failed: " + socketErrorText(lastSocketError());
        return false;
    }
    return true;
}

// ============================================================
//  ReliableChannel
// ============================================================
ReliableChannel::ReliableChannel(SendFn sendFn, const ReliableConfig& config)
    : sendFn_(std::move(sendFn)), config_(config)
{
    setConfig(config_);
}

void ReliableChannel::setConfig(const ReliableConfig& config)
{
    config_ = config;
    if (config_.windowSize < 1) config_.windowSize = 1;
    if (config_.windowSize > static_cast<int>(kReceiveWindow)) {
        config_.windowSize = static_cast<int>(kReceiveWindow);
    }
    if (!(config_.resendTimeout > 0.0f)) config_.resendTimeout = 0.001f;
}

void ReliableChannel::reset()
{
    nextSeq_ = 1;
    pending_.clear();
    now_ = 0.0;
    deliverSeq_ = 1;
    recvMax_ = 0;
    receivedMask_ = 0;
    held_.clear();
    deliveredCount_ = 0;
    sentPackets_ = 0;
    receivedPackets_ = 0;
    resentPackets_ = 0;
    duplicatePackets_ = 0;
    droppedPackets_ = 0;
    ackedMessages_ = 0;
}

std::uint32_t ReliableChannel::buildAckBits() const
{
    std::uint32_t bits = 0;
    if (recvMax_ == 0) return 0;

    for (std::uint32_t i = 0; i < 32; ++i) {
        if (recvMax_ < i + 1) break;
        const std::uint32_t seq = recvMax_ - 1 - i;
        if (seq == 0) break;                    // seq 0 kabhi hota hi nahi

        bool got = false;
        if (seq < deliverSeq_) {
            got = true;                         // pehle hi deliver ho chuka
        } else {
            const std::uint32_t offset = seq - deliverSeq_;
            got = offset < kReceiveWindow && ((receivedMask_ >> offset) & 1u) != 0;
        }
        if (got) bits |= (1u << i);
    }
    return bits;
}

bool ReliableChannel::isAcked(std::uint32_t seq, std::uint32_t ack, std::uint32_t ackBits) const
{
    if (seq == 0 || ack == 0) return false;
    if (seq == ack) return true;
    if (seq > ack) return false;
    const std::uint32_t diff = ack - seq;
    if (diff > 32) return false;
    return ((ackBits >> (diff - 1)) & 1u) != 0;
}

void ReliableChannel::transmit(std::uint32_t seq, const std::string& payload)
{
    // send() kMaxPayload se bada payload pehle hi mana kar deta hai, isliye yahan
    // truncation nahi hoti; ye sirf aakhri guard hai.
    const std::size_t payloadSize = std::min(payload.size(), kMaxPayload);

    std::vector<std::uint8_t> packet;
    packet.reserve(kHeaderSize + payloadSize);
    packet.push_back(kMagic0);
    packet.push_back(kMagic1);
    packet.push_back(kProtocolVersion);
    packet.push_back(payloadSize > 0 ? 1u : 0u);          // flags: bit0 = payload
    putU32(packet, seq);
    putU32(packet, recvMax_);                             // ack
    putU32(packet, buildAckBits());                       // ackBits
    putU16(packet, static_cast<std::uint16_t>(payloadSize));
    packet.insert(packet.end(), payload.begin(), payload.begin() + static_cast<std::ptrdiff_t>(payloadSize));

    ++sentPackets_;
    if (sendFn_) sendFn_(packet);
}

void ReliableChannel::sendAck()
{
    transmit(0, std::string());     // seq 0 + khaali payload = pure ack packet
}

void ReliableChannel::flush()
{
    if (!sendFn_ || pending_.empty()) return;

    const std::uint32_t oldest = pending_.front().first;
    const std::uint32_t window = static_cast<std::uint32_t>(config_.windowSize);

    for (auto& entry : pending_) {
        if (entry.second.lastSentAt >= 0.0) continue;          // ek baar bhej diya
        if (entry.first - oldest >= window) break;             // window bhar gaya
        transmit(entry.first, entry.second.data);
        entry.second.lastSentAt = now_;
        entry.second.sends = 1;
    }
}

std::uint32_t ReliableChannel::send(const std::string& payload)
{
    // chupchap kata hua message bhejne se accha hai saaf-saaf mana kar dena:
    // kMaxPayload se bada payload ek datagram me nahi ja sakta.
    if (payload.size() > kMaxPayload) {
        throw std::length_error("ReliableChannel::send: payload " +
                                std::to_string(payload.size()) + " byte hai, max " +
                                std::to_string(kMaxPayload) + " byte");
    }

    const std::uint32_t seq = nextSeq_++;
    Pending entry;
    entry.data = payload;
    entry.lastSentAt = -1.0;
    entry.sends = 0;
    pending_.emplace_back(seq, std::move(entry));
    flush();
    return seq;
}

std::uint32_t ReliableChannel::send(const std::vector<std::uint8_t>& payload)
{
    return send(std::string(payload.begin(), payload.end()));
}

void ReliableChannel::poll(float dt)
{
    if (dt > 0.0f) now_ += static_cast<double>(dt);
    if (!sendFn_) return;

    flush();

    const double timeout = static_cast<double>(config_.resendTimeout);
    for (auto it = pending_.begin(); it != pending_.end();) {
        Pending& entry = it->second;
        if (entry.lastSentAt < 0.0) {
            ++it;
            continue;
        }
        if (now_ - entry.lastSentAt < timeout) {
            ++it;
            continue;
        }
        if (config_.maxResends > 0 && entry.sends >= config_.maxResends) {
            it = pending_.erase(it);      // itni baar bhej liya, ab chhod do
            continue;
        }
        transmit(it->first, entry.data);
        entry.lastSentAt = now_;
        ++entry.sends;
        ++resentPackets_;
        ++it;
    }
}

void ReliableChannel::onPacket(const std::vector<std::uint8_t>& bytes, std::vector<std::string>& out)
{
    if (bytes.size() < kHeaderSize || bytes[0] != kMagic0 || bytes[1] != kMagic1 ||
        bytes[2] != kProtocolVersion) {
        ++droppedPackets_;
        return;
    }

    const std::uint8_t flags = bytes[3];
    const std::uint32_t seq = getU32(bytes.data() + 4);
    const std::uint32_t ack = getU32(bytes.data() + 8);
    const std::uint32_t ackBits = getU32(bytes.data() + 12);
    const std::uint16_t length = getU16(bytes.data() + 16);

    if (bytes.size() < kHeaderSize + static_cast<std::size_t>(length)) {
        ++droppedPackets_;
        return;
    }
    ++receivedPackets_;

    // ---- 1) peer ne jo ack bheja use lagao ----
    if (ack != 0) {
        for (auto it = pending_.begin(); it != pending_.end();) {
            if (isAcked(it->first, ack, ackBits)) {
                ++ackedMessages_;
                it = pending_.erase(it);
            } else {
                ++it;
            }
        }
    }

    // ---- 2) payload ----
    // Pure ack packet sirf seq == 0 hota hai (sendAck() wahi bhejta hai).
    // Data message ka seq hamesha >= 1 hota hai — uska payload khaali bhi ho sakta
    // hai (send("")), aur use normal message ki tarah hi record/deliver karna hai.
    // Pehle "payload hai?" par early return tha, isliye khaali message kabhi
    // deliverSeq_ aage nahi badhata tha aur uske baad ka har message atak jata tha.
    if (seq == 0) {
        if ((flags & 1u) != 0 || length > 0) ++droppedPackets_;   // seq 0 par payload galat hai
        return;                       // pure ack — usse ack ka ack nahi jaata
    }

    const std::string payload(reinterpret_cast<const char*>(bytes.data() + kHeaderSize), length);

    if (seq < deliverSeq_) {
        ++duplicatePackets_;          // pehle mil chuka / purana
    } else if (seq - deliverSeq_ >= kReceiveWindow) {
        ++droppedPackets_;            // window se bahut aage
    } else {
        const std::uint32_t offset = seq - deliverSeq_;
        const std::uint32_t bit = 1u << offset;
        if ((receivedMask_ & bit) != 0) {
            ++duplicatePackets_;
        } else {
            receivedMask_ |= bit;
            held_.emplace_back(seq, payload);
            std::sort(held_.begin(), held_.end(),
                      [](const std::pair<std::uint32_t, std::string>& a,
                         const std::pair<std::uint32_t, std::string>& b) { return a.first < b.first; });
            if (seq > recvMax_) recvMax_ = seq;
        }
    }

    // ---- 3) jo shuru se lagataar taiyaar hai, order me deliver karo ----
    while (!held_.empty() && held_.front().first == deliverSeq_) {
        out.push_back(held_.front().second);
        held_.erase(held_.begin());
        ++deliverSeq_;
        receivedMask_ >>= 1;
        ++deliveredCount_;
    }

    sendAck();
}

std::vector<std::string> ReliableChannel::onPacket(const std::vector<std::uint8_t>& bytes)
{
    std::vector<std::string> out;
    onPacket(bytes, out);
    return out;
}

// ============================================================
//  Snapshot
// ============================================================
const SnapshotEntity* Snapshot::find(std::uint32_t id) const
{
    for (const SnapshotEntity& entity : entities) {
        if (entity.id == id) return &entity;
    }
    return nullptr;
}

SnapshotEntity* Snapshot::find(std::uint32_t id)
{
    for (SnapshotEntity& entity : entities) {
        if (entity.id == id) return &entity;
    }
    return nullptr;
}

SnapshotEntity& Snapshot::set(const SnapshotEntity& entity)
{
    for (SnapshotEntity& existing : entities) {
        if (existing.id == entity.id) {
            existing = entity;
            return existing;
        }
    }
    entities.push_back(entity);
    return entities.back();
}

bool Snapshot::remove(std::uint32_t id)
{
    for (std::size_t i = 0; i < entities.size(); ++i) {
        if (entities[i].id == id) {
            entities.erase(entities.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

std::vector<std::uint8_t> Snapshot::toBytes() const
{
    std::vector<std::uint8_t> out;
    out.reserve(15 + entities.size() * 28);
    out.push_back(1);                                  // format version
    putU32(out, tick);
    putF64(out, time);
    putU16(out, static_cast<std::uint16_t>(std::min<std::size_t>(entities.size(), 0xFFFF)));

    const std::size_t count = std::min<std::size_t>(entities.size(), 0xFFFF);
    for (std::size_t i = 0; i < count; ++i) {
        const SnapshotEntity& entity = entities[i];
        putU32(out, entity.id);
        putF32(out, entity.position.x);
        putF32(out, entity.position.y);
        putF32(out, entity.velocity.x);
        putF32(out, entity.velocity.y);
        putF32(out, entity.rotation);
        putF32(out, entity.value);
    }
    return out;
}

bool Snapshot::fromBytes(const std::vector<std::uint8_t>& bytes, Snapshot& out)
{
    constexpr std::size_t kFixed = 1 + 4 + 8 + 2;
    if (bytes.size() < kFixed) return false;
    if (bytes[0] != 1) return false;

    const std::uint32_t tick = getU32(bytes.data() + 1);
    const double time = getF64(bytes.data() + 5);
    const std::uint16_t count = getU16(bytes.data() + 13);
    if (bytes.size() < kFixed + static_cast<std::size_t>(count) * 28) return false;

    Snapshot result;
    result.tick = tick;
    result.time = time;
    result.entities.reserve(count);

    const std::uint8_t* cursor = bytes.data() + kFixed;
    for (std::uint16_t i = 0; i < count; ++i) {
        SnapshotEntity entity;
        entity.id = getU32(cursor + 0);
        entity.position = Vec2(getF32(cursor + 4), getF32(cursor + 8));
        entity.velocity = Vec2(getF32(cursor + 12), getF32(cursor + 16));
        entity.rotation = getF32(cursor + 20);
        entity.value = getF32(cursor + 24);
        result.entities.push_back(entity);
        cursor += 28;
    }
    out = result;
    return true;
}

// ============================================================
//  SnapshotBuffer
// ============================================================
namespace {

const Snapshot& emptySnapshot()
{
    static const Snapshot kEmpty;
    return kEmpty;
}

} // namespace

SnapshotBuffer::SnapshotBuffer(std::size_t capacity, double extrapolationLimit)
    : capacity_(capacity < 1 ? 1 : capacity)
{
    setExtrapolationLimit(extrapolationLimit);
}

void SnapshotBuffer::setCapacity(std::size_t capacity)
{
    capacity_ = capacity < 1 ? 1 : capacity;
    while (snapshots_.size() > capacity_) {
        snapshots_.erase(snapshots_.begin());
        ++dropped_;
    }
}

void SnapshotBuffer::setExtrapolationLimit(double seconds)
{
    extrapolationLimit_ = seconds > 0.0 ? seconds : 0.0;
}

void SnapshotBuffer::add(const Snapshot& snapshot)
{
    if (snapshots_.empty()) {
        snapshots_.push_back(snapshot);
        return;
    }
    if (snapshot.time < snapshots_.front().time) {
        ++dropped_;          // sabse purane se bhi purana — kisi kaam ka nahi
        return;
    }

    std::size_t index = 0;
    while (index < snapshots_.size() && snapshots_[index].time < snapshot.time) ++index;

    if (index < snapshots_.size() && snapshots_[index].time == snapshot.time) {
        snapshots_[index] = snapshot;      // wahi time — naya data jit jaata hai
    } else {
        snapshots_.insert(snapshots_.begin() + static_cast<std::ptrdiff_t>(index), snapshot);
    }

    while (snapshots_.size() > capacity_) {
        snapshots_.erase(snapshots_.begin());
        ++dropped_;
    }
}

void SnapshotBuffer::clear()
{
    snapshots_.clear();
    dropped_ = 0;
}

const Snapshot& SnapshotBuffer::at(std::size_t index) const
{
    if (index >= snapshots_.size()) return emptySnapshot();
    return snapshots_[index];
}

const Snapshot& SnapshotBuffer::oldest() const
{
    return snapshots_.empty() ? emptySnapshot() : snapshots_.front();
}

const Snapshot& SnapshotBuffer::latest() const
{
    return snapshots_.empty() ? emptySnapshot() : snapshots_.back();
}

double SnapshotBuffer::oldestTime() const
{
    return snapshots_.empty() ? 0.0 : snapshots_.front().time;
}

double SnapshotBuffer::latestTime() const
{
    return snapshots_.empty() ? 0.0 : snapshots_.back().time;
}

Snapshot SnapshotBuffer::sample(double time) const
{
    Snapshot result;
    result.time = time;
    if (snapshots_.empty()) return result;

    // ek hi snapshot — beech kisi ka nahi, wahi do
    if (snapshots_.size() == 1) {
        result = snapshots_.front();
        result.time = time;
        return result;
    }

    // peeche — clamp (purane snapshot se aage nahi kheenchte)
    if (time <= snapshots_.front().time) {
        result = snapshots_.front();
        result.time = time;
        return result;
    }

    // aage — velocity se extrapolate, par extrapolationLimit se zyada nahi
    if (time >= snapshots_.back().time) {
        const Snapshot& newest = snapshots_.back();
        result = newest;
        result.time = time;
        double dt = time - newest.time;
        if (dt > extrapolationLimit_) dt = extrapolationLimit_;
        if (dt > 0.0) {
            const float step = static_cast<float>(dt);
            for (SnapshotEntity& entity : result.entities) {
                entity.position = entity.position + entity.velocity * step;
            }
        }
        return result;
    }

    // beech me — a aur b ke beech lerp
    std::size_t index = 0;
    while (index + 2 < snapshots_.size() && snapshots_[index + 1].time <= time) ++index;
    const Snapshot& a = snapshots_[index];
    const Snapshot& b = snapshots_[index + 1];

    const double span = b.time - a.time;
    double alpha = span > 0.0 ? (time - a.time) / span : 0.0;
    if (alpha < 0.0) alpha = 0.0;
    if (alpha > 1.0) alpha = 1.0;
    const float t = static_cast<float>(alpha);

    result.tick = a.tick;
    result.time = time;
    result.entities.reserve(a.entities.size() + b.entities.size());

    for (const SnapshotEntity& ea : a.entities) {
        const SnapshotEntity* eb = b.find(ea.id);
        if (eb == nullptr) {
            result.entities.push_back(ea);       // sirf a me hai — waisa hi
            continue;
        }
        SnapshotEntity entity;
        entity.id = ea.id;
        entity.position = ea.position.lerp(eb->position, t);
        entity.velocity = ea.velocity.lerp(eb->velocity, t);
        entity.rotation = ea.rotation + (eb->rotation - ea.rotation) * t;
        entity.value = ea.value + (eb->value - ea.value) * t;
        result.entities.push_back(entity);
    }
    for (const SnapshotEntity& eb : b.entities) {
        if (a.find(eb.id) == nullptr) result.entities.push_back(eb);   // sirf b me hai
    }
    return result;
}

bool SnapshotBuffer::sampleEntity(double time, std::uint32_t id, SnapshotEntity& out) const
{
    const Snapshot sampled = sample(time);
    const SnapshotEntity* entity = sampled.find(id);
    if (entity == nullptr) return false;
    out = *entity;
    return true;
}

} // namespace nova
