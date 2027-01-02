// ============================================================
//  nova::Server self-check (asli socket par ek request)
// ============================================================

#include <nova/Http/Server.hpp>

#include <cstdio>
#include <string>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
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

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

// ek raw HTTP request bhejo, poora response text wapas lao
std::string sendRaw(int port, const std::string& rawRequest)
{
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) return "";
#else
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return "";
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
#if defined(_WIN32)
        ::closesocket(fd);
        WSACleanup();
#else
        ::close(fd);
#endif
        return "";
    }

    ::send(fd, rawRequest.data(), static_cast<int>(rawRequest.size()), 0);

    std::string out;
    char buffer[4096];
    while (true) {
        const int n = static_cast<int>(::recv(fd, buffer, sizeof(buffer), 0));
        if (n <= 0) break;
        out.append(buffer, static_cast<std::size_t>(n));

        // Keep-alive ke baad server socket khula rakhta hai (idle timeout 5 s),
        // isliye EOF ka intezaar mat karo — headers + Content-Length jitna body
        // aa gaya to response poora hai.
        const std::size_t sep = out.find("\r\n\r\n");
        if (sep != std::string::npos) {
            const std::size_t cl = out.find("Content-Length: ");
            if (cl != std::string::npos && cl < sep) {
                const std::size_t eol = out.find("\r\n", cl);
                if (eol != std::string::npos) {
                    std::size_t len = 0;
                    for (std::size_t k = cl + 16; k < eol && out[k] >= '0' && out[k] <= '9'; ++k) {
                        len = len * 10 + static_cast<std::size_t>(out[k] - '0');
                    }
                    if (out.size() >= sep + 4 + len) break;
                }
            }
        }
    }

#if defined(_WIN32)
    ::closesocket(fd);
    WSACleanup();
#else
    ::close(fd);
#endif
    return out;
}

std::string bodyOf(const std::string& rawResponse)
{
    const std::size_t sep = rawResponse.find("\r\n\r\n");
    return sep == std::string::npos ? std::string() : rawResponse.substr(sep + 4);
}

} // namespace

int main()
{
    std::printf("nova::Server self-check\n");
    std::printf("========================\n\n");

    Router router;
    router.get("/hello", [](const Request&, Response& res) {
        res.setBody("hi from nova");
    });
    router.get("/user/{id}", [](const Request& req, Response& res) {
        res.setBody("user " + req.param("id"));
    });
    router.post("/echo", [](const Request& req, Response& res) {
        res.setHeader("Content-Type", "application/json");
        res.setBody(req.body());
    });
    router.get("/head-test", [](const Request&, Response& res) {
        res.setBody("this body must not be sent for HEAD");
    });

    // ---- bina socket ke (process) ----
    {
        Server server(router);
        const Request req = Request::create("GET", "/hello");
        const Response res = server.process(req);
        checkInt("process status", res.status(), 200);
        checkStr("process body", res.body(), "hi from nova");

        const Response missing = server.process(Request::create("GET", "/nope"));
        checkInt("process 404", missing.status(), 404);
    }
    {
        Server server;
        server.onRequest([](const Request&, Response& res) { res.setBody("from handler"); });
        const Response res = server.process(Request::create("GET", "/anything"));
        checkStr("process with handler", res.body(), "from handler");

        Server empty;
        checkInt("process with nothing -> 404", empty.process(Request::create("GET", "/x")).status(), 404);
    }

    // ---- asli socket ----
    {
        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5);
        checkBool("startAsync", server.startAsync(), true);
        checkBool("isRunning", server.isRunning(), true);
        const int port = server.boundPort();
        checkBool("bound port > 0", port > 0, true);
        checkStr("address prefix", server.address().substr(0, 17), "http://127.0.0.1:");

        {
            const std::string raw = sendRaw(port, "GET /hello HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            checkBool("GET response not empty", !raw.empty(), true);
            checkBool("GET 200 OK", raw.rfind("HTTP/1.1 200 OK", 0) == 0, true);
            checkStr("GET body", bodyOf(raw), "hi from nova");
            checkBool("Content-Length set", raw.find("Content-Length: 12\r\n") != std::string::npos, true);
            checkBool("Connection keep-alive (HTTP/1.1 default)",
                      raw.find("Connection: keep-alive\r\n") != std::string::npos, true);
            checkBool("Server header", raw.find("Server: nova\r\n") != std::string::npos, true);
        }
        {
            const std::string raw = sendRaw(port, "GET /user/42 HTTP/1.1\r\nHost: x\r\n\r\n");
            checkStr("param route body", bodyOf(raw), "user 42");
        }
        {
            const std::string body = "{\"a\":1}";
            const std::string raw = sendRaw(port,
                "POST /echo HTTP/1.1\r\nHost: x\r\nContent-Type: application/json\r\n"
                "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
            checkBool("POST 200", raw.rfind("HTTP/1.1 200 OK", 0) == 0, true);
            checkStr("POST body echoed", bodyOf(raw), body);
            checkBool("POST content-type kept", raw.find("Content-Type: application/json\r\n") != std::string::npos, true);
        }
        {
            const std::string raw = sendRaw(port, "GET /nope HTTP/1.1\r\nHost: x\r\n\r\n");
            checkBool("404 status line", raw.rfind("HTTP/1.1 404 Not Found", 0) == 0, true);
            checkStr("404 body", bodyOf(raw), "Not Found");
        }
        {
            const std::string raw = sendRaw(port, "POST /hello HTTP/1.1\r\nHost: x\r\n\r\n");
            checkBool("405 status line", raw.rfind("HTTP/1.1 405 Method Not Allowed", 0) == 0, true);
            checkBool("405 Allow header", raw.find("Allow: GET\r\n") != std::string::npos, true);
        }
        {
            const std::string raw = sendRaw(port, "HEAD /head-test HTTP/1.1\r\nHost: x\r\n\r\n");
            checkBool("HEAD 200", raw.rfind("HTTP/1.1 200 OK", 0) == 0, true);
            checkStr("HEAD body empty", bodyOf(raw), "");
        }
        {
            const std::string raw = sendRaw(port, "THIS IS NOT HTTP\r\n\r\n");
            checkBool("bad request 400", raw.rfind("HTTP/1.1 400 Bad Request", 0) == 0, true);
        }

        checkInt("requestCount (bad request counted nahi)", static_cast<long long>(server.requestCount()), 6);
        checkBool("connectionCount >= 7", server.connectionCount() >= 7, true);

        server.stop();
        server.wait();
        checkBool("isRunning false after stop", server.isRunning(), false);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
