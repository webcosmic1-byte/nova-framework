// ============================================================
//  nova::Server concurrency self-check
//  (ek saath bahut connections: hazaron ki taraf)
// ============================================================

#include <nova/Http/Server.hpp>

#include <chrono>
#include <cstdio>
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
#  include <poll.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

using namespace nova;
using nova::Http::Request;
using nova::Http::Response;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-34s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-34s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-34s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-34s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

#if defined(_WIN32)
using fd_t = SOCKET;
const fd_t kBadFd = INVALID_SOCKET;
void closeFd(fd_t fd) { ::closesocket(fd); }
int recvFd(fd_t fd, char* buf, int n) { return ::recv(fd, buf, n, 0); }
int sendFd(fd_t fd, const char* buf, int n) { return ::send(fd, buf, n, 0); }
int pollFds(std::vector<WSAPOLLFD>& fds, int timeoutMs) { return ::WSAPoll(fds.data(), static_cast<ULONG>(fds.size()), timeoutMs); }
short kIn = POLLRDNORM;
short kOut = POLLWRNORM;
bool setNonBlock(fd_t fd)
{
    u_long mode = 1;
    return ::ioctlsocket(fd, FIONBIO, &mode) == 0;
}
#else
using fd_t = int;
const fd_t kBadFd = -1;
void closeFd(fd_t fd) { ::close(fd); }
int recvFd(fd_t fd, char* buf, int n) { return static_cast<int>(::recv(fd, buf, static_cast<std::size_t>(n), 0)); }
int sendFd(fd_t fd, const char* buf, int n) { return static_cast<int>(::send(fd, buf, static_cast<std::size_t>(n), 0)); }
int pollFds(std::vector<pollfd>& fds, int timeoutMs) { return ::poll(fds.data(), static_cast<nfds_t>(fds.size()), timeoutMs); }
short kIn = POLLIN;
short kOut = POLLOUT;
bool setNonBlock(fd_t fd)
{
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

// ek saath `count` connections kholo (non-blocking), sab par ek GET bhejo,
// sab ke responses padho. `ok` = kitne ka poora response aaya + sahi body mila.
int burstGet(int port, int count, const std::string& path, const std::string& expectedBody,
             std::string& firstError)
{
    std::vector<fd_t> fds(count, kBadFd);
    std::vector<std::string> buf(count);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    int connected = 0;
    for (int i = 0; i < count; ++i) {
        fd_t fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd == kBadFd) continue;
        setNonBlock(fd);
        ::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        fds[i] = fd;
        ++connected;
    }
    if (connected == 0) return 0;

    // connect complete hone ka wait + request bhej do
    std::vector<int> sent(count, 0);
    for (int round = 0; round < 200; ++round) {
        bool pending = false;
        for (int i = 0; i < count; ++i) {
            if (fds[i] == kBadFd || sent[i]) continue;
            std::vector<pollfd> pf(1);
            pf[0].fd = fds[i];
            pf[0].events = kOut;
            pf[0].revents = 0;
            if (pollFds(pf, 0) > 0) {
                const std::string req = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
                const int n = sendFd(fds[i], req.data(), static_cast<int>(req.size()));
                if (n > 0) sent[i] = 1;
                else pending = true;
            } else {
                pending = true;
            }
        }
        if (!pending) break;
    }

    // sab responses padho
    int done = 0;
    for (int round = 0; round < 400; ++round) {
        std::vector<pollfd> pf;
        std::vector<int> index;
        for (int i = 0; i < count; ++i) {
            if (fds[i] == kBadFd) continue;
            if (buf[i].find("\r\n\r\n") != std::string::npos &&
                buf[i].find("HTTP/1.1") == 0 && buf[i].find("Connection: close") != std::string::npos) {
                // body aane tak rukna hoga: Content-Length check
                const std::size_t sep = buf[i].find("\r\n\r\n");
                const std::size_t clPos = buf[i].find("Content-Length: ");
                if (clPos != std::string::npos) {
                    const std::size_t eol = buf[i].find("\r\n", clPos);
                    const std::size_t len = static_cast<std::size_t>(std::stoul(buf[i].substr(clPos + 16, eol - clPos - 16)));
                    if (buf[i].size() >= sep + 4 + len) {
                        ++done;
                        closeFd(fds[i]);
                        fds[i] = kBadFd;
                        continue;
                    }
                }
            }
            pollfd p{};
            p.fd = fds[i];
            p.events = kIn;
            p.revents = 0;
            pf.push_back(p);
            index.push_back(i);
        }
        if (pf.empty()) break;
        const int ready = pollFds(pf, 50);
        if (ready <= 0) {
            if (ready == 0) {
                // timeout: kuch connection atak gaya
                continue;
            }
            break;
        }
        for (std::size_t k = 0; k < pf.size(); ++k) {
            if (pf[k].revents == 0) continue;
            const int i = index[k];
            char tmp[4096];
            const int n = recvFd(fds[i], tmp, sizeof(tmp));
            if (n > 0) {
                buf[i].append(tmp, static_cast<std::size_t>(n));
            } else {
                closeFd(fds[i]);
                fds[i] = kBadFd;
            }
        }
    }

    int ok = 0;
    for (int i = 0; i < count; ++i) {
        if (fds[i] != kBadFd) {
            closeFd(fds[i]);
            if (firstError.empty()) firstError = buf[i].substr(0, 200);
            continue;
        }
        const std::size_t sep = buf[i].find("\r\n\r\n");
        const std::string body = sep == std::string::npos ? std::string() : buf[i].substr(sep + 4);
        if (buf[i].rfind("HTTP/1.1 200 OK", 0) == 0 && body == expectedBody) ++ok;
        else if (firstError.empty()) firstError = buf[i].substr(0, 200);
    }
    return ok;
}

} // namespace

int main()
{
    std::printf("nova::Server concurrency self-check\n");
    std::printf("===================================\n\n");

    Router router;
    router.get("/ping", [](const Request&, Response& res) {
        res.setBody("pong");
    });

    Server server(router);
    server.setHost("127.0.0.1").setPort(0).setTimeout(10);
    server.setThreads(8).setMaxConnections(8192);

    checkInt("threadCount", static_cast<long long>(server.threadCount()), 8);
    checkInt("maxConnections", static_cast<long long>(server.maxConnections()), 8192);
    checkBool("start", server.startAsync(), true);
    const int port = server.boundPort();
    checkBool("bound port > 0", port > 0, true);

    // ---- 500 ek saath connections ----
    {
        std::string err;
        const int ok = burstGet(port, 500, "/ping", "pong", err);
        checkInt("500 concurrent requests ok", ok, 500);
        if (ok != 500) std::printf("  first failure: %s\n", err.c_str());
    }

    // ---- 1500 ek saath connections ----
    {
        std::string err;
        const int ok = burstGet(port, 1500, "/ping", "pong", err);
        checkInt("1500 concurrent requests ok", ok, 1500);
        if (ok != 1500) std::printf("  first failure: %s\n", err.c_str());
    }

    checkBool("requestCount >= 2000", server.requestCount() >= 2000, true);
    checkBool("connectionCount >= 2000", server.connectionCount() >= 2000, true);
    // Server connection ko async band karta hai: thoda grace period do
    for (int i = 0; i < 200 && server.activeConnections() != 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    checkBool("activeConnections back to 0", server.activeConnections() == 0, true);

    server.stop();
    server.wait();
    checkBool("stopped", server.isRunning(), false);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
