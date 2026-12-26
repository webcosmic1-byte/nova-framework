// ============================================================
//  nova::Server — implementation
//  poll()-based event loop + worker thread pool + optional TLS + WebSocket
// ============================================================

#include <nova/Http/Server.hpp>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <fcntl.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <poll.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

#include "TlsInternal.hpp"
#include "WebSocketInternal.hpp"

namespace nova {

namespace {

#if defined(_WIN32)
using socket_t = SOCKET;
const socket_t kInvalidSocket = INVALID_SOCKET;
void closeSocket(socket_t fd) { ::closesocket(fd); }
void shutdownSocket(socket_t fd) { ::shutdown(fd, SD_BOTH); }
bool setNonBlocking(socket_t fd)
{
    u_long mode = 1;
    return ::ioctlsocket(fd, FIONBIO, &mode) == 0;
}
#else
using socket_t = int;
const socket_t kInvalidSocket = -1;
void closeSocket(socket_t fd) { ::close(fd); }
void shutdownSocket(socket_t fd) { ::shutdown(fd, SHUT_RDWR); }
bool setNonBlocking(socket_t fd)
{
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

#if defined(_WIN32)
using pollfd_t = WSAPOLLFD;
int pollSockets(pollfd_t* fds, int n, int timeoutMs) { return ::WSAPoll(fds, n, timeoutMs); }
const short kPollIn = POLLRDNORM;
const short kPollOut = POLLWRNORM;
#else
using pollfd_t = pollfd;
int pollSockets(pollfd_t* fds, int n, int timeoutMs)
{
    return ::poll(fds, static_cast<nfds_t>(n), timeoutMs);
}
const short kPollIn = POLLIN;
const short kPollOut = POLLOUT;
#endif

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// "content-length" header ki value (head text se)
std::size_t findContentLength(const std::string& head)
{
    const std::string lower = lowerCopy(head);
    const std::string key = "content-length:";
    const std::size_t pos = lower.find(key);
    if (pos == std::string::npos) return 0;
    std::size_t start = pos + key.size();
    while (start < lower.size() && (lower[start] == ' ' || lower[start] == '\t')) ++start;
    std::size_t end = start;
    while (end < lower.size() && std::isdigit(static_cast<unsigned char>(lower[end]))) ++end;
    if (end == start) return 0;
    try {
        const long long value = std::stoll(lower.substr(start, end - start));
        return value > 0 ? static_cast<std::size_t>(value) : 0;
    } catch (...) {
        return 0;
    }
}

// chhota thread pool: worker threads request handlers chalate hain
class ThreadPool {
public:
    explicit ThreadPool(std::size_t threads)
    {
        if (threads == 0) threads = 1;
        workers_.reserve(threads);
        for (std::size_t i = 0; i < threads; ++i) {
            workers_.emplace_back([this] { workerLoop(); });
        }
    }

    ~ThreadPool() { shutdown(); }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    void submit(std::function<void()> task)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stop_) return;
            queue_.push_back(std::move(task));
        }
        cv_.notify_one();
    }

    std::size_t size() const { return workers_.size(); }

    void shutdown()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stop_) return;
            stop_ = true;
        }
        cv_.notify_all();
        for (std::thread& t : workers_) {
            if (t.joinable()) t.join();
        }
        workers_.clear();
    }

private:
    void workerLoop()
    {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this] { return stop_ || !queue_.empty(); });
                if (queue_.empty()) {
                    if (stop_) return;
                    continue;
                }
                task = std::move(queue_.front());
                queue_.pop_front();
            }
            try {
                task();
            } catch (...) {
                // handler ka exception server ko nahi girana chahiye
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> queue_;
    std::vector<std::thread> workers_;
    bool stop_ = false;
};

} // namespace

// ============================================================
//  Server ka private state
// ============================================================

struct Server::TlsState {
    tls::Context* ctx = nullptr;
    ~TlsState()
    {
        if (ctx != nullptr) tls::contextDestroy(ctx);
    }
};

struct Server::Conn {
    socket_t fd = kInvalidSocket;
    std::uint64_t id = 0;

    std::string in;                  // read buffer (event loop thread)
    std::string out;                 // pending write bytes (outMutex)
    mutable std::mutex outMutex;

