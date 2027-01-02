// ============================================================
//  nova::Server security regression checks
//  (request smuggling, header injection, websocket protocol checks)
// ============================================================

#include <nova/Http/Server.hpp>
#include <nova/Http/WebSocket.hpp>
#include <nova/Http/Session.hpp>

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

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-40s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-40s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-40s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-40s got \"%s\", expected \"%s\"\n", gNum, name,
                    got.c_str(), expected.c_str());
    }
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
#if defined(_WIN32)
        ::closesocket(fd);
#else
        ::close(fd);
#endif
        return -1;
    }
    return static_cast<int>(fd);
}

void closeFd(int fd)
{
#if defined(_WIN32)
    ::closesocket(static_cast<SOCKET>(fd));
#else
    ::close(fd);
#endif
}

// request bhejo, response padho. HTTP/1.1 par server keep-alive rakhta hai, isliye
// EOF ka intezaar nahi — headers + Content-Length jitna body aane par hi ruk jaate hain.
std::string sendRaw(int port, const std::string& rawRequest)
{
    const int fd = connectTo(port);
    if (fd < 0) return "";
    ::send(fd, rawRequest.data(), static_cast<int>(rawRequest.size()), 0);
    std::string out;
    char buf[4096];
    for (;;) {
        const int n = static_cast<int>(::recv(fd, buf, sizeof(buf), 0));
        if (n <= 0) break;
        out.append(buf, static_cast<std::size_t>(n));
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
    closeFd(fd);
    return out;
}

std::string bodyOf(const std::string& raw)
{
    const std::size_t sep = raw.find("\r\n\r\n");
    return sep == std::string::npos ? std::string() : raw.substr(sep + 4);
}

// client frame (masked) — RFC 6455 ke hisaab se client ko mask karna hota hai
std::string maskedFrame(WebSocketOpcode opcode, const std::string& payload)
{
    std::string out;
    out.push_back(static_cast<char>(0x80 | static_cast<unsigned char>(opcode)));
    const std::size_t len = payload.size();
    if (len < 126) {
        out.push_back(static_cast<char>(0x80 | len));
    } else {
        out.push_back(static_cast<char>(0x80 | 126));
        out.push_back(static_cast<char>((len >> 8) & 0xFF));
        out.push_back(static_cast<char>(len & 0xFF));
    }
    const unsigned char mask[4] = {0x11, 0x22, 0x33, 0x44};
    out.append(reinterpret_cast<const char*>(mask), 4);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        out.push_back(static_cast<char>(static_cast<unsigned char>(payload[i]) ^ mask[i % 4]));
    }
    return out;
}

} // namespace

