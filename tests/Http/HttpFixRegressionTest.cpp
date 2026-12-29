// ============================================================
//  nova::Http — bug-fix regression checks
//
//  Server (half-close / WebSocket fragmentation), WebSocket close(0),
//  Client Authorization header (case-insensitive), Cookie expiry + date
//  validation, Session::decrement(INT_MIN), Request absolute-form target.
// ============================================================

#include <nova/Test.hpp>
#include <nova/Http/Client.hpp>
#include <nova/Http/Cookie.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Http/Session.hpp>
#include <nova/Http/WebSocket.hpp>

#include <climits>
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

// client -> server frame (masked), fin = false se fragment banta hai
std::string maskedFrame(WebSocketOpcode opcode, const std::string& payload, bool fin = true)
{
    std::string out;
    out.push_back(static_cast<char>((fin ? 0x80 : 0x00) | static_cast<unsigned char>(opcode)));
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

// ek frame padho (timeout ke saath); mila to true
bool readFrame(int fd, std::string& buffer, WebSocketFrame& frame)
{
    std::size_t used = 0;
    for (int i = 0; i < 60; ++i) {
        if (WebSocket::parseFrame(buffer, frame, used)) {
            buffer.erase(0, used);
            return true;
        }
        if (!readSome(fd, buffer, 100)) continue;
    }
    return false;
}

} // namespace

NOVA_TEST_MAIN("http fix regression")

    // ============================================================
    //  Bug 3 — peer half-close ke baad bhi buffered request ka response
    //  (pehle recv() 0 par connection band ho jata tha aur request chhoot jati thi)
    // ============================================================
    {
        Router router;
        router.get("/hello", [](const Http::Request&, Http::Response& res) { res.setBody("hi from nova"); });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());

        const int port = server.boundPort();
        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            NOVA_CHECK_TRUE(sendAll(fd, "GET /hello HTTP/1.1\r\nHost: x\r\n\r\n"));
            // nc -N jaisa: request ke turant baad write side band
#if defined(_WIN32)
            ::shutdown(static_cast<SOCKET>(fd), SD_SEND);
#else
            ::shutdown(fd, SHUT_WR);
