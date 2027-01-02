// ============================================================
//  nova::Server — implementation
//  poll()-based event loop + worker thread pool + optional TLS + WebSocket
// ============================================================

#include <nova/Http/Server.hpp>

#include <csignal>
#include <nova/Http/Stream.hpp>

#include <nova/Config.hpp>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <climits>
#include <deque>
#include <map>
#include <mutex>
#include <string>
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

#include <nova/Http/Http2.hpp>

namespace nova {

namespace {

// "8388608" jaisi env value -> size_t; galat / khaali ho to fallback.
std::size_t envSize(const char* name, std::size_t fallback)
{
    const std::string raw = Config::env(name);
    if (raw.empty()) return fallback;
    try {
        std::size_t used = 0;
        const unsigned long long value = std::stoull(raw, &used);
        if (used == 0) return fallback;
        return static_cast<std::size_t>(value);
    } catch (...) {
        return fallback;
    }
}

// khaali env value ko "set nahi hai" maano
std::string envText(const char* name, const std::string& fallback)
{
    const std::string raw = Config::env(name);
    return raw.empty() ? fallback : raw;
}

// "1" / "true" / koi bhi non-empty value (0/false chhod kar)
bool envFlag(const char* name)
{
    const std::string raw = Config::env(name);
    if (raw.empty()) return false;
    return raw != "0" && raw != "false" && raw != "False" && raw != "FALSE" && raw != "no" && raw != "off";
}

// HTTPS pehle se upar kisi proxy/platform ne sambhala hua hai?
// Render (RENDER / RENDER_EXTERNAL_URL), Railway (RAILWAY_PUBLIC_DOMAIN),
// ya khud NOVA_BEHIND_PROXY=1 set karke batao.
bool behindHttpsProxy()
{
    return envFlag("NOVA_BEHIND_PROXY") || envFlag("RENDER") || envFlag("RENDER_EXTERNAL_URL") ||
           envFlag("RAILWAY_PUBLIC_DOMAIN");
}

// RFC 6455: WebSocket text frames (aur close reason) valid UTF-8 hone chahiye
bool isValidUtf8(const std::string& s)
{
    std::size_t i = 0;
    const std::size_t n = s.size();
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { ++i; continue; }
        std::size_t need = 0;
        unsigned int cp = 0;
        if ((c & 0xE0) == 0xC0) { need = 1; cp = c & 0x1Fu; }
        else if ((c & 0xF0) == 0xE0) { need = 2; cp = c & 0x0Fu; }
        else if ((c & 0xF8) == 0xF0) { need = 3; cp = c & 0x07u; }
        else return false;
        if (i + need >= n) return false;
        for (std::size_t k = 1; k <= need; ++k) {
            const unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3Fu);
        }
        // overlong / surrogate / out of range
        if (need == 1 && cp < 0x80) return false;
        if (need == 2 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) return false;
        if (need == 3 && (cp < 0x10000 || cp > 0x10FFFF)) return false;
        i += need + 1;
    }
    return true;
}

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

// size_t overflow ke bina jodna (maxBodySize_ = SIZE_MAX "no limit" ke roop me
// set hone par + 65536 / + 14 wrap ho jata tha aur limit 65535/13 ban jati thi)
std::size_t saturatingAdd(std::size_t a, std::size_t b)
{
    const std::size_t maxVal = static_cast<std::size_t>(-1);
    return (a > maxVal - b) ? maxVal : a + b;
}

// Ek request ke header block ki max size (64 KB). Isse bada -> 431.
const std::size_t kMaxHeaderBytes = 64u * 1024u;

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// Header block (request line ke baad) se Content-Length nikalo — RFC 7230 ke hisaab se:
//   - sirf asli "Content-Length" header line ginti me aati hai (kisi header value ke andar
//     likha "content-length:" ignore hota hai — pehle wala search smuggling karwata tha)
//   - do alag-alag Content-Length -> reject (request smuggling)
//   - value sirf digits, aur overflow se bachao
//   - Transfer-Encoding (chunked) hum support nahi karte -> reject
struct HeadInfo {
    bool ok = true;
    bool hasTransferEncoding = false;
    bool expectContinue = false;      // "Expect: 100-continue" mila
    std::size_t contentLength = 0;
};