    bool headersDone = false;
    std::size_t headerEnd = 0;
    std::size_t contentLength = 0;

    std::atomic<bool> inFlight{false};
    std::atomic<bool> closing{false};
    bool websocket = false;
    std::string wsBuffer;
    std::shared_ptr<WebSocketConnection::Impl> wsImpl;
    std::shared_ptr<WebSocketConnection> wsConn;
    bool wsCloseNotified = false;

    tls::Conn* ssl = nullptr;
    bool tls = false;
    bool handshaking = false;
    bool tlsWantWrite = false;

    std::chrono::steady_clock::time_point lastActive;
    std::string remoteAddress;
    int remotePort = 0;
};

struct Server::Loop {
    std::map<std::uint64_t, std::shared_ptr<Conn>> conns;
    std::unique_ptr<ThreadPool> pool;
    std::uint64_t nextId = 1;
};

// ============================================================
//  construction
// ============================================================

Server::Server() = default;

Server::Server(Router& router) : router_(&router) {}

Server::~Server()
{
    stop();
    wait();
}

// ============================================================
//  config
// ============================================================

Server& Server::setHost(const std::string& host)
{
    host_ = host;
    return *this;
}

Server& Server::setPort(int port)
{
    port_ = port;
    return *this;
}

Server& Server::setBacklog(int backlog)
{
    backlog_ = backlog;
    return *this;
}

Server& Server::setTimeout(int seconds)
{
    timeout_ = seconds;
    return *this;
}

Server& Server::setMaxBodySize(std::size_t bytes)
{
    maxBodySize_ = bytes;
    return *this;
}

Server& Server::setRouter(Router& router)
{
    router_ = &router;
    return *this;
}

Server& Server::onRequest(Handler handler)
{
    handler_ = std::move(handler);
    return *this;
}

Server& Server::setServerHeader(const std::string& name)
{
    serverHeader_ = name;
    return *this;
}

Server& Server::setThreads(std::size_t count)
{
    threads_ = count;
    return *this;
}

Server& Server::setMaxConnections(std::size_t count)
{
    maxConnections_ = count == 0 ? 1 : count;
    return *this;
}

std::size_t Server::threadCount() const
{
    if (threads_ != 0) return threads_;
    unsigned n = std::thread::hardware_concurrency();
    if (n == 0) n = 4;
    if (n < 4) n = 4;
    if (n > 64) n = 64;
    return n;
}

std::size_t Server::maxConnections() const
{
    return maxConnections_;
}

std::size_t Server::activeConnections() const
{
    return loop_ ? loop_->conns.size() : 0;
}

// ============================================================
//  HTTPS (TLS)
// ============================================================

Server& Server::setCertificate(const std::string& certFile, const std::string& keyFile)
{
    certFile_ = certFile;
    keyFile_ = keyFile;
    return *this;
}

bool Server::isTls() const
{
    return tls_ != nullptr || (!certFile_.empty() && !keyFile_.empty());
}

std::string Server::tlsError() const
{
    return tlsError_;
}

// ============================================================
//  WebSocket
// ============================================================

Server& Server::onWebSocket(const std::string& path, WebSocketHandler handler)
{
    wsHandlers_.emplace_back(path, std::move(handler));
    return *this;
}

Server::WebSocketHandler* Server::findWsHandler(const std::string& path)
{
    for (auto& item : wsHandlers_) {
        if (item.first.empty() || item.first == "*" || item.first == path) return &item.second;
    }
    return nullptr;
}

// ============================================================
//  lifecycle
// ============================================================

bool Server::start()
{
    if (running_.load()) return false;

#if defined(_WIN32)
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        setLastError("WSAStartup failed");
        return false;
    }
