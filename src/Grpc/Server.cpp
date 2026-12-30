#include <nova/Grpc/Server.hpp>

#include <algorithm>
#include <cstring>
#include <exception>
#include <mutex>
#include <utility>

#include <nova/Grpc/Message.hpp>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace nova {
namespace Grpc {

namespace {

#if defined(_WIN32)
using raw_socket = SOCKET;
using socklen_type = int;
const raw_socket kNoSocket = INVALID_SOCKET;
void closeRaw(raw_socket s) { ::closesocket(s); }
void shutdownRaw(raw_socket s) { ::shutdown(s, SD_BOTH); }
void ensureNetInit()
{
    static bool done = false;
    if (done) return;
    WSADATA data;
    ::WSAStartup(MAKEWORD(2, 2), &data);
    done = true;
}
#else
using raw_socket = int;
using socklen_type = socklen_t;
const raw_socket kNoSocket = -1;
void closeRaw(raw_socket s) { ::close(s); }
void shutdownRaw(raw_socket s) { ::shutdown(s, SHUT_RDWR); }
void ensureNetInit() {}
#endif

bool sendAllRaw(raw_socket fd, const std::string& bytes)
{
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const int n = static_cast<int>(::send(fd, bytes.data() + offset,
                                              static_cast<int>(bytes.size() - offset), 0));
        if (n <= 0) return false;
        offset += static_cast<std::size_t>(n);
    }
    return true;
}

} // namespace

// ============================================================
//  ServerConnection
// ============================================================

ServerConnection::ServerConnection(const Registry& registry, Emit emit)
    : registry_(registry), emit_(std::move(emit))
{
}

void ServerConnection::start()
{
    if (started_) return;
    started_ = true;
    // HTTP/2 me server ka pehla frame SETTINGS hi hota hai.
    std::vector<std::pair<std::uint16_t, std::uint32_t>> settings = {
        {Http::Http2::SettingMaxConcurrentStreams, 100},
        {Http::Http2::SettingMaxFrameSize, Http::Http2::kDefaultMaxFrameSize}
    };
    send(0, Http::Http2::FrameSettings, 0, Http::Http2::buildSettingsPayload(settings));
}

void ServerConnection::shutdown()
{
    if (goawaySent_) return;
    goawaySent_ = true;
    emit_(Http::Http2::makeGoaway(lastStreamId_, Http::Http2::ErrNoError, "").serialize());
}

void ServerConnection::fail(std::uint32_t errorCode, const std::string& debug)
{
    if (failed_) return;
    failed_ = true;
    if (!goawaySent_) {
        goawaySent_ = true;
        emit_(Http::Http2::makeGoaway(lastStreamId_, errorCode, debug).serialize());
    }
}

void ServerConnection::send(std::uint32_t streamId, std::uint8_t type, std::uint8_t flags,
                            const std::string& payload)
{
    std::string out = Http::Http2::encodeFrameHeader(static_cast<std::uint32_t>(payload.size()), type,
                                                     flags, streamId);
    out += payload;
    if (emit_) emit_(out);
}

void ServerConnection::feed(const std::string& bytes)
{
    if (failed_) return;
    in_ += bytes;

    if (!prefaceDone_) {
        const std::string& pre = Http::Http2::preface();
        const std::size_t common = std::min(pre.size(), in_.size());
        if (pre.compare(0, common, in_, 0, common) != 0) {
            fail(Http::Http2::ErrProtocolError, "bad client preface");
            return;
        }
        if (in_.size() < pre.size()) return;   // preface adhoora
        in_.erase(0, pre.size());
        prefaceDone_ = true;
    }

    while (!failed_) {
        Http::Http2::Frame frame;
        std::size_t consumed = 0;
        const int rc = Http::Http2::parseFrame(in_, frame, consumed, Http::Http2::kDefaultMaxFrameSize);
        if (rc == 0) break;                    // aur bytes chahiye
        if (rc < 0) {
            fail(Http::Http2::ErrFrameSizeError, "frame too large");
            return;
        }
        in_.erase(0, consumed);
        onFrame(frame);
    }
}

void ServerConnection::onFrame(const Http::Http2::Frame& f)
{
    switch (f.type) {
    case Http::Http2::FrameHeaders: onHeaders(f); break;
    case Http::Http2::FrameContinuation: onContinuation(f); break;
    case Http::Http2::FrameData: onData(f); break;
    case Http::Http2::FrameSettings: onSettings(f); break;
    case Http::Http2::FramePing: onPing(f); break;
    case Http::Http2::FrameWindowUpdate: break;         // flow control: abhi ignore
    case Http::Http2::FrameRstStream: break;            // client ne stream chhod di
    case Http::Http2::FrameGoaway:
        failed_ = true;
        break;
    case Http::Http2::FramePriority: break;
    default: break;
    }
}

void ServerConnection::onSettings(const Http::Http2::Frame& f)
{
    if ((f.flags & Http::Http2::FlagAck) != 0) return;   // ack ka ack nahi hota
    emit_(Http::Http2::makeSettingsAck().serialize());
}