#endif
            std::string response;
            for (int i = 0; i < 60 && response.find("\r\n\r\n") == std::string::npos; ++i) {
                if (!readSome(fd, response, 100)) continue;
            }
            NOVA_CHECK_TRUE(response.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_TRUE(response.find("hi from nova") != std::string::npos);
            closeFd(fd);
        }

        server.stop();
        server.wait();
    }

    // ============================================================
    //  Bug 4 — fragment me toote multi-byte UTF-8 par 1007 nahi
    //  (pehle har frame alag se validate hota tha, fin dekhe bina)
    // ============================================================
    {
        Server server;
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        server.onWebSocket("/echo", [](WebSocketConnection& ws, const Http::Request&) {
            ws.setOnMessage([&ws](const WebSocketMessage& msg) { ws.sendText("echo:" + msg.data); });
        });
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            sendAll(fd, "GET /echo HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\n"
                        "Connection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                        "Sec-WebSocket-Version: 13\r\n\r\n");
            std::string buf;
            for (int i = 0; i < 60 && buf.find("\r\n\r\n") == std::string::npos; ++i) readSome(fd, buf, 100);
            const std::size_t sep = buf.find("\r\n\r\n");
            NOVA_CHECK_TRUE(sep != std::string::npos);
            if (sep != std::string::npos) buf.erase(0, sep + 4);

            // "héllo" ka 'é' (0xC3 0xA9) do fragments me toota hua
            const std::string part1("h\xC3", 2);
            const std::string part2("\xA9llo", 4);
            sendAll(fd, maskedFrame(WebSocketOpcode::Text, part1, false));
            sendAll(fd, maskedFrame(WebSocketOpcode::Continuation, part2, true));

            WebSocketFrame frame;
            NOVA_CHECK_TRUE(readFrame(fd, buf, frame));
            NOVA_CHECK_TRUE(frame.opcode == WebSocketOpcode::Text);
            NOVA_CHECK_STR_EQ(frame.payload, "echo:h\xC3\xA9llo");

            // poora message valid UTF-8 hona chahiye — single frame me kachra -> 1007
            sendAll(fd, maskedFrame(WebSocketOpcode::Text, std::string("\xFF\xFE", 2), true));
            WebSocketFrame bad;
            const bool gotClose = readFrame(fd, buf, bad);
            NOVA_CHECK_TRUE(gotClose);
            NOVA_CHECK_TRUE(bad.opcode == WebSocketOpcode::Close);
            NOVA_CHECK_EQ(bad.payload.size(), static_cast<std::size_t>(2));
            if (bad.payload.size() >= 2) {
                const int code = (static_cast<int>(static_cast<unsigned char>(bad.payload[0])) << 8)
                               | static_cast<int>(static_cast<unsigned char>(bad.payload[1]));
                NOVA_CHECK_EQ(code, 1007);
            }
            closeFd(fd);
        }

        server.stop();
        server.wait();
    }

    // ============================================================
    //  Bug 5 — close(0) ka wire payload khaali hota hai (0x0000 nahi)
    // ============================================================
    {
        Server server;
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        server.onWebSocket("/closenow", [](WebSocketConnection& ws, const Http::Request&) {
            ws.setOnMessage([&ws](const WebSocketMessage&) { ws.close(0); });
        });
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            sendAll(fd, "GET /closenow HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\n"
                        "Connection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                        "Sec-WebSocket-Version: 13\r\n\r\n");
            std::string buf;
            for (int i = 0; i < 60 && buf.find("\r\n\r\n") == std::string::npos; ++i) readSome(fd, buf, 100);
            const std::size_t sep = buf.find("\r\n\r\n");
            NOVA_CHECK_TRUE(sep != std::string::npos);
            if (sep != std::string::npos) buf.erase(0, sep + 4);

            sendAll(fd, maskedFrame(WebSocketOpcode::Text, "bye"));

            WebSocketFrame frame;
            NOVA_CHECK_TRUE(readFrame(fd, buf, frame));
            NOVA_CHECK_TRUE(frame.opcode == WebSocketOpcode::Close);
            NOVA_CHECK_EQ(frame.payload.size(), static_cast<std::size_t>(0));   // koi 0x0000 nahi
            closeFd(fd);
        }

        server.stop();
        server.wait();
    }

    // ============================================================
    //  Bug 6 — "AUTHORIZATION" (uppercase) bhi credential header mana jaye,
    //  isliye redirect follow kar ke credential dusre host par nahi jata
    // ============================================================
    {
        Router router;
        router.get("/start", [](const Http::Request&, Http::Response& res) {
            res = Http::Response::redirect("http://127.0.0.1:1/elsewhere");
        });
        router.get("/hello", [](const Http::Request&, Http::Response& res) { res.setBody("hi"); });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

        {
            Http::Client client(base);
            client.withHeader("AUTHORIZATION", "Bearer secret");
            client.followRedirects(true);
            const Http::ClientResponse res = client.get("/start");
            NOVA_CHECK_EQ(res.status(), 302);          // redirect follow nahi hua
        }
        {
            // bina credential wala client redirect follow karta hi hai
            Http::Client client(base);
            client.followRedirects(true);
            const Http::ClientResponse res = client.get("/start");
            NOVA_CHECK_NE(res.status(), 302);
        }

        server.stop();
        server.wait();
    }

    // ============================================================
    //  Bug 7 — Max-Age cookie waqt ke saath expire hoti hai
    // ============================================================
    {
        Cookie c("sid", "x");
        c.setMaxAge(60);
        const std::int64_t created = c.createdAt();
        NOVA_CHECK_TRUE(created > 0);
        NOVA_CHECK_FALSE(c.isExpired());
        NOVA_CHECK_FALSE(c.isExpired(created + 59));
        NOVA_CHECK_TRUE(c.isExpired(created + 60));
        NOVA_CHECK_TRUE(c.isExpired(created + 3600));

        // Max-Age=0 / negative turant expired (pehle jaisa)
        Cookie zero("sid", "x");
        zero.setMaxAge(0);
        NOVA_CHECK_TRUE(zero.isExpired());
        Cookie negative("sid", "x");
        negative.setMaxAge(-1);
        NOVA_CHECK_TRUE(negative.isExpired());

        // parse kiya hua Max-Age cookie bhi creation time rakhta hai
        Cookie parsed = Cookie::parse("sid=x; Max-Age=3600");
        NOVA_CHECK_TRUE(parsed.createdAt() > 0);
        NOVA_CHECK_FALSE(parsed.isExpired());
        NOVA_CHECK_TRUE(parsed.isExpired(parsed.createdAt() + 3601));
    }

    // ============================================================
    //  Bug 8 — Cookie date me galat hour/minute/second aur 31 Feb reject
    // ============================================================
    {
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Thu, 01 Jan 2020 -1:00:00 GMT")), 0);
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Thu, 01 Jan 2020 00:-1:00 GMT")), 0);
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Thu, 01 Jan 2020 00:00:-1 GMT")), 0);
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Thu, 01 Jan 2020 24:00:00 GMT")), 0);
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Thu, 01 Jan 2020 00:60:00 GMT")), 0);
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Mon, 31 Feb 2020 00:00:00 GMT")), 0);
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Wed, 31 Apr 2020 00:00:00 GMT")), 0);
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Tue, 29 Feb 2021 00:00:00 GMT")), 0);
        // valid dates pehle jaisi
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Sat, 29 Feb 2020 00:00:00 GMT")), 1582934400LL);
        NOVA_CHECK_EQ(static_cast<long long>(Cookie::parseDate("Fri, 25 Dec 2026 00:00:00 GMT")), 1798156800LL);

        // Set-Cookie me galat Expires ignore hota hai
        Cookie bad = Cookie::parse("a=b; Expires=Thu, 01 Jan 2020 -1:00:00 GMT");
        NOVA_CHECK_FALSE(bad.hasExpires());
        Cookie badDay = Cookie::parse("a=b; Expires=Mon, 31 Feb 2020 00:00:00 GMT");
        NOVA_CHECK_FALSE(badDay.hasExpires());
    }

    // ============================================================
    //  Bug 9 — decrement(key, INT_MIN) decrement hi karta hai
    // ============================================================
    {
        Session session;
        session.setInt("n", 0);
        const int result = session.decrement("n", INT_MIN);
        NOVA_CHECK_EQ(result, INT_MAX);                // 0 - INT_MIN = 2147483648 -> clamp
        NOVA_CHECK_EQ(session.getInt("n"), INT_MAX);

        session.setInt("m", 10);
        NOVA_CHECK_EQ(session.decrement("m", 3), 7);
        NOVA_CHECK_EQ(session.decrement("m", INT_MIN), INT_MAX);
    }

    // ============================================================
    //  Bug 19 — absolute-form target me query ke andar ka '/' path nahi banta
    // ============================================================
    {
        Http::Request req = Http::Request::parse(
            "GET http://example.com?next=/home HTTP/1.1\r\nHost: example.com\r\n\r\n");
        NOVA_CHECK_STR_EQ(req.path(), "/");
        NOVA_CHECK_STR_EQ(req.queryString(), "next=/home");
        NOVA_CHECK_STR_EQ(req.queryParam("next"), "/home");

        Http::Request withPath = Http::Request::parse(
            "GET http://example.com/a/b?next=/home HTTP/1.1\r\nHost: example.com\r\n\r\n");
        NOVA_CHECK_STR_EQ(withPath.path(), "/a/b");
        NOVA_CHECK_STR_EQ(withPath.queryString(), "next=/home");

        Http::Request noQuery = Http::Request::parse(
            "GET http://example.com HTTP/1.1\r\nHost: example.com\r\n\r\n");
        NOVA_CHECK_STR_EQ(noQuery.path(), "/");
        NOVA_CHECK_STR_EQ(noQuery.queryString(), "");
    }

NOVA_TEST_END()
