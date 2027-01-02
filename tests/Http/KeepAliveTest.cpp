// ============================================================
//  nova::Http — HTTP/1.1 keep-alive (persistent connections) checks
//
//  Raw socket se ek hi connection par:
//    - do sequential GET -> dono ka jawab
//    - pipelined do GET (ek hi send me) -> dono ka jawab
//    - `Connection: close` -> response ke baad socket band
//    - HTTP/1.0 bina keep-alive -> band; HTTP/1.0 + `Connection: keep-alive` -> khula
//    - request cap (setKeepAliveMaxRequests) poora hone par band
//    - setKeepAlive(false) -> purana behaviour (har response ke baad band)
//    - peer ne half-close kiya -> response to milta hai, par Connection: close
// ============================================================

#include <nova/Test.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>

#include <chrono>
#include <cstdio>
#include <string>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

using namespace nova;
using nova::Http::Request;
using nova::Http::Response;

namespace {

void closeFd(int fd)
{
#if defined(_WIN32)
    ::closesocket(static_cast<SOCKET>(fd));
#else
    ::close(fd);
#endif
}

int connectTo(int port)
{
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) return -1;
#else
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        closeFd(static_cast<int>(fd));
        return -1;
    }
    return static_cast<int>(fd);
}

bool sendAll(int fd, const std::string& data)
{
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int n = static_cast<int>(::send(fd, data.data() + sent,
                                              static_cast<int>(data.size() - sent), 0));
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

// socket se kuch bytes padho (select ke saath). 1 = data mila, 0 = timeout, -1 = EOF/error
int readSome(int fd, std::string& buffer, int timeoutMs)
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
#if defined(_WIN32)
    const int ready = ::select(0, &set, nullptr, nullptr, &tv);
#else
    const int ready = ::select(fd + 1, &set, nullptr, nullptr, &tv);
#endif
    if (ready <= 0) return 0;
    char buf[4096];
    const int n = static_cast<int>(::recv(fd, buf, sizeof(buf), 0));
    if (n <= 0) return -1;
    buffer.append(buf, static_cast<std::size_t>(n));
    return 1;
}

// header block me se Content-Length nikalo (case-insensitive), nahi mila to 0
std::size_t contentLengthOf(const std::string& head)
{
    std::string lower;
    lower.reserve(head.size());
    for (char ch : head) {
        lower += static_cast<char>(ch >= 'A' && ch <= 'Z' ? (ch - 'A' + 'a') : ch);
    }
    const std::size_t pos = lower.find("content-length:");
    if (pos == std::string::npos) return 0;
    std::size_t i = pos + 15;
    while (i < lower.size() && (lower[i] == ' ' || lower[i] == '\t')) ++i;
    std::size_t value = 0;
    int digits = 0;
    while (i < lower.size() && lower[i] >= '0' && lower[i] <= '9') {
        value = value * 10u + static_cast<std::size_t>(lower[i] - '0');
        ++digits;
        ++i;
    }
    return digits > 0 ? value : 0;
}

// ek poora HTTP response padho (Content-Length ke hisaab se). leftover `buffer` me rehta hai.
bool readResponse(int fd, std::string& buffer, std::string& out, int timeoutMs = 3000)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        const std::size_t headEnd = buffer.find("\r\n\r\n");
        if (headEnd != std::string::npos) {
            const std::size_t need = headEnd + 4 + contentLengthOf(buffer.substr(0, headEnd));
            if (buffer.size() >= need) {
                out = buffer.substr(0, need);
                buffer.erase(0, need);
                return true;
            }
        }
        if (std::chrono::steady_clock::now() >= deadline) return false;
        if (readSome(fd, buffer, 100) < 0) return false;
    }
}

// server ne socket band kar diya? (recv() == 0) — timeout tak intezaar
bool serverClosed(int fd, std::string& buffer, int timeoutMs = 3000)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        const int r = readSome(fd, buffer, 100);
        if (r < 0) return true;      // EOF
        if (r > 0) continue;         // extra bytes aa gaye, phir bhi dekhte raho
        if (std::chrono::steady_clock::now() >= deadline) return false;
    }
}

std::string bodyOf(const std::string& raw)
{
    const std::size_t sep = raw.find("\r\n\r\n");
    return sep == std::string::npos ? std::string() : raw.substr(sep + 4);
}