#endif

    // TLS context (agar certificate diya gaya hai)
    tls_.reset();
    tlsError_.clear();
    if (!certFile_.empty() || !keyFile_.empty()) {
        if (certFile_.empty() || keyFile_.empty()) {
            setLastError("setCertificate: certificate aur key dono chahiye");
            return false;
        }
        std::string error;
        tls::Context* ctx = tls::contextCreate(certFile_, keyFile_, error);
        if (ctx == nullptr) {
            tlsError_ = error;
            setLastError(error);
            return false;
        }
        tls_.reset(new TlsState());
        tls_->ctx = ctx;
    }

    socket_t fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == kInvalidSocket) {
        setLastError("socket() failed");
#if defined(_WIN32)
        WSACleanup();
#endif
        return false;
    }

    int option = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR,
                 reinterpret_cast<const char*>(&option), sizeof(option));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port_));

    std::string bindHost = host_;
    if (bindHost.empty() || bindHost == "*" || bindHost == "0.0.0.0") {
        address.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (bindHost == "localhost") {
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    } else if (::inet_pton(AF_INET, bindHost.c_str(), &address.sin_addr) != 1) {
        setLastError("bad host \"" + bindHost + "\"");
        closeSocket(fd);
#if defined(_WIN32)
        WSACleanup();
#endif
        return false;
    }

    if (::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        setLastError("bind() failed on " + host_ + ":" + std::to_string(port_));
        closeSocket(fd);
#if defined(_WIN32)
        WSACleanup();
#endif
        return false;
    }
    if (::listen(fd, backlog_) != 0) {
        setLastError("listen() failed");
        closeSocket(fd);
#if defined(_WIN32)
        WSACleanup();
#endif
        return false;
    }

    sockaddr_in actual{};
#if defined(_WIN32)
    int length = sizeof(actual);
#else
    socklen_t length = sizeof(actual);
#endif
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&actual), &length) == 0) {
        boundPort_.store(ntohs(actual.sin_port));
    } else {
        boundPort_.store(port_);
    }

    setNonBlocking(fd);

    listenFd_.store(static_cast<std::intptr_t>(fd));
    running_.store(true);

    loop_.reset(new Loop());
    loop_->pool.reset(new ThreadPool(threadCount()));

    acceptLoop();

    if (loop_ && loop_->pool) loop_->pool->shutdown();
    if (loop_) {
        std::vector<std::shared_ptr<Conn>> all;
        all.reserve(loop_->conns.size());
        for (auto& kv : loop_->conns) all.push_back(kv.second);
        for (auto& c : all) closeConn(c);
        loop_->conns.clear();
    }
    loop_.reset();

    running_.store(false);
    listenFd_.store(-1);
    closeSocket(fd);

#if defined(_WIN32)
    WSACleanup();
#endif
    return true;
}

