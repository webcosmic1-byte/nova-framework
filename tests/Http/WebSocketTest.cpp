// ============================================================
//  nova::WebSocket self-check
//  (protocol helpers + asli server par end-to-end echo)
// ============================================================

#include <nova/Http/Server.hpp>
#include <nova/Http/WebSocket.hpp>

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

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-34s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-34s got \"%s\", expected \"%s\"\n", gNum, name,
                    got.c_str(), expected.c_str());
    }
}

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

// ---- raw socket client ----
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

// thoda data padho (timeout ke saath), buffer me jodo
bool readSome(int fd, std::string& buffer, int timeoutMs)
{
#if defined(_WIN32)
    fd_set set;
    FD_ZERO(&set);
    FD_SET(static_cast<SOCKET>(fd), &set);
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    if (::select(0, &set, nullptr, nullptr, &tv) <= 0) return false;
#else
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    if (::select(fd + 1, &set, nullptr, nullptr, &tv) <= 0) return false;
#endif
    char buf[4096];
    const int n = static_cast<int>(::recv(fd, buf, sizeof(buf), 0));
    if (n <= 0) return false;
    buffer.append(buf, static_cast<std::size_t>(n));
    return true;
}

// client -> server frame (RFC 6455: client frames masked hote hain)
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
    std::printf("nova::WebSocket self-check\n");
    std::printf("==========================\n\n");

    // ---- accept key (RFC 6455 section 1.3 example) ----
    checkStr("acceptKey RFC example",
             WebSocket::acceptKey("dGhlIHNhbXBsZSBub25jZQ=="),
             "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");

    // ---- frame build / parse roundtrip ----
    {
        const std::string payload = "hello ws";
        const std::string wire = WebSocket::buildFrame(WebSocketOpcode::Text, payload);
        WebSocketFrame f;
        std::size_t used = 0;
        checkBool("parse own frame", WebSocket::parseFrame(wire, f, used), true);
        checkInt("consumed", static_cast<long long>(used), static_cast<long long>(wire.size()));
        checkBool("fin", f.fin, true);
        checkBool("opcode text", f.opcode == WebSocketOpcode::Text, true);
        checkBool("not masked", f.masked, false);
        checkStr("payload", f.payload, payload);
    }
    {
        // 200 byte payload -> 126 + 2 byte length
        const std::string payload(200, 'x');
        const std::string wire = WebSocket::buildFrame(WebSocketOpcode::Binary, payload);
        WebSocketFrame f;
        std::size_t used = 0;
        checkBool("parse 16-bit len", WebSocket::parseFrame(wire, f, used), true);
        checkBool("16-bit opcode binary", f.opcode == WebSocketOpcode::Binary, true);
        checkStr("16-bit payload", f.payload, payload);
    }
    {
        // masked frame parse (client -> server)
        const std::string wire = maskedFrame(WebSocketOpcode::Text, "masked!");
        WebSocketFrame f;
        std::size_t used = 0;
        checkBool("parse masked", WebSocket::parseFrame(wire, f, used), true);
        checkBool("masked flag", f.masked, true);
        checkStr("masked payload", f.payload, "masked!");
    }
    {
        // incomplete frame -> false
        WebSocketFrame f;
        std::size_t used = 0;
        checkBool("incomplete -> false", WebSocket::parseFrame("\x81", f, used), false);
        checkBool("empty -> false", WebSocket::parseFrame("", f, used), false);
    }

    // ---- isUpgradeRequest ----
    {
        Http::Request req = Http::Request::create("GET", "/chat");
        checkBool("not upgrade plain", WebSocket::isUpgradeRequest(req), false);
        req.setHeader("Upgrade", "websocket");
        req.setHeader("Connection", "keep-alive, Upgrade");
        req.setHeader("Sec-WebSocket-Key", "dGhlIHNhbXBsZSBub25jZQ==");
        checkBool("upgrade request", WebSocket::isUpgradeRequest(req), true);
    }

    // ---- end-to-end: server par echo websocket ----
    {
        Server server;
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        server.onWebSocket("/echo", [](WebSocketConnection& ws, const Http::Request& req) {
            ws.setOnMessage([&ws](const WebSocketMessage& msg) {
                ws.sendText("echo:" + msg.data);
            });
            ws.sendText("welcome:" + req.path());
        });

        checkBool("ws server start", server.startAsync(), true);
        const int port = server.boundPort();
        checkBool("ws port > 0", port > 0, true);

        const int fd = connectTo(port);
        checkBool("ws connect", fd >= 0, true);

        if (fd >= 0) {
            const std::string handshake =
                "GET /echo HTTP/1.1\r\n"
                "Host: 127.0.0.1\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                "Sec-WebSocket-Version: 13\r\n\r\n";
            sendAll(fd, handshake);

            std::string buf;
            // 101 response padho
            for (int i = 0; i < 50 && buf.find("\r\n\r\n") == std::string::npos; ++i) readSome(fd, buf, 200);
            const std::size_t sep = buf.find("\r\n\r\n");
            checkBool("101 response received", sep != std::string::npos, true);
            if (sep != std::string::npos) {
                const std::string head = buf.substr(0, sep);
                checkBool("101 status line", head.rfind("HTTP/1.1 101", 0) == 0, true);
                checkBool("accept header",
                          head.find("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") != std::string::npos,
                          true);
                buf.erase(0, sep + 4);

                // welcome frame
                WebSocketFrame f;
                std::size_t used = 0;
                for (int i = 0; i < 50 && !WebSocket::parseFrame(buf, f, used); ++i) readSome(fd, buf, 200);
                checkBool("welcome frame parsed", WebSocket::parseFrame(buf, f, used), true);
                checkStr("welcome payload", f.payload, "welcome:/echo");
                buf.erase(0, used);

                // client -> text frame, echo wapas
                sendAll(fd, maskedFrame(WebSocketOpcode::Text, "hello"));
                f = WebSocketFrame();
                used = 0;
                for (int i = 0; i < 50 && !WebSocket::parseFrame(buf, f, used); ++i) readSome(fd, buf, 200);
                checkBool("echo frame parsed", WebSocket::parseFrame(buf, f, used), true);
                checkStr("echo payload", f.payload, "echo:hello");
                buf.erase(0, used);

                // ping -> pong
                sendAll(fd, maskedFrame(WebSocketOpcode::Ping, "pingdata"));
                f = WebSocketFrame();
                used = 0;
                for (int i = 0; i < 50 && !WebSocket::parseFrame(buf, f, used); ++i) readSome(fd, buf, 200);
                checkBool("pong parsed", WebSocket::parseFrame(buf, f, used), true);
                checkBool("pong opcode", f.opcode == WebSocketOpcode::Pong, true);
                checkStr("pong payload", f.payload, "pingdata");
                buf.erase(0, used);

                // close
                sendAll(fd, maskedFrame(WebSocketOpcode::Close, std::string("\x03\xe8", 2)));
                bool gotClose = false;
                for (int i = 0; i < 30 && !gotClose; ++i) {
                    WebSocketFrame cf;
                    std::size_t cu = 0;
                    while (WebSocket::parseFrame(buf, cf, cu)) {
                        buf.erase(0, cu);
                        if (cf.opcode == WebSocketOpcode::Close) gotClose = true;
                    }
                    if (!gotClose) readSome(fd, buf, 200);
                }
                checkBool("close echoed", gotClose, true);
            }
            closeFd(fd);
        }

        server.stop();
        server.wait();
        checkBool("ws server stopped", server.isRunning(), false);
    }

    // ---- upgrade nahi bheja -> normal 404 ----
    {
        Server server;
        server.setHost("127.0.0.1").setPort(0).setTimeout(5);
        server.onWebSocket("/ws", [](WebSocketConnection&, const Http::Request&) {});
        server.startAsync();
        const int port = server.boundPort();
        const int fd = connectTo(port);
        if (fd >= 0) {
            sendAll(fd, "GET /ws HTTP/1.1\r\nHost: x\r\n\r\n");
            std::string buf;
            for (int i = 0; i < 50 && buf.find("\r\n\r\n") == std::string::npos; ++i) readSome(fd, buf, 200);
            checkBool("plain GET on ws path -> 404", buf.rfind("HTTP/1.1 404", 0) == 0, true);
            closeFd(fd);
        }
        server.stop();
        server.wait();
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