HeadInfo parseHeadInfo(const std::string& head)
{
    HeadInfo info;
    bool seenLength = false;

    std::size_t pos = head.find('\n');                 // request line chhod do
    if (pos == std::string::npos) return info;
    ++pos;

    while (pos < head.size()) {
        std::size_t eol = head.find('\n', pos);
        std::string line = (eol == std::string::npos) ? head.substr(pos) : head.substr(pos, eol - pos);
        pos = (eol == std::string::npos) ? head.size() : eol + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) break;

        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) { info.ok = false; return info; }
        std::string name = lowerCopy(line.substr(0, colon));
        // header name me whitespace allowed nahi — trim se pehle hi check karo
        // (pehle trailing space hata di jati thi -> "Content-Length : 5" pass ho jata tha)
        for (char c : name) {
            if (c == ' ' || c == '\t') { info.ok = false; return info; }
        }
        std::string value = line.substr(colon + 1);
        const std::size_t first = value.find_first_not_of(" \t");
        value = (first == std::string::npos) ? std::string() : value.substr(first);
        const std::size_t last = value.find_last_not_of(" \t");
        if (last != std::string::npos) value = value.substr(0, last + 1);

        if (name == "content-length") {
            if (value.empty()) { info.ok = false; return info; }
            std::size_t parsed = 0;
            for (char c : value) {
                if (c < '0' || c > '9') { info.ok = false; return info; }
                if (parsed > (static_cast<std::size_t>(-1) - 9) / 10) { info.ok = false; return info; }
                parsed = parsed * 10 + static_cast<std::size_t>(c - '0');
            }
            if (seenLength && parsed != info.contentLength) { info.ok = false; return info; }
            seenLength = true;
            info.contentLength = parsed;
        } else if (name == "transfer-encoding") {
            info.hasTransferEncoding = true;
        } else if (name == "expect") {
            // RFC 7231 §5.1.1: sirf "100-continue" hi handle karte hain
            std::string low = lowerCopy(value);
            if (low == "100-continue") info.expectContinue = true;
        }
    }
    return info;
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
    bool continueSent = false;       // is request ke liye 100 Continue bhej diya

    std::atomic<bool> inFlight{false};
    std::atomic<bool> closing{false};
    bool websocket = false;
    std::string wsBuffer;
    std::shared_ptr<WebSocketConnection::Impl> wsImpl;
    std::shared_ptr<WebSocketConnection> wsConn;
    bool wsCloseNotified = false;
    bool wsPingSent = false;          // idle par ek ping bheja ja chuka hai

    tls::Conn* ssl = nullptr;
    bool tls = false;
    bool handshaking = false;
    bool tlsWantWrite = false;
    // TLS write: SSL_write retry rule ke liye pending buffer wahi rehta hai
    std::string tlsOut;
    std::size_t tlsOutSent = 0;
    bool tlsWantRead = false;

    std::chrono::steady_clock::time_point lastActive;
    // aakhri baar socket par kuch likha kab gaya (write progress ka timestamp)
    std::chrono::steady_clock::time_point lastWrite;
    std::string remoteAddress;
    int remotePort = 0;

    // peer ne write side band kar diya (half-close) — is connection par aur
    // padhna nahi hai; poll() me POLLIN interest hat jata hai.
    // atomic isliye ki worker thread bhi ise padhta hai (keep-alive decision).
    std::atomic<bool> readEof{false};

    // ---- HTTP/1.1 keep-alive ----
    std::atomic<std::size_t> served{0};   // is connection par kitne response ja chuke
    std::atomic<bool> keptAlive{false};   // aakhri response ke baad socket khula rakha gaya?

    // ---- HTTP/2 (h2c prior-knowledge) ----
    // Pehle bytes "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n" the? Tab ye connection
    // HTTP/2 hai; warna purana HTTP/1.1 path hi chalta hai.
    bool h2Checked = false;
    bool h2 = false;
    std::shared_ptr<Http::Http2::ServerSession> h2Session;
};

struct Server::Loop {
    std::map<std::uint64_t, std::shared_ptr<Conn>> conns;
    std::unique_ptr<ThreadPool> pool;
    std::uint64_t nextId = 1;
};

// ============================================================
//  construction
// ============================================================

Server::Server() { applyEnvDefaults(); }

Server::Server(Router& router) : router_(&router) { applyEnvDefaults(); }

// .env se aane wale defaults. Env set na ho to upar wale code defaults hi rehte hain.
// (Config::loadEnv(".env") pehle call karna hoga, tab hi env milta hai.)
void Server::applyEnvDefaults()
{
    host_ = envText("NOVA_HOST", host_);
    port_ = Config::envInt("NOVA_PORT", Config::envInt("PORT", port_));   // NOVA_PORT -> PORT (Render) -> 8080
    backlog_ = Config::envInt("NOVA_BACKLOG", backlog_);
    timeout_ = Config::envInt("NOVA_TIMEOUT", timeout_);
    maxBodySize_ = envSize("NOVA_MAX_BODY", maxBodySize_);
    threads_ = envSize("NOVA_THREADS", threads_);

    const std::size_t connections = envSize("NOVA_MAX_CONNECTIONS", maxConnections_);
    if (connections > 0) maxConnections_ = connections;

    serverHeader_ = envText("NOVA_SERVER_HEADER", serverHeader_);

    certFile_ = envText("NOVA_TLS_CERT", certFile_);
    keyFile_ = envText("NOVA_TLS_KEY", keyFile_);

    // NOVA_TLS_MODE:
    //   auto (default) -> certificate ho to HTTPS; Render/Railway jaise HTTPS proxy
    //                     ke peeche ho to TLS off (wahan HTTPS pehle se hai)
    //   on             -> HTTPS hi (certificate nahi to start() fail)
    //   off            -> TLS band, plain HTTP
    const std::string tlsMode = envText("NOVA_TLS_MODE", "auto");
    if (tlsMode == "off") {
        certFile_.clear();
        keyFile_.clear();
        tlsRequired_ = false;
    } else if (tlsMode == "on") {
        tlsRequired_ = true;
    } else if (behindHttpsProxy()) {
        certFile_.clear();
        keyFile_.clear();
        tlsRequired_ = false;
    }
}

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
    // CR / LF / NUL wale naam se header injection hota tha (101 handshake me raw jata hai)
    std::string clean;
    clean.reserve(name.size());
    for (char ch : name) {
        if (ch == '\r' || ch == '\n' || ch == '\0') continue;
        clean += ch;
    }
    serverHeader_ = clean;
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
    // 1-2 core wale box par bhi kam se kam 4 worker threads rehte hain
    // (NOVA_THREADS=0 / setThreads(0) ka matlab "auto" hai, "CPU cores" nahi).
    // Isliye NOVA_THREADS=0 ko CPU count mat samjho — behaviour jaan-boojh kar aisa hai.
    if (n < 4) n = 4;
    if (n > 64) n = 64;
    return n;
}

std::size_t Server::maxConnections() const
{
    return maxConnections_;
}

// ============================================================
//  HTTP/1.1 keep-alive (persistent connections)
// ============================================================

Server& Server::setKeepAlive(bool enabled)
{
    keepAlive_ = enabled;
    return *this;
}

Server& Server::setKeepAliveMaxRequests(std::size_t count)
{
    keepAliveMaxRequests_ = count;      // 0 = unlimited
    return *this;
}

Server& Server::setKeepAliveTimeout(int seconds)
{
    keepAliveTimeout_ = seconds < 0 ? 0 : seconds;   // 0 = timeout_ wala idle timeout
    return *this;
}

bool Server::keepAlive() const
{
    return keepAlive_;
}

std::size_t Server::keepAliveMaxRequests() const
{
    return keepAliveMaxRequests_;
}

int Server::keepAliveTimeout() const
{
    return keepAliveTimeout_;
}