void ServerConnection::onPing(const Http::Http2::Frame& f)
{
    if ((f.flags & Http::Http2::FlagAck) != 0) return;
    std::uint64_t opaque = 0;
    if (!Http::Http2::parsePingPayload(f.payload, opaque)) opaque = 0;
    emit_(Http::Http2::makePing(opaque, true).serialize());
}

void ServerConnection::onHeaders(const Http::Http2::Frame& f)
{
    if (f.streamId == 0) {
        fail(Http::Http2::ErrProtocolError, "HEADERS on stream 0");
        return;
    }
    std::string block;
    if (!Http::Http2::parseHeadersPayload(f, block)) {
        fail(Http::Http2::ErrProtocolError, "bad HEADERS payload");
        return;
    }
    if (f.streamId > lastStreamId_) lastStreamId_ = f.streamId;

    StreamState& st = streams_[f.streamId];
    st.gotHeaders = true;
    st.headerBlock += block;
    if ((f.flags & Http::Http2::FlagEndStream) != 0) st.endStream = true;

    if ((f.flags & Http::Http2::FlagEndHeaders) == 0) {
        pendingContinuationStream_ = f.streamId;
        return;
    }
    dispatch(f.streamId);
}

void ServerConnection::onContinuation(const Http::Http2::Frame& f)
{
    if (pendingContinuationStream_ == 0 || f.streamId != pendingContinuationStream_) {
        fail(Http::Http2::ErrProtocolError, "unexpected CONTINUATION");
        return;
    }
    StreamState& st = streams_[f.streamId];
    st.headerBlock += f.payload;
    if ((f.flags & Http::Http2::FlagEndHeaders) != 0) {
        pendingContinuationStream_ = 0;
        dispatch(f.streamId);
    }
}

void ServerConnection::onData(const Http::Http2::Frame& f)
{
    if (f.streamId == 0) {
        fail(Http::Http2::ErrProtocolError, "DATA on stream 0");
        return;
    }
    std::string data;
    if (!Http::Http2::parseDataPayload(f, data)) {
        fail(Http::Http2::ErrProtocolError, "bad DATA payload");
        return;
    }
    // flow control: jitna aaya utna window wapas de do
    if (!data.empty()) {
        emit_(Http::Http2::makeWindowUpdate(0, static_cast<std::uint32_t>(data.size())).serialize());
        emit_(Http::Http2::makeWindowUpdate(f.streamId,
                                            static_cast<std::uint32_t>(data.size())).serialize());
    }
    StreamState& st = streams_[f.streamId];
    st.body += data;
    if ((f.flags & Http::Http2::FlagEndStream) != 0) st.endStream = true;
    if (st.endStream && st.gotHeaders) dispatch(f.streamId);
}

void ServerConnection::dispatch(std::uint32_t streamId)
{
    const auto it = streams_.find(streamId);
    if (it == streams_.end()) return;
    if (it->second.responded || !it->second.gotHeaders) return;
    if (!it->second.endStream) return;            // body abhi aa rahi hai

    it->second.responded = true;
    ++requestCount_;

    const std::string headerBlock = it->second.headerBlock;
    const std::string body = it->second.body;
    streams_.erase(it);

    std::vector<Http::Hpack::HeaderField> fields;
    if (!decoder_.decode(headerBlock, fields)) {
        fail(Http::Http2::ErrCompressionError, "bad header block");
        return;
    }

    std::string path = "/";
    std::string method = "POST";
    Metadata metadata;
    for (const Http::Hpack::HeaderField& h : fields) {
        if (h.name == ":path") path = h.value;
        else if (h.name == ":method") method = h.value;
        else if (!h.name.empty() && h.name[0] != ':') metadata[h.name] = h.value;
    }

    Status status;
    std::string responseBytes;

    if (method != "POST") {
        status = Status(Code::Unimplemented, "gRPC needs POST, got " + method);
    } else {
        std::string requestBytes;
        std::size_t consumed = 0;
        const FrameStatus framed = decodeMessage(body, requestBytes, consumed);
        if (framed == FrameStatus::Compressed) {
            status = Status(Code::Internal, "compressed messages are not supported");
        } else if (framed == FrameStatus::TooLarge) {
            status = Status(Code::ResourceExhausted, "request message too large");
        } else if (framed == FrameStatus::Incomplete) {
            status = Status(Code::Internal, body.empty() ? "missing request message"
                                                         : "truncated request message");
        } else {
            const Handler* handler = registry_.find(path);
            if (handler == nullptr) {
                status = Status(Code::Unimplemented, "unimplemented: " + path);
            } else {
                try {
                    status = (*handler)(requestBytes, responseBytes, metadata);
                } catch (const std::exception& e) {
                    status = Status(Code::Internal, std::string("handler threw: ") + e.what());
                } catch (...) {
                    status = Status(Code::Internal, "handler threw");
                }
            }
        }
    }

    // error par gRPC me response message nahi bheja jata
    const std::string payload = status.ok() ? encodeMessage(responseBytes) : std::string();
    sendStatus(streamId, status, payload);
}