bool Server::startAsync()
{
    if (running_.load() || thread_.joinable()) return false;
    boundPort_.store(0);                 // pichhle run ka port galti se na mile
    thread_ = std::thread([this] { start(); });

    // listen shuru hone tak thoda ruk jao (max 2 second)
    for (int i = 0; i < 2000; ++i) {
        if (boundPort_.load() > 0) return true;
        if (!thread_.joinable()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return boundPort_.load() > 0;
}

void Server::stop()
{
    running_.store(false);
    const std::intptr_t fd = listenFd_.load();
    if (fd >= 0) {
        shutdownSocket(static_cast<socket_t>(fd));
    }
}

bool Server::isRunning() const
{
    return running_.load();
}

void Server::wait()
{
    if (thread_.joinable()) thread_.join();
}

// ============================================================
//  info
// ============================================================

const std::string& Server::host() const
{
    return host_;
}

int Server::port() const
{
    return port_;
}

int Server::boundPort() const
{
    return boundPort_.load();
}

std::string Server::address() const
{
    const std::string scheme = isTls() ? "https://" : "http://";
    return scheme + host_ + ":" + std::to_string(boundPort_.load());
}

std::size_t Server::requestCount() const
{
    return requestCount_.load();
}

std::size_t Server::connectionCount() const
{
    return connectionCount_.load();
}

std::string Server::lastError() const
{
    return lastError_;
}

void Server::setLastError(const std::string& text)
{
    lastError_ = text;
}

// ============================================================
//  event loop helpers
// ============================================================

bool Server::wantWrite(const Conn& c) const
{
    if (c.handshaking || c.tlsWantWrite) return true;
    std::lock_guard<std::mutex> lock(c.outMutex);
    return !c.out.empty();
}

void Server::queueOutput(const std::shared_ptr<Conn>& c, const std::string& bytes)
{
    std::lock_guard<std::mutex> lock(c->outMutex);
    c->out += bytes;
}

void Server::closeConn(const std::shared_ptr<Conn>& c)
{
    if (!c || c->fd == kInvalidSocket) return;

    if (c->wsConn) {
        c->wsImpl->open.store(false);
        notifyWsClose(c, 1006, "");
    }
    if (c->ssl != nullptr) {
        tls::connShutdown(c->ssl);
        tls::connDestroy(c->ssl);
        c->ssl = nullptr;
    }
    shutdownSocket(c->fd);
    closeSocket(c->fd);
    c->fd = kInvalidSocket;
    if (loop_) loop_->conns.erase(c->id);
}

void Server::notifyWsClose(const std::shared_ptr<Conn>& c, int code, const std::string& reason)
{
    if (!c->wsConn || c->wsCloseNotified) return;
    c->wsCloseNotified = true;
    if (c->wsConn->onClose) {
        try {
            c->wsConn->onClose(code, reason);
        } catch (...) {
        }
    }
}

void Server::dispatchWsMessage(const std::shared_ptr<Conn>& c, const WebSocketMessage& msg)
{
    if (!c->wsConn || !c->wsConn->onMessage) return;
    try {
        c->wsConn->onMessage(msg);
    } catch (...) {
    }
}

// ============================================================
//  accept loop (poll event loop)
// ============================================================

void Server::acceptLoop()
{
    const socket_t listenFd = static_cast<socket_t>(listenFd_.load());

    std::vector<pollfd_t> pfds;
    std::vector<std::shared_ptr<Conn>> active;

    while (running_.load()) {
        pfds.clear();
        active.clear();

        pollfd_t lp{};
        lp.fd = listenFd;
        lp.events = kPollIn;
        lp.revents = 0;
        pfds.push_back(lp);

        for (auto& kv : loop_->conns) {
            const std::shared_ptr<Conn>& c = kv.second;
            if (c->fd == kInvalidSocket) continue;
            pollfd_t p{};
            p.fd = c->fd;
            short ev = kPollIn;
            if (wantWrite(*c)) ev |= kPollOut;
            p.events = ev;
            p.revents = 0;
            pfds.push_back(p);
            active.push_back(c);
        }

        const int ready = pollSockets(pfds.data(), static_cast<int>(pfds.size()), 50);
        if (ready < 0) {
            continue;   // EINTR / transient
        }

        if (ready > 0) {
            if (pfds[0].revents & kPollIn) acceptNew(static_cast<std::intptr_t>(listenFd));

            for (std::size_t i = 0; i < active.size(); ++i) {
                const short re = pfds[i + 1].revents;
                if (re == 0) continue;
                const std::shared_ptr<Conn>& c = active[i];
                if (re & (POLLERR | POLLNVAL)) {
                    closeConn(c);
                    continue;
                }
                if (re & kPollIn) onReadable(c);
                if (c->fd == kInvalidSocket) continue;
                if (re & kPollOut) onWritable(c);
                if (c->fd == kInvalidSocket) continue;
                if (re & POLLHUP) closeConn(c);
            }
        }

        // jo connections closing flag par hain aur out khali hai -> band
        for (const std::shared_ptr<Conn>& c : active) {
            if (c->fd == kInvalidSocket) continue;
            if (!c->closing.load() || c->inFlight.load()) continue;
            bool empty = false;
            {
                std::lock_guard<std::mutex> lock(c->outMutex);
                empty = c->out.empty();
            }
            if (empty) closeConn(c);
        }

        checkTimeouts();
    }
}

void Server::checkTimeouts()
{
    if (!loop_) return;
    const auto now = std::chrono::steady_clock::now();
    const auto limit = std::chrono::seconds(timeout_ > 0 ? timeout_ : 1);
    std::vector<std::shared_ptr<Conn>> dead;
    for (auto& kv : loop_->conns) {
        if (now - kv.second->lastActive > limit) dead.push_back(kv.second);
    }
    for (auto& c : dead) closeConn(c);
}

void Server::acceptNew(std::intptr_t listenFdValue)
{
    const socket_t listenFd = static_cast<socket_t>(listenFdValue);
    for (;;) {
        sockaddr_in clientAddress{};
#if defined(_WIN32)
        int clientLength = sizeof(clientAddress);
#else
        socklen_t clientLength = sizeof(clientAddress);
#endif
        socket_t client = ::accept(listenFd, reinterpret_cast<sockaddr*>(&clientAddress), &clientLength);
        if (client == kInvalidSocket) break;      // EAGAIN / no more pending

        connectionCount_.fetch_add(1);

        if (loop_->conns.size() >= maxConnections_) {
            closeSocket(client);
            continue;
        }

        setNonBlocking(client);
        int one = 1;
        ::setsockopt(client, IPPROTO_TCP, TCP_NODELAY,
                     reinterpret_cast<const char*>(&one), sizeof(one));

        auto c = std::make_shared<Conn>();
        c->fd = client;
        c->id = loop_->nextId++;
        c->lastActive = std::chrono::steady_clock::now();

        char text[INET_ADDRSTRLEN] = {0};
        if (::inet_ntop(AF_INET, &clientAddress.sin_addr, text, sizeof(text)) != nullptr) {
            c->remoteAddress = text;
            c->remotePort = ntohs(clientAddress.sin_port);
        }

        if (tls_ && tls_->ctx != nullptr) {
            c->tls = true;
            c->ssl = tls::connCreate(tls_->ctx, static_cast<std::intptr_t>(client));
            if (c->ssl == nullptr) {
                closeSocket(client);
                continue;
            }
            c->handshaking = true;
        }

        loop_->conns[c->id] = c;
    }
}

void Server::onReadable(const std::shared_ptr<Conn>& c)
{
    if (c->fd == kInvalidSocket) return;

    if (c->handshaking) {
        const int r = tls::connAccept(c->ssl);
        if (r == 1) {
            c->handshaking = false;
            c->tlsWantWrite = false;
        } else if (r == 0 || r == -3) {
            closeConn(c);
            return;
        } else {
            c->tlsWantWrite = (r == -2);
            return;
        }
    }

    char buffer[16384];
    for (;;) {
        int n;
        if (c->tls) {
            n = tls::connRead(c->ssl, buffer, static_cast<int>(sizeof(buffer)));
            if (n == -1) {
                c->tlsWantWrite = false;
                break;
            }
            if (n == -2) {
                c->tlsWantWrite = true;
                break;
            }
            if (n == 0) {
                closeConn(c);
                return;
            }
            if (n < 0) {
                closeConn(c);
                return;
            }
        } else {
            n = static_cast<int>(::recv(c->fd, buffer, static_cast<int>(sizeof(buffer)), 0));
            if (n == 0) {
                closeConn(c);
                return;
            }
            if (n < 0) {
#if defined(_WIN32)
                if (::WSAGetLastError() == WSAEWOULDBLOCK) break;
#else
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) break;
#endif
                closeConn(c);
                return;
            }
        }

        c->lastActive = std::chrono::steady_clock::now();
        c->in.append(buffer, static_cast<std::size_t>(n));
        if (c->in.size() > maxBodySize_ + 65536) break;
    }

    processInput(c);
}

void Server::onWritable(const std::shared_ptr<Conn>& c)
{
    if (c->fd == kInvalidSocket) return;

    if (c->handshaking) {
        const int r = tls::connAccept(c->ssl);
        if (r == 1) {
            c->handshaking = false;
            c->tlsWantWrite = false;
        } else if (r == 0 || r == -3) {
            closeConn(c);
            return;
        } else {
            c->tlsWantWrite = (r == -2);
            return;
        }
    }

    std::string chunk;
    {
        std::lock_guard<std::mutex> lock(c->outMutex);
        if (c->out.empty()) {
            if (c->closing.load()) closeConn(c);
            return;
        }
        chunk.swap(c->out);
    }

    std::size_t sent = 0;
    while (sent < chunk.size()) {
        int n;
        if (c->tls) {
            n = tls::connWrite(c->ssl, chunk.data() + sent,
                               static_cast<int>(chunk.size() - sent));
            if (n == -1) {
                c->tlsWantWrite = false;
                break;
            }
            if (n == -2) {
                c->tlsWantWrite = true;
                break;
            }
            if (n <= 0) {
                closeConn(c);
                return;
            }
        } else {
#if defined(MSG_NOSIGNAL)
            const int flags = MSG_NOSIGNAL;
#else
            const int flags = 0;
#endif
            n = static_cast<int>(::send(c->fd, chunk.data() + sent,
                                        static_cast<int>(chunk.size() - sent), flags));
            if (n <= 0) {
#if defined(_WIN32)
                if (::WSAGetLastError() == WSAEWOULDBLOCK) break;
#else
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) break;
#endif
                closeConn(c);
                return;
            }
        }
        sent += static_cast<std::size_t>(n);
        c->lastActive = std::chrono::steady_clock::now();
    }

    if (sent < chunk.size()) {
        std::lock_guard<std::mutex> lock(c->outMutex);
        c->out.insert(0, chunk.substr(sent));
    }
}