std::size_t Server::activeConnections() const
{
    // loop_->conns sirf event-loop thread chhodta hai, isliye atomic counter se padho
    return activeConnections_.load();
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

#if !defined(_WIN32)
    // band socket par likhne se process mare nahi (SIGPIPE) — server ka kaam hai ise ignore karna
    std::signal(SIGPIPE, SIG_IGN);
#endif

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
    if (tlsRequired_ && (certFile_.empty() || keyFile_.empty())) {
        setLastError("NOVA_TLS_MODE=on lekin NOVA_TLS_CERT / NOVA_TLS_KEY nahi diye");
        return false;
    }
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
        for (auto& c : all) {
            if (c->h2 && c->h2Session) {
                // HTTP/2 connection ko GOAWAY bhejo (best effort, phir band)
                c->h2Session->shutdown();
                std::lock_guard<std::mutex> lock(c->outMutex);
                if (c->fd != kInvalidSocket && !c->out.empty()) {
                    ::send(c->fd, c->out.data(), static_cast<int>(c->out.size()), 0);
                    c->out.clear();
                }
            }
            closeConn(c);
        }
        loop_->conns.clear();
    }
    loop_.reset();

    running_.store(false);
    // exchange: stop() ko ab is descriptor par shutdown karne ka mauka nahi
    // (close ke baad wahi fd number kisi aur socket ko mil sakta hai)
    listenFd_.exchange(-1);
    closeSocket(fd);

#if defined(_WIN32)
    WSACleanup();
#endif
    return true;
}

bool Server::startAsync()
{
    if (running_.load()) return false;
    // do threads ek saath startAsync() bulaye to dusra join me hang ho jata tha
    bool expected = false;
    if (!starting_.compare_exchange_strong(expected, true)) return false;
    // stop() ke baad bina wait() ke dobara start: purana loop thread abhi
    // khatam ho raha ho sakta hai -> pehle join karo (warna thread_ assignment
    // joinable thread par std::terminate karta hai aur loop_ par race hoti hai)
    if (thread_.joinable()) thread_.join();
    boundPort_.store(0);                 // pichhle run ka port galti se na mile
    thread_ = std::thread([this] { start(); });
    struct StartGuard {
        std::atomic<bool>& flag;
        ~StartGuard() { flag.store(false); }
    } startGuard{starting_};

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
    // exchange se ek hi caller ko descriptor milta hai -> double shutdown nahi
    const std::intptr_t fd = listenFd_.exchange(-1);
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
    std::lock_guard<std::mutex> lock(errorMutex_);
    return lastError_;
}

void Server::setLastError(const std::string& text)
{
    std::lock_guard<std::mutex> lock(errorMutex_);
    lastError_ = text;
}

// ============================================================
//  event loop helpers
// ============================================================

bool Server::wantWrite(const Conn& c) const
{
    // handshaking me sirf tab POLLOUT maango jab OpenSSL ne WANT_WRITE kaha ho,
    // warna poll har baar turant return karta rahega (100% CPU busy loop).
    if (c.tlsWantWrite) return true;
    if (c.handshaking) return false;
    // SSL_write ne WANT_READ kaha hai -> readable hone ka wait, POLLOUT nahi
    if (c.tlsWantRead) return false;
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
    // fd ko outMutex ke andar band karo: WebSocket writer lambda kisi bhi thread
    // se isi lock ke andar fd padhta hai -> data race nahi
    {
        std::lock_guard<std::mutex> lock(c->outMutex);
        if (c->ssl != nullptr) {
            tls::connShutdown(c->ssl);
            tls::connDestroy(c->ssl);
            c->ssl = nullptr;
        }
        shutdownSocket(c->fd);
        closeSocket(c->fd);
        c->fd = kInvalidSocket;
    }
    if (loop_) {
        if (loop_->conns.erase(c->id) > 0) activeConnections_.fetch_sub(1);
    }
}

// Ek chhota error response bhejo aur connection band karne ko mark karo
void Server::rejectRequest(const std::shared_ptr<Conn>& c, int status, const std::string& message)
{
    Http::Response res = Http::Response::error(status, message);
    res.setHeader("Connection", "close");
    res.setHeader("Content-Length", std::to_string(res.bodySize()));
    if (!serverHeader_.empty()) res.setHeader("Server", serverHeader_);
    res.setDateNow();                        // RFC 7231 §7.1.1.2: har response me Date
    queueOutput(c, res.toRaw());
    c->closing.store(true);
    c->in.clear();
    c->headersDone = false;
    c->headerEnd = 0;
    c->contentLength = 0;
    c->continueSent = false;
}

void Server::notifyWsClose(const std::shared_ptr<Conn>& c, int code, const std::string& reason)
{
    if (!c->wsConn || c->wsCloseNotified) return;
    c->wsCloseNotified = true;
    const auto fn = c->wsConn->closeCallback();   // mutex ke andar copy
    if (fn) {
        try {
            fn(code, reason);
        } catch (...) {
        }
    }
}