void ServerConnection::sendStatus(std::uint32_t streamId, const Status& status, const std::string& payload)
{
    // ---- response HEADERS ----
    std::vector<Http::Hpack::HeaderField> head;
    head.emplace_back(":status", "200");
    head.emplace_back("content-type", "application/grpc");
    send(streamId, Http::Http2::FrameHeaders, Http::Http2::FlagEndHeaders, encoder_.encode(head));

    // ---- DATA (framed response) ----
    std::size_t offset = 0;
    while (offset < payload.size()) {
        const std::size_t chunk =
            std::min<std::size_t>(Http::Http2::kDefaultMaxFrameSize, payload.size() - offset);
        send(streamId, Http::Http2::FrameData, 0, payload.substr(offset, chunk));
        offset += chunk;
    }

    // ---- trailers: grpc-status + grpc-message, END_STREAM ke saath ----
    const Metadata trailers = status.toTrailers();
    std::vector<Http::Hpack::HeaderField> trailerFields;
    trailerFields.reserve(trailers.size());
    for (const auto& kv : trailers) trailerFields.emplace_back(kv.first, kv.second);
    send(streamId, Http::Http2::FrameHeaders,
         static_cast<std::uint8_t>(Http::Http2::FlagEndHeaders | Http::Http2::FlagEndStream),
         encoder_.encode(trailerFields));
}

// ============================================================
//  Server
// ============================================================

Server::Server() = default;

Server::~Server()
{
    stop();
}

bool Server::listen(const std::string& host, int port)
{
    if (running_.load()) {
        lastError_ = "server already listening";
        return false;
    }
    ensureNetInit();

    const raw_socket fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == kNoSocket) {
        lastError_ = "socket() failed";
        return false;
    }

    int yes = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes),
                 static_cast<socklen_type>(sizeof(yes)));

    sockaddr_in address;
    std::memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port));
    if (::inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1) {
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // host IP nahi -> loopback
    }

    if (::bind(fd, reinterpret_cast<sockaddr*>(&address), static_cast<socklen_type>(sizeof(address))) != 0) {
        closeRaw(fd);
        lastError_ = "bind failed on " + host + ":" + std::to_string(port);
        return false;
    }
    if (::listen(fd, 64) != 0) {
        closeRaw(fd);
        lastError_ = "listen() failed";
        return false;
    }

    sockaddr_in bound;
    std::memset(&bound, 0, sizeof(bound));
    socklen_type boundLen = static_cast<socklen_type>(sizeof(bound));
    port_ = port;
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&bound), &boundLen) == 0) {
        port_ = ntohs(bound.sin_port);   // port 0 -> OS ka diya ephemeral port
    }

    listenFd_ = static_cast<long long>(fd);
    running_.store(true);
    acceptThread_ = std::thread([this]() { acceptLoop(); });
    return true;
}

void Server::acceptLoop()
{
    while (running_.load()) {
        sockaddr_in peer;
        std::memset(&peer, 0, sizeof(peer));
        socklen_type len = static_cast<socklen_type>(sizeof(peer));
        const raw_socket client =
            ::accept(static_cast<raw_socket>(listenFd_), reinterpret_cast<sockaddr*>(&peer), &len);
        if (client == kNoSocket) {
            if (!running_.load()) break;
            continue;
        }
        connections_.fetch_add(1);
        std::lock_guard<std::mutex> lock(mutex_);
        clientFds_.push_back(static_cast<long long>(client));
        threads_.emplace_back([this, client]() {
            serveClient(static_cast<long long>(client));
        });
    }
}

void Server::serveClient(long long rawFd)
{
    const raw_socket fd = static_cast<raw_socket>(rawFd);
    ServerConnection connection(registry_, [fd](const std::string& bytes) {
        sendAllRaw(fd, bytes);
    });
    connection.start();

    char buffer[16384];
    while (running_.load()) {
        const int n = static_cast<int>(::recv(fd, buffer, static_cast<int>(sizeof(buffer)), 0));
        if (n <= 0) break;
        connection.feed(std::string(buffer, static_cast<std::size_t>(n)));
        if (connection.failed()) break;
    }
    closeRaw(fd);
}

void Server::stop()
{
    const bool wasRunning = running_.exchange(false);
    if (!wasRunning && listenFd_ < 0 && threads_.empty()) return;

    if (listenFd_ >= 0) {
        shutdownRaw(static_cast<raw_socket>(listenFd_));
        closeRaw(static_cast<raw_socket>(listenFd_));
        listenFd_ = -1;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const long long fd : clientFds_) shutdownRaw(static_cast<raw_socket>(fd));
    }
    if (acceptThread_.joinable()) acceptThread_.join();

    std::vector<std::thread> threads;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        threads.swap(threads_);
        clientFds_.clear();
    }
    for (std::thread& t : threads) {
        if (t.joinable()) t.join();
    }
}

} // namespace Grpc
} // namespace nova
