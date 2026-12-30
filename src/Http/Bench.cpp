// ============================================================
//  nova::Http::Bench — local HTTP benchmark implementation
// ============================================================

#include <nova/Http/Bench.hpp>

#include <cstring>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

namespace nova {
namespace Http {

namespace {

#if defined(_WIN32)
using sock_t = SOCKET;
const sock_t kBadSock = INVALID_SOCKET;
void closeSock(sock_t fd) { ::closesocket(fd); }
#else
using sock_t = int;
const sock_t kBadSock = -1;
void closeSock(sock_t fd) { ::close(fd); }
#endif

// band socket par likhne se SIGPIPE na aaye
#if defined(MSG_NOSIGNAL)
const int kSendFlags = MSG_NOSIGNAL;
#else
const int kSendFlags = 0;
#endif

sock_t dial(const std::string& host, int port)
{
#if defined(_WIN32)
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return kBadSock;
#endif
    sock_t fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == kBadSock) return kBadSock;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
        closeSock(fd);
        return kBadSock;
    }
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        closeSock(fd);
        return kBadSock;
    }
    return fd;
}

// ek poora response padho: headers ka end dhoondo, phir Content-Length jitna body
bool readResponse(sock_t fd, std::size_t& bytesRead)
{
    std::string buffer;
    char chunk[4096];
    std::size_t headerEnd = std::string::npos;
    while (true) {
        const int n = ::recv(fd, chunk, sizeof(chunk), 0);
        if (n <= 0) return false;
        buffer.append(chunk, static_cast<std::size_t>(n));
        headerEnd = buffer.find("\r\n\r\n");
        if (headerEnd != std::string::npos) break;
        if (buffer.size() > 64 * 1024) return false;
    }
    std::size_t contentLength = 0;
    const std::string head = buffer.substr(0, headerEnd);
    std::size_t pos = 0;
    while (pos < head.size()) {
        const std::size_t lineEnd = head.find("\r\n", pos);
        const std::string line = head.substr(pos, lineEnd == std::string::npos ? std::string::npos : lineEnd - pos);
        pos = (lineEnd == std::string::npos) ? head.size() : lineEnd + 2;
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string name = line.substr(0, colon);
        for (char& c : name) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        if (name == "content-length") {
            try {
                contentLength = static_cast<std::size_t>(std::stoul(line.substr(colon + 1)));
            } catch (...) {
                contentLength = 0;
            }
        }
    }
    while (buffer.size() - (headerEnd + 4) < contentLength) {
        const int n = ::recv(fd, chunk, sizeof(chunk), 0);
        if (n <= 0) return false;
        buffer.append(chunk, static_cast<std::size_t>(n));
    }
    bytesRead = buffer.size();
    return true;
}

} // namespace

BenchResult Bench::httpGet(const std::string& host, int port, const std::string& path,
                           std::size_t requests)
{
    BenchResult out;
    out.requests = requests;
    if (requests == 0) return out;

    sock_t fd = dial(host, port);
    if (fd == kBadSock) {
        out.failed = requests;
        return out;
    }

    const std::string request = "GET " + (path.empty() ? std::string("/") : path)
                                + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: keep-alive\r\n\r\n";

    const auto start = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < requests; ++i) {
        bool ok = false;
        for (int attempt = 0; attempt < 2 && !ok; ++attempt) {
            if (fd == kBadSock) fd = dial(host, port);
            if (fd == kBadSock) break;
            if (::send(fd, request.data(), static_cast<int>(request.size()), kSendFlags) <= 0) {
                closeSock(fd);
                fd = kBadSock;
                continue;
            }
            std::size_t read = 0;
            if (!readResponse(fd, read)) {
                // server ne connection band kiya (Connection: close) -> dobara connect karo
                closeSock(fd);
                fd = kBadSock;
                continue;
            }
            ok = true;
            out.bytesRead += read;
        }
        if (ok) ++out.completed;
        else ++out.failed;
    }
    const auto end = std::chrono::steady_clock::now();
    if (fd != kBadSock) closeSock(fd);

    out.elapsedMs = std::chrono::duration<double, std::milli>(end - start).count();
    if (out.elapsedMs > 0.0) {
        out.requestsPerSecond = static_cast<double>(out.completed) * 1000.0 / out.elapsedMs;
    }
    return out;
}

} // namespace Http
} // namespace nova