void Server::dispatchWsMessage(const std::shared_ptr<Conn>& c, const WebSocketMessage& msg)
{
    if (!c->wsConn) return;
    const auto fn = c->wsConn->messageCallback();   // mutex ke andar copy
    if (!fn) return;
    try {
        fn(msg);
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
            short ev = c->readEof ? 0 : kPollIn;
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
                if (re & POLLHUP) {
                    // POLLHUP = peer ne apni write side band kar di (FIN).
                    // Windows par graceful half-close par bhi POLLHUP aata hai
                    // (Linux par nahi), isliye turant band mat karo: response
                    // worker me ban raha ho ya out me pada ho to pehle bhejne
                    // do — closing sweep uske baad connection band karegi.
                    c->readEof = true;
                    // inFlight ho to closing abhi MAT lagao: queueOutput closing
                    // dekh kar response drop kar deta hai (client ko khali
                    // response milta tha). Response queue hone ke baad worker
                    // khud closing set karta hai.
                    if (!c->inFlight.load()) {
                        if (!c->closing.load()) c->closing.store(true);
                        // out me kuch pada ho to bhejne ki koshish karo — warna
                        // dead peer wala connection hamesha conns me pada rehta tha
                        // (Windows par POLLHUP ke saath POLLWRNORM aata hi nahi,
                        // isliye onWritable kabhi call nahi hota tha).
                        if (wantWrite(*c) && c->fd != kInvalidSocket) onWritable(c);
                        if (c->fd != kInvalidSocket && !wantWrite(*c)) closeConn(c);
                    }
                }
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

        // keep-alive: response ja chuka hai aur usi socket par agla request buffer me
        // pada hai (pipelined). Worker ne inFlight abhi-abhi clear kiya ho sakta hai,
        // isliye ye sweep har loop iteration (50ms) chalti hai — poll() ka 50ms wala
        // timeout hi iska fallback wakeup hai.
        for (const std::shared_ptr<Conn>& c : active) {
            maybeProcessPendingInput(c);
        }

        // WebSocket: handler ready hone se pehle buffer me aaye frames ab process karo
        for (const std::shared_ptr<Conn>& c : active) {
            if (c->fd == kInvalidSocket) continue;
            if (c->websocket && c->wsImpl && c->wsImpl->ready.load() && !c->wsBuffer.empty()) {
                processWebSocketFrames(c);
            }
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
        const std::shared_ptr<Conn>& c = kv.second;
        if (c->websocket) {
            // WebSocket: idle par ping bhejo; ek aur timeout tak kuch na aaye to band.
            // (pehle WS connections kabhi time out nahi hote the -> dead sockets padhe rehte the)
            if (now - c->lastActive <= limit) {
                c->wsPingSent = false;      // koi activity aayi (frame/pong)
                continue;
            }
            if (now - c->lastActive > limit * 2) {
                dead.push_back(c);
                continue;
            }
            if (!c->wsPingSent) {
                c->wsPingSent = true;
                if (c->wsConn && c->wsImpl && c->wsImpl->open.load() && c->wsImpl->ready.load()) {
                    c->wsConn->sendPing();
                }
            }
            continue;
        }
        // request in flight hai (handler chal raha hai) -> response abhi aayega,
        // usko idle maan kar connection band nahi karna
        if (c->inFlight.load()) continue;
        // response out me pada hai (bhejna baaki hai) -> band karna response kho dega,
        // par isko hamesha ke liye rakhna bhi galat hai: client jo padhna hi band kar
        // de wo slot pin kar deta tha (maxConnections_ ke baad naye socket reject hote the).
        // Isliye write-idle deadline: itni der me ek bhi byte na gaya to connection band.
        const auto writeLimit = limit * 4;
        bool hasPending = false;
        {
            std::lock_guard<std::mutex> lock(c->outMutex);
            hasPending = !c->out.empty();
        }
        if (hasPending || c->closing.load()) {
            // closing path ise khud band karta hai, par adhure pending write ka bhi
            // bounded lifetime hai
            if (now - c->lastWrite > writeLimit) dead.push_back(c);
            continue;
        }
        // keep-alive: response ja chuka hai to idle deadline keepAliveTimeout_ hai
        // (default 5s), warna client hamesha ke liye khaali socket pakad kar baitha
        // rehta tha aur worker slots bharte rehte the.
        auto idleLimit = limit;
        if (c->keptAlive.load() && keepAliveTimeout_ > 0) {
            const auto kaLimit = std::chrono::seconds(keepAliveTimeout_);
            if (kaLimit < idleLimit) idleLimit = kaLimit;
        }
        if (now - c->lastActive > idleLimit) dead.push_back(c);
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
        c->lastWrite = c->lastActive;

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
        activeConnections_.fetch_add(1);
    }
}

void Server::onReadable(const std::shared_ptr<Conn>& c)
{
    if (c->fd == kInvalidSocket) return;
    if (c->readEof) return;      // peer ne half-close kar diya, ab aur padhna nahi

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
    bool peerEof = false;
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
                // peer ne TLS close_notify bheja — pehle buffer me pada request
                // process karo, phir band karo
                peerEof = true;
                break;
            }
            if (n < 0) {
                closeConn(c);
                return;
            }
        } else {
            n = static_cast<int>(::recv(c->fd, buffer, static_cast<int>(sizeof(buffer)), 0));
            if (n == 0) {
                // peer ne write side band kar diya (half-close, jaise
                // `nc -N`). Pehle jo request buffer me aa chuki hai use
                // process karo, warna response bina jawab hi chala jata.
                peerEof = true;
                break;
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
        if (c->in.size() > saturatingAdd(maxBodySize_, 65536)) break;
    }

    // peer ne write side band kar diya (EOF): flag parse se PEHLE lagao, warna
    // worker thread keep-alive decide karte waqt ise dekh hi nahi pata (race) aur
    // half-closed socket par bhi "Connection: keep-alive" chala jata.
    if (peerEof) c->readEof = true;

    processInput(c);

    if (peerEof && c->fd != kInvalidSocket) {
        // Aage kuch padhna nahi hai (warna poll() baar-baar EOF par jagata rehta).
        // closing flag sirf ab lagao — response out me pada ho ya worker me
        // ban raha ho to loop use bhejne ke baad connection band karega.
        // inFlight (handler chal raha hai) ho to closing abhi nahi: queueOutput
        // closing par response drop karta hai -> client ko khali response milta.
        // Worker response queue karke khud closing set karta hai.
        if (!c->inFlight.load()) c->closing.store(true);
    }

    // SSL_write ne WANT_READ kaha tha -> ab socket readable hai, write retry karo
    if (c->tlsWantRead && c->fd != kInvalidSocket) {
        c->tlsWantRead = false;
        onWritable(c);
    }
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

    // ---------- TLS path ----------
    // OpenSSL rule: SSL_write WANT_WRITE/WANT_READ ke baad retry usi buffer
    // aur usi length ke saath hona chahiye. Isliye TLS ka pending data ek
    // alag persistent buffer (tlsOut) me rakha jata hai, c->out me nahi.
    if (c->tls) {
        bool closeNow = false;
        bool wantRead = false;
        if (c->tlsOut.empty()) {
            std::lock_guard<std::mutex> lock(c->outMutex);
            if (c->out.empty()) {
                if (c->closing.load()) closeNow = true;
                // TLS read ne WANT_WRITE kaha tha -> ab phir se read try karo
                else if (c->tlsWantWrite) {
                    c->tlsWantWrite = false;
                    wantRead = true;
                }
            } else {
                c->tlsOut.swap(c->out);
                c->tlsOutSent = 0;
            }
        }
        // outMutex chhod kar hi aage badho (onReadable -> queueOutput outMutex
        // dobara lock karta hai -> deadlock)
        if (closeNow) { closeConn(c); return; }
        if (wantRead) { onReadable(c); return; }
        if (c->tlsOut.empty()) return;

        while (c->tlsOutSent < c->tlsOut.size()) {
            // size_t -> int narrowing: 2 GiB se bada pending buffer negative length
            // bana deta tha -> SSL_write fail -> connection band. Per call clamp karo.
            const std::size_t tlsRemaining = c->tlsOut.size() - c->tlsOutSent;
            const int tlsLen = static_cast<int>(std::min<std::size_t>(tlsRemaining, INT_MAX));
            const int n = tls::connWrite(c->ssl, c->tlsOut.data() + c->tlsOutSent, tlsLen);
            if (n == -1) {
                // SSL_ERROR_WANT_READ: readable hone par wahi buffer retry hoga
                // (pehle POLLOUT armed rehta tha -> busy loop)
                c->tlsWantRead = true;
                return;
            }
            if (n == -2) {
                c->tlsWantWrite = true;
                return;
            }
            if (n <= 0) {
                closeConn(c);
                return;
            }
            c->tlsOutSent += static_cast<std::size_t>(n);
            c->lastActive = std::chrono::steady_clock::now();
            c->lastWrite = c->lastActive;
        }
        c->tlsOut.clear();
        c->tlsOutSent = 0;
        c->tlsWantRead = false;

        bool empty = false;
        {
            std::lock_guard<std::mutex> lock(c->outMutex);
            empty = c->out.empty();
        }
        if (empty && c->closing.load()) {
            closeConn(c);
            return;
        }
        // keep-alive: TLS par bhi response ke baad agla (pipelined) request process karo
        if (empty) maybeProcessPendingInput(c);
        return;
    }

    // ---------- plain TCP path ----------
    std::string chunk;
    bool closeNow = false;
    bool wantRead = false;
    {
        std::lock_guard<std::mutex> lock(c->outMutex);
        if (c->out.empty()) {
            if (c->closing.load()) closeNow = true;
            // TLS read ne WANT_WRITE kaha tha -> ab phir se read try karo
            else if (c->tlsWantWrite) {
                c->tlsWantWrite = false;
                wantRead = true;
            }
        } else {
            chunk.swap(c->out);
        }
    }
    // outMutex chhod kar hi aage badho: onReadable -> queueOutput dobara
    // outMutex lock karta hai (std::mutex recursive nahi hai -> deadlock)
    if (closeNow) { closeConn(c); return; }
    if (wantRead) { onReadable(c); return; }
    if (chunk.empty()) return;

    std::size_t sent = 0;
    while (sent < chunk.size()) {
        int n;
#if defined(MSG_NOSIGNAL)
        const int flags = MSG_NOSIGNAL;
#else
        const int flags = 0;
#endif
        // size_t -> int narrowing clamp (2 GiB se bada response)
        const std::size_t remaining = chunk.size() - sent;
        const int sendLen = static_cast<int>(std::min<std::size_t>(remaining, INT_MAX));
        n = static_cast<int>(::send(c->fd, chunk.data() + sent, sendLen, flags));
        if (n <= 0) {
#if defined(_WIN32)
            if (::WSAGetLastError() == WSAEWOULDBLOCK) break;
#else
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) break;
#endif
            closeConn(c);
            return;
        }
        sent += static_cast<std::size_t>(n);
        c->lastActive = std::chrono::steady_clock::now();
        c->lastWrite = c->lastActive;
    }

    if (sent < chunk.size()) {
        std::lock_guard<std::mutex> lock(c->outMutex);
        c->out.insert(0, chunk.substr(sent));
        return;
    }

    // poora response chala gaya aur connection close hona hai -> turant band karo
    // (warna next loop iteration tak fd khula rehta hai)
    bool empty = false;
    {
        std::lock_guard<std::mutex> lock(c->outMutex);
        empty = c->out.empty();
    }
    if (empty && c->closing.load()) {
        closeConn(c);
        return;
    }
    // keep-alive: response poora chala gaya, socket khula hai — agar isi read me
    // agla (pipelined) request bhi aa gaya tha to use turant process karo
    if (empty) maybeProcessPendingInput(c);
}

