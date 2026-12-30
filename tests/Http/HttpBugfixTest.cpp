// ============================================================
//  nova::Http — review ke 13 HTTP findings ke regression checks
//
//  1  Expect: 100-continue handshake
//  2  cookie identity = (name, domain, path)
//  3  Router::url catch-all ka leading '/'
//  4  request line ka leading whitespace
//  5  request line: strict 3 fields + HTTP/DIGIT.DIGIT
//  6  ek se zyada Cookie header lines
//  7  Date header har response par
//  8  size_t -> int write clamp (bade response par bhi poora jaye)
//  9  maxBodySize_ + slack ka saturating add
// 10  Session::setLifetime / setExpiresAt -> dirty
// 11  stop() / teardown ka listenFd_ exchange
// 12  SessionStore multi-thread safety
// 13  Request::parse body ko Content-Length par clamp
// ============================================================

#include <nova/Test.hpp>
#include <nova/Http/Cookie.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Http/Session.hpp>

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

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
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
#if defined(_WIN32)
    if (::select(0, &set, nullptr, nullptr, &tv) <= 0) return false;
#else
    if (::select(fd + 1, &set, nullptr, nullptr, &tv) <= 0) return false;
#endif
    char buf[8192];
    const int n = static_cast<int>(::recv(fd, buf, sizeof(buf), 0));
    if (n <= 0) return false;
    buffer.append(buf, static_cast<std::size_t>(n));
    return true;
}

// jab tak needle na mile ya timeout ho jaye
void readUntil(int fd, std::string& buffer, const std::string& needle, int tries = 80)
{
    for (int i = 0; i < tries; ++i) {
        if (buffer.find(needle) != std::string::npos) return;
        if (!readSome(fd, buffer, 100)) continue;
    }
}

} // namespace

