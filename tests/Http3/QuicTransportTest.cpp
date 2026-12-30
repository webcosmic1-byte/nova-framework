// ============================================================
//  nova::Http3::QuicServer / QuicClient self-check
//
//  Asli QUIC transport (picoquic + picotls) ka loopback test:
//  server 127.0.0.1 ke ephemeral UDP port par uthta hai, client
//  connect karta hai, GET "/" aur POST "/echo" bhejta hai aur
//  status + body check karta hai.
//
//  Certificate repo me nahi rakha: picoquic ke fetched source tree
//  me jo test certificate hai (certs/ecdsa) wahi use hota hai —
//  path CMake se NOVA_HTTP3_TEST_CERT_DIR ke roop me aata hai.
// ============================================================

#include <nova/Http3.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <string>

using namespace nova;
using namespace nova::Http3;

namespace {

#if defined(NOVA_HTTP3_TEST_CERT_DIR)

// Server ka handler: do route, taaki request/response dono taraf check ho.
Http::Response handler(const Http::Request& req)
{
    if (req.method() == "POST" && req.path() == "/echo") {
        Http::Response res;
        res.setStatus(201);
        res.setHeader("x-echo", "1");
        res.setBody("echo:" + req.body());
        return res;
    }
    Http::Response res;
    res.setStatus(200);
    res.setHeader("content-type", "text/plain");
    res.setBody("hello quic " + req.path());
    return res;
}

void testQuicAvailable()
{
    NOVA_CHECK_TRUE(quicAvailable());
}

void testServerListenAndPort()
{
    QuicServer server;
    NOVA_CHECK_TRUE(server.lastError().empty());

    const std::string cert = std::string(NOVA_HTTP3_TEST_CERT_DIR) + "/cert.pem";
    const std::string key = std::string(NOVA_HTTP3_TEST_CERT_DIR) + "/key.pem";

    // port = 0 -> OS se ephemeral port
    NOVA_CHECK_TRUE(server.listen("127.0.0.1", 0, cert, key, handler));
    NOVA_CHECK_NE(server.port(), static_cast<std::uint16_t>(0));
    NOVA_CHECK_EQ(server.requestsHandled(), static_cast<std::size_t>(0));
    NOVA_CHECK_FALSE(server.running());
}

void testBadCertificateFails()
{
    QuicServer server;
    // Galat file path -> saaf false, crash nahi.
    NOVA_CHECK_FALSE(server.listen("127.0.0.1", 0, "/nonexistent/cert.pem", "/nonexistent/key.pem", handler));
    NOVA_CHECK_FALSE(server.lastError().empty());
}

void testLoopbackGetAndPost()
{
    const std::string cert = std::string(NOVA_HTTP3_TEST_CERT_DIR) + "/cert.pem";
    const std::string key = std::string(NOVA_HTTP3_TEST_CERT_DIR) + "/key.pem";

    QuicServer server;
    NOVA_CHECK_TRUE(server.listen("127.0.0.1", 0, cert, key, handler));
    const std::uint16_t port = server.port();
    NOVA_CHECK_NE(port, static_cast<std::uint16_t>(0));

    NOVA_CHECK_TRUE(server.start());
    NOVA_CHECK_TRUE(server.running());

    // ---- GET / ----
    {
        QuicClient client;
        Http::Response res;
        Http::Request req = Http::Request::create("GET", "/");
        req.setHeader("Host", "localhost");
        const bool ok = client.request("127.0.0.1", port, req, res, 8000);
        if (!ok) {
            // debugging me kaam aata hai
            NOVA_CHECK_MSG(ok, client.lastError());
        }
        NOVA_CHECK_TRUE(ok);
        NOVA_CHECK_TRUE(client.connected());
        NOVA_CHECK_EQ(res.status(), 200);
        NOVA_CHECK_STR_EQ(res.body(), "hello quic /");
        NOVA_CHECK_STR_EQ(res.header("content-type"), "text/plain");
    }

    // ---- POST /echo (body ke saath) ----
    {
        QuicClient client;
        Http::Response res;
        Http::Request req = Http::Request::create("POST", "/echo");
        req.setHeader("Host", "localhost");
        req.setBody("nova");
        const bool ok = client.request("127.0.0.1", port, req, res, 8000);
        if (!ok) {
            NOVA_CHECK_MSG(ok, client.lastError());
        }
        NOVA_CHECK_TRUE(ok);
        NOVA_CHECK_EQ(res.status(), 201);
        NOVA_CHECK_STR_EQ(res.body(), "echo:nova");
        NOVA_CHECK_STR_EQ(res.header("x-echo"), "1");
    }

    // Server ne dono request handle ki.
    NOVA_CHECK_EQ(server.requestsHandled(), static_cast<std::size_t>(2));

    server.stop();
    NOVA_CHECK_FALSE(server.running());
}

void testClientWithoutServerTimesOut()
{
    // Koi server nahi hai us port par -> timeout par saaf false.
    QuicClient client;
    Http::Response res;
    Http::Request req = Http::Request::create("GET", "/");
    const bool ok = client.request("127.0.0.1", 1, req, res, 700);
    NOVA_CHECK_FALSE(ok);
    NOVA_CHECK_FALSE(client.lastError().empty());
}

#else

// QUIC transport is build me nahi hai (NOVA_ENABLE_HTTP3=OFF) — stubs check.
void testStubs()
{
    NOVA_CHECK_FALSE(quicAvailable());

    QuicServer server;
    NOVA_CHECK_FALSE(server.listen("127.0.0.1", 0, "c", "k", nullptr));
    NOVA_CHECK_FALSE(server.start());
    NOVA_CHECK_FALSE(server.running());
    NOVA_CHECK_EQ(server.requestsHandled(), static_cast<std::size_t>(0));
    NOVA_CHECK_FALSE(server.lastError().empty());

    QuicClient client;
    Http::Response res;
    NOVA_CHECK_FALSE(client.request("127.0.0.1", 443, Http::Request::create("GET", "/"), res));
    NOVA_CHECK_FALSE(client.connected());
    NOVA_CHECK_FALSE(client.lastError().empty());
}

#endif

} // namespace

NOVA_TEST_MAIN("nova::Http3 QUIC transport (picoquic)")
{
#if defined(NOVA_HTTP3_TEST_CERT_DIR)
    testQuicAvailable();
    testServerListenAndPort();
    testBadCertificateFails();
    testLoopbackGetAndPost();
    testClientWithoutServerTimesOut();
#else
    testStubs();
#endif
}
NOVA_TEST_END()