// ============================================================
//  request processing
// ============================================================

void Server::processInput(const std::shared_ptr<Conn>& c)
{
    // ---- HTTP/2 (h2c prior-knowledge) ----
    // Pehle 24 bytes preface hain to connection HTTP/2 hai. Jab tak itne
    // bytes na aayein wait karo; pehla byte hi mismatch ho to HTTP/1.1.
    if (!c->h2 && !c->h2Checked) {
        const std::string& pre = Http::Http2::preface();
        if (c->in.size() >= Http::Http2::kPrefaceSize && c->in.compare(0, Http::Http2::kPrefaceSize, pre) == 0) {
            c->h2Checked = true;
            c->h2 = true;
            std::weak_ptr<Conn> weak = c;
            auto emit = [this, weak](const std::string& bytes) {
                auto conn = weak.lock();
                if (!conn) return;
                queueOutput(conn, bytes);
            };
            auto handle = [this](Http::Request& req, Http::Response& res) {
                res = process(req);
            };
            c->h2Session = std::make_shared<Http::Http2::ServerSession>(emit, handle);
        } else if (c->in.size() < Http::Http2::kPrefaceSize &&
                   pre.compare(0, c->in.size(), c->in) == 0) {
            return;                       // preface ka hi shuru hai, aur aane do
        } else {
            c->h2Checked = true;          // HTTP/1.1
        }
    }

    if (c->h2) {
        if (c->h2Session && !c->in.empty()) {
            std::string bytes;
            bytes.swap(c->in);
            // feed() isi event-loop thread se chalta hai (acceptLoop -> onReadable ->
            // processInput), aur thread ka entry point hai — yahan se nikli koi bhi
            // exception std::terminate karti hai. Isliye yahin dabao aur connection
            // band kar do, poora server zinda rahe.
            try {
                c->h2Session->feed(bytes);
            } catch (const std::exception&) {
                c->closing.store(true);
            } catch (...) {
                c->closing.store(true);
            }
            if (c->h2Session->failed() || c->h2Session->goawaySent()) c->closing.store(true);
        }
        return;
    }

    if (c->websocket) {
        c->wsBuffer.append(c->in);
        c->in.clear();
        processWebSocketFrames(c);
        return;
    }

    if (c->closing.load()) return;
    if (c->inFlight.load()) return;

    if (!c->headersDone) {
        // dono terminators dhoondo aur JO PEHLE aaye use lo
        // (pehle \r\n\r\n ko kahin bhi pehle prefer karte the -> LF headers + CRLF body me
        //  headerEnd body ke andar chala jata tha)
        std::size_t pos = c->in.find("\r\n\r\n");
        std::size_t sepLen = 4;
        const std::size_t posLf = c->in.find("\n\n");
        if (posLf != std::string::npos && (pos == std::string::npos || posLf < pos)) {
            pos = posLf;
            sepLen = 2;
        }
        if (pos == std::string::npos) {
            // header block itna bada nahi hona chahiye (64 KB) -> 431
            if (c->in.size() > kMaxHeaderBytes) {
                rejectRequest(c, 431, "Request Header Fields Too Large");
                return;
            }
            return;
        }
        // terminator mil bhi gaya ho to bhi header block ki limit lagu hai
        // (warna 200 KB header block bhi 200 OK le jata hai)
        if (pos > kMaxHeaderBytes) {
            rejectRequest(c, 431, "Request Header Fields Too Large");
            return;
        }
        const HeadInfo head = parseHeadInfo(c->in.substr(0, pos));
        if (!head.ok) {
            rejectRequest(c, 400, "Bad Request");
            return;
        }
        if (head.hasTransferEncoding) {
            // chunked body support nahi hai — aise request ko aage na badhao (smuggling)
            rejectRequest(c, 501, "Transfer-Encoding not supported");
            return;
        }
        c->headersDone = true;
        c->headerEnd = pos + sepLen;
        c->contentLength = head.contentLength;
        c->continueSent = false;
        if (head.expectContinue) {
            // RFC 7231 §5.1.1: client body tabhi bhejta hai jab 100 Continue ya
            // final status mile — warna exchange deadlock ho jata hai
            if (head.contentLength > maxBodySize_) {
                rejectRequest(c, 413, "Payload Too Large");
                return;
            }
            if (head.contentLength > 0) {
                queueOutput(c, "HTTP/1.1 100 Continue\r\n\r\n");
                c->continueSent = true;
            }
        }
    }

    if (c->contentLength > maxBodySize_) {
        rejectRequest(c, 413, "Payload Too Large");
        return;
    }

    // overflow-safe: headerEnd + contentLength size_t wrap kar sakta hai
    if (c->headerEnd > c->in.size()) return;
    if (c->contentLength > c->in.size() - c->headerEnd) return;

    const std::size_t total = c->headerEnd + c->contentLength;
    std::string raw = c->in.substr(0, total);
    c->in.erase(0, total);
    c->headersDone = false;
    c->headerEnd = 0;
    c->contentLength = 0;
    c->continueSent = false;

    handleRequest(c, raw);
}