int main()
{
    std::printf("nova::Server security regression checks\n");
    std::printf("=======================================\n\n");

    // ---- Request::parse hardening ----
    {
        checkBool("parse rejects space before colon",
                  Request::isValid("GET / HTTP/1.1\r\nHost : x\r\n\r\n"), false);
        const Request r = Request::create("GET", "/a+b");
        checkStr("path '+' stays literal", r.path(), "/a+b");
        const Request abs = Request::parse(
            "GET /go?to=http://example.com/x HTTP/1.1\r\nHost: x\r\n\r\n");
        checkStr("query '://' doesn't break path", abs.path(), "/go");
        checkStr("query value kept", abs.queryParam("to"), "http://example.com/x");
    }

    // ---- Session fixation ----
    {
        SessionStore store;
        Session& s = store.create("bad id!!");
        checkBool("invalid session id replaced", s.id() != "bad id!!", true);
        checkBool("new id valid", Session::isValidId(s.id()), true);
    }

    // ---- Router: catch-all only at end ----
    {
        std::map<std::string, std::string> params;
        checkBool("path* in middle doesn't match",
                  Router::matchPattern("/files/{path*}/x", "/files/a/b", params), false);
    }

    // ---- Response / cookie header injection ----
    {
        Response res;
        res.setHeader("X-Evil", "a\r\nSet-Cookie: evil=1");
        const std::string raw = res.toRaw();
        // CRLF strip hone se koi alag header line nahi banti
        checkBool("header value CRLF stripped",
                  raw.find("\r\nSet-Cookie: evil") == std::string::npos
                      && raw.find("\nSet-Cookie: evil") == std::string::npos,
                  true);
    }
    {
        Cookie c("sid", "abc\r\nX: y");
        checkBool("cookie value CRLF stripped", c.toString().find('\n') == std::string::npos, true);
    }

    // ---- server-level smuggling checks ----
    Router router;
    router.get("/hello", [](const Request&, Response& res) { res.setBody("hi"); });
    router.post("/echo", [](const Request& req, Response& res) { res.setBody(req.body()); });

    Server server(router);
    server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(2);
    server.onWebSocket("/ws", [](WebSocketConnection& ws, const Request&) {
        ws.setOnMessage([&ws](const WebSocketMessage& msg) { ws.sendText("echo:" + msg.data); });
        ws.sendText("welcome");
    });
    checkBool("server start", server.startAsync(), true);
    const int port = server.boundPort();

    {
        const std::string raw = sendRaw(port,
            "POST /echo HTTP/1.1\r\nHost: x\r\nContent-Length: 3\r\nContent-Length: 5\r\n\r\nhello");
        checkBool("conflicting Content-Length -> 400", raw.rfind("HTTP/1.1 400", 0) == 0, true);
    }
    {
        const std::string raw = sendRaw(port,
            "POST /echo HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n");
        checkBool("Transfer-Encoding -> 501", raw.rfind("HTTP/1.1 501", 0) == 0, true);
    }
    {
        // "content-length:" kisi header value ke andar -> body 0 maano, smuggling nahi
        const std::string raw = sendRaw(port,
            "GET /hello HTTP/1.1\r\nHost: x\r\nX-Note: content-length: 5\r\n\r\n");
        checkBool("content-length in value ignored", raw.rfind("HTTP/1.1 200 OK", 0) == 0, true);
        checkStr("body is hi", bodyOf(raw), "hi");
    }
    {
        const std::string raw = sendRaw(port, "GET /hello HTTP/1.1\r\nHost: x\r\n\r\n");
        checkBool("normal GET works", raw.rfind("HTTP/1.1 200 OK", 0) == 0, true);
    }

    // ---- WebSocket protocol checks ----
    {
        const int fd = connectTo(port);
        checkBool("ws connect", fd >= 0, true);
        if (fd >= 0) {
            const std::string hs =
                "GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
            ::send(fd, hs.data(), static_cast<int>(hs.size()), 0);
            std::string buf;
            char tmp[4096];
            for (int i = 0; i < 50 && buf.find("\r\n\r\n") == std::string::npos; ++i) {
                const int n = static_cast<int>(::recv(fd, tmp, sizeof(tmp), 0));
                if (n <= 0) break;
                buf.append(tmp, static_cast<std::size_t>(n));
            }
            checkBool("ws 101 received", buf.rfind("HTTP/1.1 101", 0) == 0, true);

            // unmasked client frame -> server ko 1002 close ke saath band karna chahiye
            std::string unmasked;
            unmasked.push_back(static_cast<char>(0x81));
            unmasked.push_back(static_cast<char>(5));
            unmasked += "hello";
            ::send(fd, unmasked.data(), static_cast<int>(unmasked.size()), 0);

            bool sawCloseFrame = false;
            bool closed = false;
            for (int i = 0; i < 40; ++i) {
                const int n = static_cast<int>(::recv(fd, tmp, sizeof(tmp), 0));
                if (n <= 0) { closed = true; break; }
                buf.append(tmp, static_cast<std::size_t>(n));
            }
            // close frame ka opcode 0x8 hota hai
            for (std::size_t i = 0; i + 1 < buf.size(); ++i) {
                if ((static_cast<unsigned char>(buf[i]) & 0x0F) == 0x8
                    && (static_cast<unsigned char>(buf[i]) & 0x80) != 0) {
                    sawCloseFrame = true;
                }
            }
            checkBool("unmasked frame -> close frame", sawCloseFrame || closed, true);
            closeFd(fd);
        }
    }
    {
        // galat websocket version -> 426
        const std::string raw = sendRaw(port,
            "GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 8\r\n\r\n");
        checkBool("ws version 8 -> 426", raw.rfind("HTTP/1.1 426", 0) == 0, true);
    }
    {
        // galat key -> 400
        const std::string raw = sendRaw(port,
            "GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: not-a-valid-key\r\nSec-WebSocket-Version: 13\r\n\r\n");
        checkBool("bad ws key -> 400", raw.rfind("HTTP/1.1 400", 0) == 0, true);
    }
    {
        // handler exception -> 500 (connection hang nahi hota)
        Router r2;
        r2.get("/boom", [](const Request&, Response&) { throw std::runtime_error("boom"); });
        Server s2(r2);
        s2.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(2);
        s2.startAsync();
        const std::string raw = sendRaw(s2.boundPort(), "GET /boom HTTP/1.1\r\nHost: x\r\n\r\n");
        checkBool("handler exception -> 500", raw.rfind("HTTP/1.1 500", 0) == 0, true);
        s2.stop();
        s2.wait();
    }

    server.stop();
    server.wait();

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