// ============================================================
//  request processing
// ============================================================

void Server::processInput(const std::shared_ptr<Conn>& c)
{
    if (c->websocket) {
        c->wsBuffer.append(c->in);
        c->in.clear();
        processWebSocketFrames(c);
        return;
    }

    if (c->inFlight.load()) return;

    if (!c->headersDone) {
        std::size_t pos = c->in.find("\r\n\r\n");
        std::size_t sepLen = 4;
        if (pos == std::string::npos) {
            pos = c->in.find("\n\n");
            sepLen = 2;
        }
        if (pos == std::string::npos) {
            if (c->in.size() > maxBodySize_ + 65536) closeConn(c);
            return;
        }
        c->headersDone = true;
        c->headerEnd = pos + sepLen;
        c->contentLength = findContentLength(c->in.substr(0, pos));
    }

    if (c->contentLength > maxBodySize_) {
        Http::Response tooBig = Http::Response::error(413, "Payload Too Large");
        tooBig.setHeader("Connection", "close");
        tooBig.setHeader("Content-Length", std::to_string(tooBig.bodySize()));
        if (!serverHeader_.empty()) tooBig.setHeader("Server", serverHeader_);
        queueOutput(c, tooBig.toRaw());
        c->closing.store(true);
        c->headersDone = false;
        return;
    }

    if (c->in.size() < c->headerEnd + c->contentLength) return;

    const std::size_t total = c->headerEnd + c->contentLength;
    std::string raw = c->in.substr(0, total);
    c->in.erase(0, total);
    c->headersDone = false;
    c->headerEnd = 0;
    c->contentLength = 0;

    handleRequest(c, raw);
}