// keep-alive: response ja chuka hai aur usi socket par agla request buffer me pada
// hai (pipelined bytes pehle wale read me hi c->in me aa gaye the) -> parse loop
// dobara chalao. Sirf event-loop thread se hi call hota hai.
void Server::maybeProcessPendingInput(const std::shared_ptr<Conn>& c)
{
    if (!c || c->fd == kInvalidSocket) return;
    if (c->websocket || c->h2) return;
    if (c->closing.load() || c->inFlight.load()) return;
    if (c->readEof.load()) return;      // peer ne write band kar diya, agla request nahi aayega
    if (c->in.empty()) return;
    processInput(c);
}

void Server::handleRequest(const std::shared_ptr<Conn>& c, const std::string& raw)
{
    Http::Request request;
    if (!Http::Request::tryParse(raw, request)) {
        rejectRequest(c, 400, "Bad HTTP request");
        return;
    }

    request.setRemoteAddress(c->remoteAddress);
    request.setRemotePort(c->remotePort);
    request.setSecure(c->tls);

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
        Http::Response response;
        try {
            response = process(request);
        } catch (const std::exception&) {
            response = Http::Response::serverError("Internal Server Error");
        } catch (...) {
            response = Http::Response::serverError("Internal Server Error");
        }
        // streaming response: handler ka chunk writer chalao, chunked framing laga do
        const bool chunked = response.isChunked();
        const int status = response.status();
        const bool bodyAllowed =
            !(status == 204 || status == 304 || (status >= 100 && status < 200));
        if (chunked && !request.isHead() && bodyAllowed) {
            // ---- live streaming ----
            // Pehle sirf headers bhejo, phir har chunk turant wire par. Pehle
            // poora body ban jata tha aur ek hi baar me jaata tha — isliye SSE
            // ke deltas client tak late pahunchte the.
            response.removeHeader("Content-Length");     // RFC 7230 §3.3.2
            response.setHeader("Transfer-Encoding", "chunked");
            response.clearBody();
            response.setHeader("Connection", "close");
            if (!serverHeader_.empty()) response.setHeader("Server", serverHeader_);
            response.setDateNow();                       // RFC 7231 §7.1.1.2
            queueOutput(c, response.toRaw());

            // worker thread se likhna safe hai: queueOutput outMutex ke andar
            // conn->out me jodta hai aur loop thread use flush karta hai.
            Http::ChunkWriter writer;
            writer.setFlush([this, c](const std::string& bytes) { queueOutput(c, bytes); });
            try {
                response.chunkCallback()(writer);
            } catch (const std::exception&) {
                // beech me exception: jo likha gaya wo bhej do, stream terminate karo
            } catch (...) {
            }
            queueOutput(c, Http::Stream::last());
            c->keptAlive.store(false);          // SSE/streaming: connection hamesha band
            c->closing.store(true);
            c->inFlight.store(false);
            return;
        }
        std::string chunkedBody;
        if (chunked) {
            Http::ChunkWriter writer;
            try {
                response.chunkCallback()(writer);
            } catch (const std::exception&) {
                // beech me exception: jo likha gaya wo bhej do, stream terminate karo
            } catch (...) {
            }
            chunkedBody = writer.buffer() + Http::Stream::last();
        }
        const std::size_t length = chunked ? chunkedBody.size() : response.bodySize();
        if (request.isHead()) response.clearBody();
        if (status == 204 || status == 304 || (status >= 100 && status < 200)) {
            // RFC 7230: 1xx/204/304 me body nahi, 204/1xx me Content-Length bhi nahi
            response.clearBody();
            response.removeHeader("Content-Length");
        } else if (chunked) {
            // Transfer-Encoding: chunked — Content-Length nahi bhejte (RFC 7230 §3.3.2)
            response.removeHeader("Content-Length");
            response.setHeader("Transfer-Encoding", "chunked");
            response.setBody(request.isHead() ? std::string() : chunkedBody);
        } else {
            response.setHeader("Content-Length", std::to_string(length));
        }
        // ---- HTTP/1.1 keep-alive (persistent connection) ----
        // Default: HTTP/1.1 par socket khula rehta hai; HTTP/1.0 par sirf tab jab
        // client ne khud `Connection: keep-alive` bheja ho. Baaki har haalat
        // (close, half-close, request cap, band config) par band.
        const std::string connHeader = lowerCopy(request.header("Connection"));
        const std::string proto = lowerCopy(request.protocol());
        bool keep = keepAlive_;
        if (connHeader.find("close") != std::string::npos) {
            keep = false;                                        // client ne khud band karne ko kaha
        } else if (proto == "http/1.0") {
            keep = connHeader.find("keep-alive") != std::string::npos;   // 1.0 me opt-in
        } else if (proto != "http/1.1") {
            keep = false;                                        // anjaan version -> safe side
        }
        if (keep && c->readEof.load()) keep = false;             // peer ne write side band kar diya
        const std::size_t servedNow = c->served.fetch_add(1) + 1;
        if (keep && keepAliveMaxRequests_ > 0 && servedNow >= keepAliveMaxRequests_) {
            keep = false;                                        // request cap poora
        }
        if (keep) {
            response.setHeader("Connection", "keep-alive");
            // client ko batao connection kitni der / kitni requests tak khula rahega
            const int kaSeconds = keepAliveTimeout_ > 0 ? keepAliveTimeout_ : (timeout_ > 0 ? timeout_ : 30);
            std::string ka = "timeout=" + std::to_string(kaSeconds);
            if (keepAliveMaxRequests_ > 0) {
                ka += ", max=" + std::to_string(keepAliveMaxRequests_ - servedNow);
            }
            response.setHeader("Keep-Alive", ka);
        } else {
            response.setHeader("Connection", "close");
        }
        if (!serverHeader_.empty()) response.setHeader("Server", serverHeader_);
        response.setDateNow();               // RFC 7231 §7.1.1.2
        queueOutput(c, response.toRaw());
        // closing flag pehle, phir inFlight — loop ka sweep dono ek saath dekhta hai
        c->keptAlive.store(keep);
        if (!keep) c->closing.store(true);
        c->inFlight.store(false);
    });
}

