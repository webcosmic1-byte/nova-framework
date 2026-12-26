// ============================================================
//  nova::Server — implementation (POSIX + Winsock)
// ============================================================

#include <nova/Http/Server.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <sys/time.h>
#  include <unistd.h>
#endif

namespace nova {

namespace {

#if defined(_WIN32)
using socket_t = SOCKET;
const socket_t kInvalidSocket = INVALID_SOCKET;
void closeSocket(socket_t fd) { ::closesocket(fd); }
void shutdownSocket(socket_t fd) { ::shutdown(fd, SD_BOTH); }
#else
using socket_t = int;
const int kInvalidSocket = -1;
void closeSocket(socket_t fd) { ::close(fd); }
void shutdownSocket(socket_t fd) { ::shutdown(fd, SHUT_RDWR); }
#endif

bool sendAll(socket_t fd, const std::string& data)
{
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int chunk = static_cast<int>(data.size() - sent);
#if defined(MSG_NOSIGNAL)
        const int n = static_cast<int>(::send(fd, data.data() + sent, chunk, MSG_NOSIGNAL));
#else
        const int n = static_cast<int>(::send(fd, data.data() + sent, chunk, 0));
#endif
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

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

} // namespace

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

    listenFd_.store(static_cast<std::intptr_t>(fd));
    running_.store(true);
    acceptLoop();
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
    return "http://" + host_ + ":" + std::to_string(boundPort_.load());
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
//  accept loop
// ============================================================

void Server::acceptLoop()
{
    const socket_t fd = static_cast<socket_t>(listenFd_.load());
    while (running_.load()) {
        sockaddr_in clientAddress{};
#if defined(_WIN32)
        int clientLength = sizeof(clientAddress);
#else
        socklen_t clientLength = sizeof(clientAddress);
#endif
        socket_t client = ::accept(fd, reinterpret_cast<sockaddr*>(&clientAddress), &clientLength);
        if (client == kInvalidSocket) {
            if (!running_.load()) break;
            continue;
        }
        connectionCount_.fetch_add(1);
        handleClient(static_cast<std::intptr_t>(client));
        closeSocket(client);
    }
}

void Server::handleClient(std::intptr_t clientFd)
{
    const socket_t fd = static_cast<socket_t>(clientFd);

    // recv timeout
#if defined(_WIN32)
    DWORD timeoutMs = static_cast<DWORD>(timeout_) * 1000u;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
                 reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
#else
    timeval tv{};
    tv.tv_sec = timeout_;
    tv.tv_usec = 0;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif

    // ---- request padho ----
    std::string raw;
    char buffer[4096];
    bool headersDone = false;
    std::size_t headerEnd = std::string::npos;
    std::size_t bodyStart = 0;
    std::size_t contentLength = 0;

    while (true) {
        const int n = static_cast<int>(::recv(fd, buffer, sizeof(buffer), 0));
        if (n <= 0) break;
        raw.append(buffer, static_cast<std::size_t>(n));

        if (!headersDone) {
            headerEnd = raw.find("\r\n\r\n");
            std::size_t sepLen = 4;
            if (headerEnd == std::string::npos) {
                headerEnd = raw.find("\n\n");
                sepLen = 2;
            }
            if (headerEnd != std::string::npos) {
                headersDone = true;
                bodyStart = headerEnd + sepLen;
                contentLength = findContentLength(raw.substr(0, headerEnd));
            }
        }
        if (headersDone && raw.size() >= bodyStart + contentLength) break;
        if (raw.size() > maxBodySize_ + 65536) break;
    }

    if (raw.empty()) return;

    Http::Request request;
    if (!Http::Request::tryParse(raw, request)) {
        const Http::Response bad = Http::Response::badRequest("Bad HTTP request");
        sendAll(fd, bad.toRaw());
        return;
    }

    if (contentLength > maxBodySize_) {
        Http::Response tooBig = Http::Response::error(413, "Payload Too Large");
        tooBig.setHeader("Connection", "close");
        sendAll(fd, tooBig.toRaw());
        return;
    }

    // client ka address
    sockaddr_in peer{};
#if defined(_WIN32)
    int peerLen = sizeof(peer);
#else
    socklen_t peerLen = sizeof(peer);
#endif
    if (::getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &peerLen) == 0) {
        char text[INET_ADDRSTRLEN] = {0};
        if (::inet_ntop(AF_INET, &peer.sin_addr, text, sizeof(text)) != nullptr) {
            request.setRemoteAddress(text);
            request.setRemotePort(ntohs(peer.sin_port));
        }
    }

    requestCount_.fetch_add(1);

    // ---- route chalao ----
    Http::Response response = process(request);
    if (request.isHead()) response.clearBody();
    response.setHeader("Content-Length", std::to_string(response.bodySize()));
    response.setHeader("Connection", "close");
    if (!serverHeader_.empty()) response.setHeader("Server", serverHeader_);

    sendAll(fd, response.toRaw());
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