void Server::handleRequest(const std::shared_ptr<Conn>& c, const std::string& raw)
{
    Http::Request request;
    if (!Http::Request::tryParse(raw, request)) {
        Http::Response bad = Http::Response::badRequest("Bad HTTP request");
        bad.setHeader("Connection", "close");
        bad.setHeader("Content-Length", std::to_string(bad.bodySize()));
        if (!serverHeader_.empty()) bad.setHeader("Server", serverHeader_);
        queueOutput(c, bad.toRaw());
        c->closing.store(true);
        return;
    }

    request.setRemoteAddress(c->remoteAddress);
    request.setRemotePort(c->remotePort);

    requestCount_.fetch_add(1);

    if (WebSocket::isUpgradeRequest(request)) {
        WebSocketHandler* handler = findWsHandler(request.path());
        if (handler != nullptr) {
            handleUpgrade(c, request, *handler);
            return;
        }
    }

    c->inFlight.store(true);
    loop_->pool->submit([this, c, request]() {
        Http::Response response = process(request);
        if (request.isHead()) response.clearBody();
        response.setHeader("Content-Length", std::to_string(response.bodySize()));
        response.setHeader("Connection", "close");
        if (!serverHeader_.empty()) response.setHeader("Server", serverHeader_);
        queueOutput(c, response.toRaw());
        c->closing.store(true);
        c->inFlight.store(false);
    });
}

// ============================================================
//  WebSocket upgrade + frames
// ============================================================