// ============================================================
//  WebSocket upgrade + frames
// ============================================================

void Server::handleUpgrade(const std::shared_ptr<Conn>& c, const Http::Request& request,
                           const WebSocketHandler& handler)
{
    // RFC 6455: version 13 hi allowed hai
    const std::string version = request.header("Sec-WebSocket-Version");
    if (version != "13") {
        Http::Response res = Http::Response::error(426, "Upgrade Required");
        res.setHeader("Sec-WebSocket-Version", "13");
        res.setHeader("Connection", "close");
        res.setHeader("Content-Length", std::to_string(res.bodySize()));
        if (!serverHeader_.empty()) res.setHeader("Server", serverHeader_);
        res.setDateNow();
        queueOutput(c, res.toRaw());
        c->closing.store(true);
        return;
    }

    const std::string key = request.header("Sec-WebSocket-Key");
    if (!WebSocket::isValidKey(key)) {
        rejectRequest(c, 400, "Bad WebSocket key");
        return;
    }
    const std::string accept = WebSocket::acceptKey(key);

    std::string response;
    response += "HTTP/1.1 101 Switching Protocols\r\n";
    response += "Upgrade: websocket\r\n";
    response += "Connection: Upgrade\r\n";
    response += "Sec-WebSocket-Accept: " + accept + "\r\n";
    {
        // 101 handshake par bhi Date chahiye (RFC 7231 §7.1.1.2)
        Http::Response tmp;
        tmp.setDateNow();
        response += "Date: " + tmp.header("Date") + "\r\n";
    }
    if (!serverHeader_.empty()) response += "Server: " + serverHeader_ + "\r\n";
    response += "\r\n";
    queueOutput(c, response);

    auto impl = std::make_shared<WebSocketConnection::Impl>();
    impl->id = c->id;
    impl->path = request.path();
    impl->request = request;

    // weak_ptr: warna Conn -> wsImpl -> writer lambda -> Conn ka cycle ban jata (memory leak)
    std::weak_ptr<Conn> weak = c;
    impl->writer = [weak](const std::string& bytes) -> bool {
        auto conn = weak.lock();
        if (!conn) return false;
        // fd check bhi outMutex ke andar (closeConn isi lock me fd band karta hai)
        std::lock_guard<std::mutex> lock(conn->outMutex);
        if (conn->fd == kInvalidSocket || conn->closing.load()) return false;
        conn->out += bytes;
        return true;
    };
    impl->closer = [weak]() {
        auto conn = weak.lock();
        if (conn) conn->closing.store(true);
    };

    std::shared_ptr<WebSocketConnection> wsConn(new WebSocketConnection(impl));
    c->wsImpl = impl;
    c->wsConn = wsConn;
    c->websocket = true;

    // upgrade request ke saath hi aaye extra bytes (pehle ws frames) wsBuffer me le jao
    if (!c->in.empty()) {
        c->wsBuffer.append(c->in);
        c->in.clear();
    }

    // handler thread pool me chalao; jab tak ready na ho frames process nahi honge
    c->inFlight.store(true);
    loop_->pool->submit([c, impl, wsConn, handler, request]() {
        try {
            handler(*wsConn, request);
        } catch (...) {
        }
        impl->ready.store(true);
        c->inFlight.store(false);
    });
}