NOVA_TEST_MAIN("http bugfix regression")

    // ============================================================
    //  Bug 1 — Expect: 100-continue
    //  (pehle server kabhi 100 Continue nahi bhejta tha -> client deadlock)
    // ============================================================
    {
        Router router;
        router.post("/echo", [](const Http::Request& req, Http::Response& res) {
            res.setText("len=" + std::to_string(req.body().size()));
        });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        // (a) Expect ke baad 100 Continue, phir body, phir final 200
        {
            const int fd = connectTo(port);
            NOVA_CHECK_TRUE(fd >= 0);
            if (fd >= 0) {
                NOVA_CHECK_TRUE(sendAll(fd,
                    "POST /echo HTTP/1.1\r\nHost: x\r\nContent-Length: 5\r\n"
                    "Expect: 100-continue\r\n\r\n"));
                std::string buf;
                readUntil(fd, buf, "100 Continue");
                NOVA_CHECK_TRUE(buf.find("HTTP/1.1 100 Continue\r\n\r\n") != std::string::npos);
                // final response abhi nahi aana chahiye
                NOVA_CHECK_TRUE(buf.find("200 OK") == std::string::npos);

                NOVA_CHECK_TRUE(sendAll(fd, "hello"));
                readUntil(fd, buf, "200 OK");
                NOVA_CHECK_TRUE(buf.find("HTTP/1.1 200 OK") != std::string::npos);
                NOVA_CHECK_TRUE(buf.find("len=5") != std::string::npos);
                closeFd(fd);
            }
        }

        // (b) body limit se bada -> turant 413 (body ka intezar nahi)
        {
            server.setMaxBodySize(16);
            const int fd = connectTo(port);
            NOVA_CHECK_TRUE(fd >= 0);
            if (fd >= 0) {
                NOVA_CHECK_TRUE(sendAll(fd,
                    "POST /echo HTTP/1.1\r\nHost: x\r\nContent-Length: 100\r\n"
                    "Expect: 100-continue\r\n\r\n"));
                std::string buf;
                readUntil(fd, buf, "413");
                NOVA_CHECK_TRUE(buf.find("413") != std::string::npos);
                NOVA_CHECK_TRUE(buf.find("100 Continue") == std::string::npos);
                closeFd(fd);
            }
            server.setMaxBodySize(8u * 1024u * 1024u);
        }

        server.stop();
        server.wait();
    }

    // ============================================================
    //  Bug 2 — cookie identity = (name, domain, path)
    //  (pehle same naam ka doosra cookie chup-chaap replace ho jata tha)
    // ============================================================
    {
        Http::Response res;
        Cookie a("sid", "one");
        a.setPath("/");
        Cookie b("sid", "two");
        b.setPath("/admin");
        res.setCookie(a);
        res.setCookie(b);
        NOVA_CHECK_EQ(static_cast<long long>(res.cookies().size()), 2);
        NOVA_CHECK_TRUE(res.hasCookie("sid", "/"));
        NOVA_CHECK_TRUE(res.hasCookie("sid", "/admin"));
        NOVA_CHECK_FALSE(res.hasCookie("sid", "/other"));
        NOVA_CHECK_TRUE(res.cookieHeaders()[0].find("sid=one") != std::string::npos);
        NOVA_CHECK_TRUE(res.cookieHeaders()[1].find("sid=two") != std::string::npos);

        // wahi (name, path, domain) dobara -> replace, size same
        Cookie b2("sid", "three");
        b2.setPath("/admin");
        res.setCookie(b2);
        NOVA_CHECK_EQ(static_cast<long long>(res.cookies().size()), 2);
        NOVA_CHECK_TRUE(res.cookies()[1].value() == "three");

        // path-aware remove sirf usi path wala cookie expire karta hai
        res.removeCookie("sid", "/admin");
        NOVA_CHECK_EQ(static_cast<long long>(res.cookies().size()), 2);
        NOVA_CHECK_TRUE(res.cookies()[1].value().empty());
        NOVA_CHECK_TRUE(res.cookies()[1].maxAge() == 0);
        NOVA_CHECK_TRUE(res.cookies()[0].value() == "one");
    }

    // ============================================================
    //  Bug 3 — Router::url catch-all value ke leading '/' par "//a/b"
    // ============================================================
    {
        Router router;
        router.get("/files/{path*}", [](const Http::Request&, Http::Response&) {})
              .name("files");
        NOVA_CHECK_STR_EQ(router.url("files", {{"path", "/a/b"}}), "/files/a/b");
        NOVA_CHECK_STR_EQ(router.url("files", {{"path", "a/b"}}), "/files/a/b");
        NOVA_CHECK_STR_EQ(router.url("files", {{"path", "/"}}), "/files");
        NOVA_CHECK_STR_EQ(router.url("files", {{"path", "///x/y"}}), "/files/x/y");
    }

    // ============================================================
    //  Bug 4 — request line ka leading whitespace accept ho jata tha
    // ============================================================
    {
        NOVA_CHECK_FALSE(Http::Request::isValid(" GET / HTTP/1.1\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_FALSE(Http::Request::isValid("\tGET / HTTP/1.1\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_TRUE(Http::Request::isValid("GET / HTTP/1.1\r\nHost: x\r\n\r\n"));
        // trailing CR ke saath normal request chalti rahe
        const Http::Request ok = Http::Request::parse("GET /a HTTP/1.1\r\nHost: x\r\n\r\n");
        NOVA_CHECK_STR_EQ(ok.path(), "/a");
    }

    // ============================================================
    //  Bug 5 — request line me extra field / galat version
    // ============================================================
    {
        NOVA_CHECK_FALSE(Http::Request::isValid("GET / HTTP/1.1 junk\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_FALSE(Http::Request::isValid("GET / HTTP/abc\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_FALSE(Http::Request::isValid("GET / HTTP/\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_FALSE(Http::Request::isValid("GET / HTTP/9.9\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_FALSE(Http::Request::isValid("GET / HTTP/1.10\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_FALSE(Http::Request::isValid("GET  / HTTP/1.1\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_FALSE(Http::Request::isValid("GET /\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_TRUE(Http::Request::isValid("GET / HTTP/1.0\r\nHost: x\r\n\r\n"));
        NOVA_CHECK_TRUE(Http::Request::isValid("GET / HTTP/1.1\r\nHost: x\r\n\r\n"));
    }

    // ============================================================
    //  Bug 6 — ek se zyada Cookie header lines
    // ============================================================
    {
        const Http::Request r = Http::Request::parse(
            "GET / HTTP/1.1\r\nHost: x\r\nCookie: a=1; b=2\r\nCookie: c=3\r\n\r\n");
        NOVA_CHECK_STR_EQ(r.cookie("a"), "1");
        NOVA_CHECK_STR_EQ(r.cookie("b"), "2");
        NOVA_CHECK_STR_EQ(r.cookie("c"), "3");
        NOVA_CHECK_TRUE(r.hasCookie("c"));
        NOVA_CHECK_EQ(static_cast<long long>(r.cookies().size()), 3);
    }

    // ============================================================
    //  Bug 7 — Date header (normal response + error path)
    // ============================================================
    {
        Router router;
        router.get("/d", [](const Http::Request&, Http::Response& res) { res.setText("ok"); });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        {
            const int fd = connectTo(port);
            NOVA_CHECK_TRUE(fd >= 0);
            if (fd >= 0) {
                sendAll(fd, "GET /d HTTP/1.1\r\nHost: x\r\n\r\n");
                std::string buf;
                readUntil(fd, buf, "ok");
                NOVA_CHECK_TRUE(buf.find("\r\nDate: ") != std::string::npos);
                closeFd(fd);
            }
        }
        {
            // 400 path (bad header line) par bhi Date
            const int fd = connectTo(port);
            NOVA_CHECK_TRUE(fd >= 0);
            if (fd >= 0) {
                sendAll(fd, "GET /d HTTP/1.1\r\nNoColonHere\r\n\r\n");
                std::string buf;
                readUntil(fd, buf, "400");
                NOVA_CHECK_TRUE(buf.find("400") != std::string::npos);
                NOVA_CHECK_TRUE(buf.find("\r\nDate: ") != std::string::npos);
                closeFd(fd);
            }
        }

        server.stop();
        server.wait();
    }

    // ============================================================
    //  Bug 8 — size_t -> int narrowing in write path
    //  2 GiB pending buffer allocate karna test me practical nahi, isliye
    //  bade (2 MB) response ka poora round-trip check — write loop wahi hai.
    // ============================================================
    {
        const std::size_t bigSize = 2u * 1024u * 1024u;
        Router router;
        router.get("/big", [bigSize](const Http::Request&, Http::Response& res) {
            res.setText(std::string(bigSize, 'x'));
        });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(4);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            sendAll(fd, "GET /big HTTP/1.1\r\nHost: x\r\n\r\n");
            std::string buf;
            for (int i = 0; i < 1000 && buf.size() < bigSize + 100; ++i) {
                if (!readSome(fd, buf, 100)) continue;
            }
            NOVA_CHECK_TRUE(buf.size() >= bigSize);
            NOVA_CHECK_TRUE(buf.rfind("HTTP/1.1 200 OK", 0) == 0);
            closeFd(fd);
        }

        server.stop();
        server.wait();
    }

    // ============================================================
    //  Bug 9 — maxBodySize_ + 65536 / + 14 ka size_t wrap
    //  (SIZE_MAX ke paas set karne par limit 65535 / 13 ban jati thi)
    // ============================================================
    {
        Router router;
        router.post("/echo", [](const Http::Request& req, Http::Response& res) {
            res.setText("len=" + std::to_string(req.body().size()));
        });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(4);
        server.setMaxBodySize(static_cast<std::size_t>(-1) - 8);   // "no limit"
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();

        const std::string body(200u * 1024u, 'z');       // 200 KB > 65535
        const int fd = connectTo(port);
        NOVA_CHECK_TRUE(fd >= 0);
        if (fd >= 0) {
            const std::string head = "POST /echo HTTP/1.1\r\nHost: x\r\nContent-Length: "
                                   + std::to_string(body.size()) + "\r\n\r\n";
            sendAll(fd, head);
            sendAll(fd, body);
            std::string buf;
            readUntil(fd, buf, "200 OK", 120);
            NOVA_CHECK_TRUE(buf.find("200 OK") != std::string::npos);
            NOVA_CHECK_TRUE(buf.find("len=204800") != std::string::npos);
            closeFd(fd);
        }

        server.stop();
        server.wait();
    }

    // ============================================================
    //  Bug 10 — Session::setLifetime / setExpiresAt dirty_ nahi karte the
    // ============================================================
    {
        Session s;
        s.set("k", "v");
        s.markClean();
        NOVA_CHECK_FALSE(s.isDirty());
        s.setLifetime(60);
        NOVA_CHECK_TRUE(s.isDirty());
        s.markClean();
        NOVA_CHECK_FALSE(s.isDirty());
        s.setExpiresAt(12345);
        NOVA_CHECK_TRUE(s.isDirty());
        NOVA_CHECK_EQ(static_cast<long long>(s.expiresAt()), 12345);
    }

    // ============================================================
    //  Bug 11 — stop() / teardown ka listenFd_ exchange
    //  (deterministic race reproduce nahi hoti; smoke: bar-bar start/stop
    //   aur do baar stop() crash/leak nahi karta)
    // ============================================================
    {
        Router router;
        router.get("/p", [](const Http::Request&, Http::Response& res) { res.setText("pong"); });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5).setThreads(2);
        for (int i = 0; i < 3; ++i) {
            NOVA_CHECK_TRUE(server.startAsync());
            const int fd = connectTo(server.boundPort());
            NOVA_CHECK_TRUE(fd >= 0);
            if (fd >= 0) {
                sendAll(fd, "GET /p HTTP/1.1\r\nHost: x\r\n\r\n");
                std::string buf;
                readUntil(fd, buf, "pong");
                NOVA_CHECK_TRUE(buf.find("pong") != std::string::npos);
                closeFd(fd);
            }
            server.stop();
            server.stop();               // double stop -> second exchange -1 deta hai
            server.wait();
        }
        NOVA_CHECK_FALSE(server.isRunning());
    }

    // ============================================================
    //  Bug 12 — SessionStore multi-thread safety
    // ============================================================
    {
        SessionStore store;
        std::atomic<bool> failed{false};
        std::vector<std::thread> workers;
        for (int t = 0; t < 4; ++t) {
            workers.emplace_back([&store, &failed, t]() {
                try {
                    for (int i = 0; i < 60; ++i) {
                        const std::string id = "thread" + std::to_string(t) + "-" + std::to_string(i);
                        Session s(id);
                        s.set("i", std::to_string(i));
                        store.save(s);
                        if (store.find(id) != nullptr) store.find(id)->touch();
                        if (i % 7 == 0) store.purgeExpired();
                        if (i % 5 == 0) store.destroy(id);
                        (void)store.count();
                        (void)store.ids();
                        (void)store.exists(id);
                    }
                } catch (...) {
                    failed.store(true);
                }
            });
        }
        for (std::thread& w : workers) w.join();
        NOVA_CHECK_FALSE(failed.load());
        NOVA_CHECK_TRUE(store.count() > 0);
        store.clear();
        NOVA_CHECK_EQ(static_cast<long long>(store.count()), 0);
    }

    // ============================================================
    //  Bug 13 — Request::parse body ko Content-Length par clamp
    //  (pehle pipelined agla request bhi body me ghus jata tha)
    // ============================================================
    {
        const std::string raw =
            "POST /x HTTP/1.1\r\nHost: x\r\nContent-Length: 5\r\n\r\nhello"
            "GET /next HTTP/1.1\r\nHost: x\r\n\r\n";
        const Http::Request r = Http::Request::parse(raw);
        NOVA_CHECK_STR_EQ(r.body(), "hello");
        NOVA_CHECK_EQ(static_cast<long long>(r.body().size()), 5);

        // Content-Length body se bada -> jo hai utna hi
        const Http::Request shortBody = Http::Request::parse(
            "POST /x HTTP/1.1\r\nHost: x\r\nContent-Length: 99\r\n\r\nabc");
        NOVA_CHECK_STR_EQ(shortBody.body(), "abc");

        // Content-Length hi na ho -> purana behaviour (sab kuch body)
        const Http::Request noCl = Http::Request::parse(
            "POST /x HTTP/1.1\r\nHost: x\r\n\r\nabc");
        NOVA_CHECK_STR_EQ(noCl.body(), "abc");
    }

NOVA_TEST_END()