void Server::handleUpgrade(const std::shared_ptr<Conn>& c, const Http::Request& request,
                           const WebSocketHandler& handler)
{
    const std::string key = request.header("Sec-WebSocket-Key");
    const std::string accept = WebSocket::acceptKey(key);

    std::string response;
    response += "HTTP/1.1 101 Switching Protocols\r\n";
    response += "Upgrade: websocket\r\n";
    response += "Connection: Upgrade\r\n";
    response += "Sec-WebSocket-Accept: " + accept + "\r\n";
    if (!serverHeader_.empty()) response += "Server: " + serverHeader_ + "\r\n";
    response += "\r\n";
    queueOutput(c, response);

    auto impl = std::make_shared<WebSocketConnection::Impl>();
    impl->id = c->id;
    impl->path = request.path();
    impl->request = request;
    impl->writer = [c](const std::string& bytes) -> bool {
        if (c->fd == kInvalidSocket) return false;
        std::lock_guard<std::mutex> lock(c->outMutex);
        if (c->closing.load()) return false;
        c->out += bytes;
        return true;
    };
    impl->closer = [c]() { c->closing.store(true); };

    std::shared_ptr<WebSocketConnection> wsConn(new WebSocketConnection(impl));
    c->wsImpl = impl;
    c->wsConn = wsConn;
    c->websocket = true;

    // handler thread pool me chalao; jab tak ready na ho frames process nahi honge
    c->inFlight.store(true);
    loop_->pool->submit([impl, wsConn, handler, request]() {
        try {
            handler(*wsConn, request);
        } catch (...) {
        }
        impl->ready.store(true);
    });
}

void Server::processWebSocketFrames(const std::shared_ptr<Conn>& c)
{
    if (!c->wsImpl || !c->wsImpl->ready.load()) return;

    for (;;) {
        WebSocketFrame frame;
        std::size_t consumed = 0;
        if (!WebSocket::parseFrame(c->wsBuffer, frame, consumed)) break;
        c->wsBuffer.erase(0, consumed);
        c->lastActive = std::chrono::steady_clock::now();

        switch (frame.opcode) {
            case WebSocketOpcode::Ping:
                c->wsConn->sendPong(frame.payload);
                break;
            case WebSocketOpcode::Pong:
                break;
            case WebSocketOpcode::Close: {
                int code = 1005;
                std::string reason;
                if (frame.payload.size() >= 2) {
                    code = (static_cast<int>(static_cast<unsigned char>(frame.payload[0])) << 8)
                         | static_cast<int>(static_cast<unsigned char>(frame.payload[1]));
                    reason = frame.payload.substr(2);
                }
                if (c->wsImpl->open.load()) c->wsConn->close(code, "");
                notifyWsClose(c, code, reason);
                c->closing.store(true);
                return;
            }
            case WebSocketOpcode::Text:
            case WebSocketOpcode::Binary:
            case WebSocketOpcode::Continuation: {
                if (frame.opcode != WebSocketOpcode::Continuation) {
                    if (frame.fin) {
                        WebSocketMessage msg;
                        msg.opcode = frame.opcode;
                        msg.data = frame.payload;
                        dispatchWsMessage(c, msg);
                    } else {
                        c->wsImpl->fragmented = true;
                        c->wsImpl->fragmentOpcode = frame.opcode;
                        c->wsImpl->fragmentData = frame.payload;
                    }
                } else if (c->wsImpl->fragmented) {
                    c->wsImpl->fragmentData += frame.payload;
                    if (frame.fin) {
                        WebSocketMessage msg;
                        msg.opcode = c->wsImpl->fragmentOpcode;
                        msg.data = c->wsImpl->fragmentData;
                        c->wsImpl->fragmented = false;
                        c->wsImpl->fragmentData.clear();
                        dispatchWsMessage(c, msg);
                    }
                }
                break;
            }
            default:
                break;
        }
        if (c->closing.load()) break;
    }
}

// ============================================================
//  process (bina socket)
// ============================================================

Http::Response Server::process(Http::Request& request) const
{
    Http::Response response;
    if (router_ != nullptr) {
        router_->handle(request, response);
        return response;
    }
    if (handler_) {
        handler_(request, response);
        return response;
    }
    return Http::Response::notFound("No router or handler set");
}

Http::Response Server::process(const Http::Request& request) const
{
    Http::Request copy = request;
    return process(copy);
}

} // namespace nova