void Server::processWebSocketFrames(const std::shared_ptr<Conn>& c)
{
    if (!c->wsImpl || !c->wsImpl->ready.load()) {
        // handler ready hone se pehle ka buffer bhi bounded hona chahiye
        // (pehle client ready hone tak kitna bhi data pump kar sakta tha)
        if (c->wsBuffer.size() > saturatingAdd(maxBodySize_, 14)) {
            c->wsBuffer.clear();
            c->closing.store(true);
        }
        return;
    }

    // protocol error -> close frame bhejo aur connection band karo
    auto protocolClose = [this, &c](int code, const std::string& reason) {
        if (c->wsConn && c->wsImpl && c->wsImpl->open.load()) c->wsConn->close(code, "");
        notifyWsClose(c, code, reason);
        c->closing.store(true);
        c->wsBuffer.clear();
    };

    for (;;) {
        // raw buffer me frame header (max 14 bytes) bhi hota hai -> payload
        // limit ke saath header slack do (pehle exact payload = maxBodySize_
        // bhi 1009 se reject hota tha)
        if (c->wsBuffer.size() > saturatingAdd(maxBodySize_, 14)) {
            protocolClose(1009, "message too big");
            return;
        }

        WebSocketFrame frame;
        std::size_t consumed = 0;
        bool protocolError = false;
        if (!WebSocket::parseFrame(c->wsBuffer, frame, consumed, &protocolError)) {
            if (protocolError) {
                protocolClose(1002, "protocol error");
                return;
            }
            break;
        }
        c->wsBuffer.erase(0, consumed);
        c->lastActive = std::chrono::steady_clock::now();

        // RFC 6455 section 5.1: client ke frames masked hone chahiye
        if (!frame.masked) {
            protocolClose(1002, "unmasked frame");
            return;
        }

        switch (frame.opcode) {
            case WebSocketOpcode::Ping:
                c->wsConn->sendPong(frame.payload);
                break;
            case WebSocketOpcode::Pong:
                break;
            case WebSocketOpcode::Close: {
                if (frame.payload.size() == 1) {
                    protocolClose(1002, "bad close frame");
                    return;
                }
                int code = 1000;
                std::string reason;
                if (frame.payload.size() >= 2) {
                    code = (static_cast<int>(static_cast<unsigned char>(frame.payload[0])) << 8)
                         | static_cast<int>(static_cast<unsigned char>(frame.payload[1]));
                    reason = frame.payload.substr(2);
                    if (!WebSocket::isValidCloseCode(code)) {
                        protocolClose(1002, "bad close code");
                        return;
                    }
                }
                if (c->wsImpl->open.load()) c->wsConn->close(code, "");
                notifyWsClose(c, code, reason);
                c->closing.store(true);
                return;
            }
            case WebSocketOpcode::Text:
            case WebSocketOpcode::Binary: {
                if (c->wsImpl->fragmented) {
                    protocolClose(1002, "new message inside fragment");
                    return;
                }
                if (frame.payload.size() > maxBodySize_) {
                    protocolClose(1009, "message too big");
                    return;
                }
                if (frame.fin) {
                    // RFC 6455: poora text message valid UTF-8 hona chahiye -> 1007.
                    // Fragment me ek multi-byte character do frames ke beech toot
                    // sakta hai, isliye validate sirf aakhri frame par (aur
                    // continuation wale branch me poore fragmentData par) hota hai.
                    if (frame.opcode == WebSocketOpcode::Text && !isValidUtf8(frame.payload)) {
                        protocolClose(1007, "invalid utf-8");
                        return;
                    }
                    WebSocketMessage msg;
                    msg.opcode = frame.opcode;
                    msg.data = frame.payload;
                    dispatchWsMessage(c, msg);
                } else {
                    c->wsImpl->fragmented = true;
                    c->wsImpl->fragmentOpcode = frame.opcode;
                    c->wsImpl->fragmentData = frame.payload;
                }
                break;
            }
            case WebSocketOpcode::Continuation: {
                if (!c->wsImpl->fragmented) {
                    protocolClose(1002, "unexpected continuation");
                    return;
                }
                if (c->wsImpl->fragmentData.size() + frame.payload.size() > maxBodySize_) {
                    protocolClose(1009, "message too big");
                    return;
                }
                c->wsImpl->fragmentData += frame.payload;
                if (frame.fin) {
                    if (c->wsImpl->fragmentOpcode == WebSocketOpcode::Text
                        && !isValidUtf8(c->wsImpl->fragmentData)) {
                        c->wsImpl->fragmented = false;
                        c->wsImpl->fragmentData.clear();
                        protocolClose(1007, "invalid utf-8");
                        return;
                    }
                    WebSocketMessage msg;
                    msg.opcode = c->wsImpl->fragmentOpcode;
                    msg.data = c->wsImpl->fragmentData;
                    c->wsImpl->fragmented = false;
                    c->wsImpl->fragmentData.clear();
                    dispatchWsMessage(c, msg);
                }
                break;
            }
            default:
                protocolClose(1002, "unknown opcode");
                return;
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