const char* kGet = "GET /ping HTTP/1.1\r\nHost: x\r\n\r\n";
const char* kGetClose = "GET /ping HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n";

} // namespace

NOVA_TEST_MAIN("http keep-alive")

    // ============================================================
    //  config: defaults + setters (bina socket ke)
    // ============================================================
    {
        Server s;
        NOVA_CHECK_TRUE(s.keepAlive());                        // HTTP/1.1 default ON
        NOVA_CHECK_TRUE(s.keepAliveMaxRequests() == 100u);
        NOVA_CHECK_EQ(s.keepAliveTimeout(), 5);
        NOVA_CHECK_TRUE(s.threadCount() >= 4u);                // auto = kam se kam 4 threads

        s.setKeepAlive(false).setKeepAliveMaxRequests(7).setKeepAliveTimeout(11);
        NOVA_CHECK_FALSE(s.keepAlive());
        NOVA_CHECK_TRUE(s.keepAliveMaxRequests() == 7u);
        NOVA_CHECK_EQ(s.keepAliveTimeout(), 11);

        s.setKeepAliveTimeout(-3);                             // negative -> 0 (setTimeout() wala)
        NOVA_CHECK_EQ(s.keepAliveTimeout(), 0);
    }

    Router router;
    router.get("/ping", [](const Request&, Response& res) { res.setBody("pong"); });

    // ============================================================
    //  1) ek hi connection par do sequential GET — dono ka jawab
    // ============================================================
    {
        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();
        NOVA_CHECK_TRUE(port > 0);

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            std::string buffer;
            std::string first;
            NOVA_CHECK_TRUE(sendAll(fd, kGet));
            NOVA_CHECK_TRUE(readResponse(fd, buffer, first));
            NOVA_CHECK_TRUE(first.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_TRUE(first.find("Connection: keep-alive\r\n") != std::string::npos);
            NOVA_CHECK_TRUE(first.find("Keep-Alive: timeout=5") != std::string::npos);
            NOVA_CHECK_STR_EQ(bodyOf(first), "pong");

            // doosri request usi socket par
            std::string second;
            NOVA_CHECK_TRUE(sendAll(fd, kGet));
            NOVA_CHECK_TRUE(readResponse(fd, buffer, second));
            NOVA_CHECK_TRUE(second.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_STR_EQ(bodyOf(second), "pong");

            // teesri bhi (socket khula hai)
            std::string third;
            NOVA_CHECK_TRUE(sendAll(fd, kGet));
            NOVA_CHECK_TRUE(readResponse(fd, buffer, third));
            NOVA_CHECK_STR_EQ(bodyOf(third), "pong");

            closeFd(fd);
        }
        server.stop();
        server.wait();
    }

    // ============================================================
    //  2) `Connection: close` — response ke baad socket band
    // ============================================================
    {
        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            std::string buffer;
            std::string resp;
            NOVA_CHECK_TRUE(sendAll(fd, kGetClose));
            NOVA_CHECK_TRUE(readResponse(fd, buffer, resp));
            NOVA_CHECK_TRUE(resp.find("Connection: close\r\n") != std::string::npos);
            NOVA_CHECK_TRUE(resp.find("Connection: keep-alive") == std::string::npos);
            NOVA_CHECK_TRUE(serverClosed(fd, buffer));
            closeFd(fd);
        }
        server.stop();
        server.wait();
    }

    // ============================================================
    //  3) HTTP/1.0 — bina keep-alive band, keep-alive maangne par khula
    // ============================================================
    {
        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        {
            const int fd = connectTo(port);
            NOVA_CHECK_TRUE(fd >= 0);
            if (fd >= 0) {
                std::string buffer;
                std::string resp;
                NOVA_CHECK_TRUE(sendAll(fd, "GET /ping HTTP/1.0\r\nHost: x\r\n\r\n"));
                NOVA_CHECK_TRUE(readResponse(fd, buffer, resp));
                NOVA_CHECK_TRUE(resp.rfind("HTTP/1.1 200 OK", 0) == 0);
                NOVA_CHECK_TRUE(resp.find("Connection: close\r\n") != std::string::npos);
                NOVA_CHECK_STR_EQ(bodyOf(resp), "pong");
                NOVA_CHECK_TRUE(serverClosed(fd, buffer));
                closeFd(fd);
            }
        }
        {
            // HTTP/1.0 + `Connection: keep-alive` -> khula rehta hai
            const int fd = connectTo(port);
            NOVA_CHECK_TRUE(fd >= 0);
            if (fd >= 0) {
                std::string buffer;
                std::string first;
                NOVA_CHECK_TRUE(sendAll(fd, "GET /ping HTTP/1.0\r\nHost: x\r\nConnection: keep-alive\r\n\r\n"));
                NOVA_CHECK_TRUE(readResponse(fd, buffer, first));
                NOVA_CHECK_TRUE(first.find("Connection: keep-alive\r\n") != std::string::npos);

                std::string second;
                NOVA_CHECK_TRUE(sendAll(fd, "GET /ping HTTP/1.0\r\nHost: x\r\nConnection: keep-alive\r\n\r\n"));
                NOVA_CHECK_TRUE(readResponse(fd, buffer, second));
                NOVA_CHECK_STR_EQ(bodyOf(second), "pong");
                closeFd(fd);
            }
        }
        server.stop();
        server.wait();
    }

    // ============================================================
    //  4) pipelined: do request ek hi send me — dono ka jawab
    // ============================================================
    {
        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            std::string buffer;
            std::string first;
            std::string second;
            const std::string both = std::string(kGet) + std::string(kGet);
            NOVA_CHECK_TRUE(sendAll(fd, both));
            NOVA_CHECK_TRUE(readResponse(fd, buffer, first));
            NOVA_CHECK_TRUE(readResponse(fd, buffer, second));
            NOVA_CHECK_TRUE(first.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_TRUE(second.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_STR_EQ(bodyOf(first), "pong");
            NOVA_CHECK_STR_EQ(bodyOf(second), "pong");
            closeFd(fd);
        }
        server.stop();
        server.wait();
    }

    // ============================================================
    //  5) request cap: max=2 -> doosre response ke baad band
    // ============================================================
    {
        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        server.setKeepAliveMaxRequests(2);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            std::string buffer;
            std::string first;
            NOVA_CHECK_TRUE(sendAll(fd, kGet));
            NOVA_CHECK_TRUE(readResponse(fd, buffer, first));
            NOVA_CHECK_TRUE(first.find("Connection: keep-alive\r\n") != std::string::npos);
            NOVA_CHECK_TRUE(first.find("max=1") != std::string::npos);

            std::string second;
            NOVA_CHECK_TRUE(sendAll(fd, kGet));
            NOVA_CHECK_TRUE(readResponse(fd, buffer, second));
            NOVA_CHECK_TRUE(second.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_TRUE(second.find("Connection: close\r\n") != std::string::npos);
            NOVA_CHECK_STR_EQ(bodyOf(second), "pong");

            NOVA_CHECK_TRUE(serverClosed(fd, buffer));      // cap poora -> socket band
            closeFd(fd);
        }
        server.stop();
        server.wait();
    }

    // ============================================================
    //  6) setKeepAlive(false) -> purana behaviour: har response ke baad band
    // ============================================================
    {
        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        server.setKeepAlive(false);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            std::string buffer;
            std::string resp;
            NOVA_CHECK_TRUE(sendAll(fd, kGet));             // koi Connection header nahi
            NOVA_CHECK_TRUE(readResponse(fd, buffer, resp));
            NOVA_CHECK_TRUE(resp.find("Connection: close\r\n") != std::string::npos);
            NOVA_CHECK_TRUE(serverClosed(fd, buffer));
            closeFd(fd);
        }
        server.stop();
        server.wait();
    }

    // ============================================================
    //  7) peer ne half-close kiya -> response milta hai, par keep-alive nahi
    // ============================================================
    {
        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            std::string buffer;
            std::string resp;
            NOVA_CHECK_TRUE(sendAll(fd, kGet));
#if defined(_WIN32)
            ::shutdown(static_cast<SOCKET>(fd), SD_SEND);
#else
            ::shutdown(fd, SHUT_WR);
#endif
            NOVA_CHECK_TRUE(readResponse(fd, buffer, resp));
            NOVA_CHECK_TRUE(resp.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_STR_EQ(bodyOf(resp), "pong");
            NOVA_CHECK_TRUE(resp.find("Connection: close\r\n") != std::string::npos);
            NOVA_CHECK_TRUE(serverClosed(fd, buffer));
            closeFd(fd);
        }
        server.stop();
        server.wait();
    }

NOVA_TEST_END()
