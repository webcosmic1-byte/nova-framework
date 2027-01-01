// ============================================================
//  nova::Http bugfix3 regression tests (HTTP/2, gRPC, HTTP/3)
//
//  Findings 2, 3, 4, 5, 11, 15, 33 ka ek-ek regression check:
//    2  - kharab HPACK field (khaali naam / CR-LF value) se server crash nahi
//    3  - idle stream par DATA = PROTOCOL_ERROR, request body ka cap (h2 + gRPC)
//    4  - gRPC HPACK header blocks arrival order me decode (trailers bhi)
//    5  - HTTP/3 response me Set-Cookie fields jati hain
//    11 - QPACK Insert-With-Name-Reference (T=0) ka relative index
//    15 - HTTP/3 set-cookie fields alag cookies banati hain (comma-join nahi)
//    33 - gRPC compressed flag sirf 0/1, 2-255 = invalid
// ============================================================

#include <nova/Grpc.hpp>
#include <nova/Http/Hpack.hpp>
#include <nova/Http/Http2.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Http3/Message.hpp>
#include <nova/Http3/Qpack.hpp>
#include <nova/Test.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <utility>
#include <vector>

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
#  include <sys/time.h>
#  include <unistd.h>
#endif

using namespace nova;
using namespace nova::Http;
using nova::Http::Hpack::HeaderField;
using namespace nova::Http::Http2;

namespace {

// ---------- chhote socket helpers (loopback server test ke liye) ----------

#if defined(_WIN32)
using sock_t = SOCKET;
const sock_t kNoSock = INVALID_SOCKET;
void netInit()
{
    static bool done = false;
    if (done) return;
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    done = true;
}
void closeFd(sock_t fd) { ::closesocket(fd); }
#else
using sock_t = int;
const sock_t kNoSock = -1;
void netInit() {}
void closeFd(sock_t fd) { ::close(fd); }
#endif

void setRecvTimeoutMs(sock_t fd, int milliseconds)
{
#if defined(_WIN32)
    DWORD ms = static_cast<DWORD>(milliseconds);
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
#else
    timeval tv;
    tv.tv_sec = milliseconds / 1000;
    tv.tv_usec = (milliseconds % 1000) * 1000;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif
}

sock_t dial(int port)
{
    netInit();
    sock_t fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == kNoSock) return kNoSock;
    setRecvTimeoutMs(fd, 2000);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        closeFd(fd);
        return kNoSock;
    }
    return fd;
}

bool sendBytes(sock_t fd, const std::string& bytes)
{
    std::size_t off = 0;
    while (off < bytes.size()) {
        const int n = static_cast<int>(::send(fd, bytes.data() + off,
                                              static_cast<int>(bytes.size() - off), 0));
        if (n <= 0) return false;
        off += static_cast<std::size_t>(n);
    }
    return true;
}

// `streamId` par pehla HEADERS/DATA frame aane tak padho (deadline ke saath)
std::string readUntilStreamFrame(sock_t fd, std::uint32_t streamId, int maxMs)
{
    std::string buf;
    char chunk[4096];
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxMs);
    while (std::chrono::steady_clock::now() < deadline) {
        const int n = static_cast<int>(::recv(fd, chunk, static_cast<int>(sizeof(chunk)), 0));
        if (n == 0) break;                       // server ne band kar diya
        if (n < 0) continue;                     // timeout — deadline tak retry
        buf.append(chunk, static_cast<std::size_t>(n));

        std::string rest = buf;
        while (!rest.empty()) {
            Frame f;
            std::size_t consumed = 0;
            if (parseFrame(rest, f, consumed) != 1) break;
            rest.erase(0, consumed);
            if (f.streamId == streamId && (f.type == FrameHeaders || f.type == FrameData)) {
                return buf;
            }
        }
    }
    return buf;
}

// ---------- in-process h2 ServerSession harness (Http2Test.cpp wala pattern) ----------

struct SessionHarness {
    std::string out;
    Http2::ServerSession session;
    Hpack::Decoder decoder;        // server ka encoder stateful hai -> ek hi decoder

    explicit SessionHarness(std::function<void(Http::Request&, Http::Response&)> handler)
        : session([this](const std::string& bytes) { out += bytes; }, std::move(handler))
    {
    }

    std::vector<Frame> frames()
    {
        std::vector<Frame> result;
        std::size_t pos = 0;
        for (;;) {
            Frame f;
            std::size_t consumed = 0;
            const int rc = parseFrame(out.substr(pos), f, consumed);
            if (rc != 1) break;
            pos += consumed;
            result.push_back(f);
        }
        out.erase(0, pos);
        return result;
    }
};

// kisi stream ke liye RST_STREAM ka error code (nahi mila to 0)
std::uint32_t rstCode(const std::vector<Frame>& frames, std::uint32_t streamId)
{
    for (const Frame& f : frames) {
        if (f.type != FrameRstStream || f.streamId != streamId) continue;
        std::uint32_t code = 0;
        if (parseRstStreamPayload(f.payload, code)) return code;
    }
    return 0;
}

std::string headerValue(const std::vector<HeaderField>& fields, const std::string& name)
{
    for (const HeaderField& h : fields) {
        if (h.name == name) return h.value;
    }
    return std::string();
}

// ---------- gRPC wire -> per-stream replies ----------

struct StreamReply {
    std::vector<HeaderField> first;      // pehla header block (response headers)
    std::vector<HeaderField> trailers;   // dusra header block (grpc-status)
    std::string body;
};

// server ke bytes ko stream-wise todo. Header blocks ARRIVAL order me decode
// hote hain (server ka HPACK encoder stateful hai, isliye ek hi decoder).
std::map<std::uint32_t, StreamReply> decodeByStream(const std::string& wire, Hpack::Decoder& decoder)
{
    std::map<std::uint32_t, StreamReply> out;
    std::string rest = wire;
    while (!rest.empty()) {
        Frame f;
        std::size_t consumed = 0;
        if (parseFrame(rest, f, consumed) != 1) break;
        rest.erase(0, consumed);
        if (f.type == FrameHeaders) {
            std::string block;
            if (!parseHeadersPayload(f, block)) continue;
            std::vector<HeaderField> fields;
            if (!decoder.decode(block, fields)) continue;
            StreamReply& r = out[f.streamId];
            if (r.first.empty()) r.first = fields;
            else r.trailers = fields;
        } else if (f.type == FrameData) {
            std::string data;
            if (parseDataPayload(f, data)) out[f.streamId].body += data;
        }
    }
    return out;
}

std::string trailerValue(const StreamReply& reply, const std::string& name)
{
    return headerValue(reply.trailers, name);
}

// gRPC registry: Say -> "say:<req>", Ping -> "ping:<req>"
Grpc::Registry makeRegistry()
{
    Grpc::Registry registry;
    Grpc::Service svc("nova.echo.Echo");
    svc.addMethod("Say", [](const std::string& request, std::string& response,
                            const Grpc::Metadata&) -> Grpc::Status {
        response = "say:" + request;
        return Grpc::Status::success();
    });
    svc.addMethod("Ping", [](const std::string& request, std::string& response,
                             const Grpc::Metadata&) -> Grpc::Status {
        response = "ping:" + request;
        return Grpc::Status::success();
    });
    registry.registerService(std::move(svc));
    return registry;
}

} // namespace

NOVA_TEST_MAIN("nova::Http bugfix3 (h2 + grpc + http3)")
{
    // ========================================================
    //  Finding 2: kharab decoded field se server nahi girta
    //  (khaali naam / CR-LF value -> Request::addHeader() throw karta tha
    //   aur feed() event-loop thread se chalta hai -> std::terminate)
    // ========================================================
    {
        SessionHarness h([](Http::Request&, Http::Response& res) {
            res.setStatus(200);
            res.setBody("ok");
        });
        h.session.feed(preface());
        h.session.feed(makeSettings({}).serialize());
        (void)h.frames();

        Hpack::Encoder enc;
        // (a) khaali naam wala field — stream 1
        const std::string emptyName = enc.encode({{":method", "GET"},
                                                  {":scheme", "http"},
                                                  {":path", "/"},
                                                  {":authority", "t"},
                                                  {"", "value"}});
        h.session.feed(makeHeaders(1, emptyName, true).serialize());
        NOVA_CHECK_FALSE(h.session.failed());            // connection zinda
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(0));
        NOVA_CHECK_EQ(rstCode(h.frames(), 1), static_cast<std::uint32_t>(ErrProtocolError));

        // (b) value me CRLF (header injection) — stream 3
        const std::string crlfValue = enc.encode({{":method", "GET"},
                                                  {":scheme", "http"},
                                                  {":path", "/"},
                                                  {":authority", "t"},
                                                  {"x-evil", "a\r\nX-Injected: 1"}});
        h.session.feed(makeHeaders(3, crlfValue, true).serialize());
        NOVA_CHECK_FALSE(h.session.failed());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(0));
        NOVA_CHECK_EQ(rstCode(h.frames(), 3), static_cast<std::uint32_t>(ErrProtocolError));

        // (c) naam me NUL — stream 5
        const std::string nulName = enc.encode({{":method", "GET"},
                                                {":scheme", "http"},
                                                {":path", "/"},
                                                {":authority", "t"},
                                                {std::string("x-a\0b", 4), "v"}});
        h.session.feed(makeHeaders(5, nulName, true).serialize());
        NOVA_CHECK_FALSE(h.session.failed());
        NOVA_CHECK_EQ(rstCode(h.frames(), 5), static_cast<std::uint32_t>(ErrProtocolError));

        // (d) usi connection par asli request chalti rehni chahiye, aur HPACK
        //     dynamic table bhi sync me (wahi encoder aage use ho raha hai)
        const std::string good = enc.encode({{":method", "GET"},
                                             {":scheme", "http"},
                                             {":path", "/alive"},
                                             {":authority", "t"}});
        h.session.feed(makeHeaders(7, good, true).serialize());
        NOVA_CHECK_FALSE(h.session.failed());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(1));

        const std::vector<Frame> frames = h.frames();
        std::string block;
        for (const Frame& f : frames) {
            if (f.streamId != 7 || f.type != FrameHeaders) continue;
            std::string part;
            if (parseHeadersPayload(f, part)) block += part;
        }
        std::vector<HeaderField> fields;
        NOVA_CHECK_TRUE(h.decoder.decode(block, fields));
        NOVA_CHECK_STR_EQ(headerValue(fields, ":status"), std::string("200"));
    }

    // ========================================================
    //  Finding 2 (asli loopback server): ek crafted HEADERS frame
    //  poore server ko nahi girata
    // ========================================================
    {
        Router router;
        router.get("/alive", [](const Request&, Response& res) { res.setBody("alive"); });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(3);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();
        NOVA_CHECK_TRUE(port > 0);

        const sock_t fd = dial(port);
        NOVA_CHECK_TRUE(fd != kNoSock);

        Hpack::Encoder enc;
        std::string wire = preface();
        wire += makeSettings({}).serialize();
        // stream 1: khaali naam wala field (pehle server crash ho jata tha)
        wire += makeHeaders(1, enc.encode({{":method", "GET"},
                                           {":scheme", "http"},
                                           {":path", "/alive"},
                                           {":authority", "127.0.0.1"},
                                           {"", "boom"}}),
                            true).serialize();
        // stream 3: theek request — jawab aana chahiye
        wire += makeHeaders(3, enc.encode({{":method", "GET"},
                                           {":scheme", "http"},
                                           {":path", "/alive"},
                                           {":authority", "127.0.0.1"}}),
                            true).serialize();
        NOVA_CHECK_TRUE(sendBytes(fd, wire));

        const std::string reply = readUntilStreamFrame(fd, 3, 5000);
        NOVA_CHECK_FALSE(reply.empty());

        // server ke frames decode karo (ek hi decoder — server ka encoder stateful hai)
        Hpack::Decoder dec;
        const std::map<std::uint32_t, StreamReply> byStream = decodeByStream(reply, dec);
        bool sawStatus = false;
        for (const auto& kv : byStream) {
            if (kv.first != 3) continue;
            if (headerValue(kv.second.first, ":status") == "200") sawStatus = true;
        }
        NOVA_CHECK_TRUE(sawStatus);
        NOVA_CHECK_STR_EQ(byStream.count(3) == 1 ? byStream.at(3).body : std::string(),
                          std::string("alive"));

        // dusri request usi connection par — server abhi bhi zinda hai
        const std::string more = makeHeaders(5, enc.encode({{":method", "GET"},
                                                            {":scheme", "http"},
                                                            {":path", "/alive"},
                                                            {":authority", "127.0.0.1"}}),
                                             true).serialize();
        NOVA_CHECK_TRUE(sendBytes(fd, more));
        const std::string reply2 = readUntilStreamFrame(fd, 5, 5000);
        NOVA_CHECK_TRUE(reply2.find("alive") != std::string::npos);

        closeFd(fd);
        server.stop();
        server.wait();
    }

    // ========================================================
    //  Finding 3 (h2): idle stream par DATA = connection PROTOCOL_ERROR,
    //  aur stream ka koi state nahi banta
    // ========================================================
    {
        SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("x"); });
        h.session.feed(preface());
        h.session.feed(makeSettings({}).serialize());
        (void)h.frames();

        // HEADERS ke bina DATA (stream 1 idle hai)
        h.session.feed(makeData(1, "junk", true).serialize());
        NOVA_CHECK_TRUE(h.session.failed());
        NOVA_CHECK_TRUE(h.session.goawaySent());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(0));
        NOVA_CHECK_EQ(h.session.activeStreams(), std::size_t(0));   // junk state nahi bana

        std::uint32_t lastId = 0;
        std::uint32_t code = 0;
        std::string debug;
        bool sawGoaway = false;
        bool sawWindowUpdate = false;
        for (const Frame& f : h.frames()) {
            if (f.type == FrameGoaway && parseGoawayPayload(f.payload, lastId, code, debug)) {
                sawGoaway = true;
            }
            if (f.type == FrameWindowUpdate) sawWindowUpdate = true;
        }
        NOVA_CHECK_TRUE(sawGoaway);
        NOVA_CHECK_EQ(code, static_cast<std::uint32_t>(ErrProtocolError));
        NOVA_CHECK_FALSE(sawWindowUpdate);          // junk DATA par window wapas nahi
    }

    // ========================================================
    //  Finding 3 (h2): ek stream ka request body cap (8 MiB)
    // ========================================================
    {
        SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("ok"); });
        h.session.feed(preface());
        h.session.feed(makeSettings({}).serialize());
        (void)h.frames();

        Hpack::Encoder enc;
        h.session.feed(makeHeaders(1, enc.encode({{":method", "POST"},
                                                  {":scheme", "http"},
                                                  {":path", "/upload"},
                                                  {":authority", "t"}}),
                                   false).serialize());
        (void)h.frames();

        const std::string chunk(kDefaultMaxFrameSize, 'a');
        const std::size_t framesNeeded = kMaxRequestBodySize / chunk.size() + 2;
        bool sawRst = false;
        for (std::size_t i = 0; i < framesNeeded && !sawRst; ++i) {
            h.session.feed(makeData(1, chunk, false).serialize());
            for (const Frame& f : h.frames()) {
                if (f.type == FrameRstStream && f.streamId == 1) sawRst = true;
            }
        }
        NOVA_CHECK_TRUE(sawRst);                            // cap par RST_STREAM
        NOVA_CHECK_FALSE(h.session.failed());               // connection zinda
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(0));   // handler nahi chala
        NOVA_CHECK_EQ(h.session.activeStreams(), std::size_t(0));

        // naya stream usi connection par chalta hai
        h.session.feed(makeHeaders(3, enc.encode({{":method", "GET"},
                                                  {":scheme", "http"},
                                                  {":path", "/ok"},
                                                  {":authority", "t"}}),
                                   true).serialize());
        NOVA_CHECK_FALSE(h.session.failed());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(1));
    }

    // ========================================================
    //  Finding 3 (gRPC): idle stream par DATA + body cap
    // ========================================================
    {
        const Grpc::Registry registry = makeRegistry();
        std::string wire;
        Grpc::ServerConnection conn(registry, [&wire](const std::string& bytes) { wire += bytes; });
        conn.start();
        wire.clear();

        // (a) HEADERS ke bina DATA -> PROTOCOL_ERROR se connection band
        std::string idle = preface();
        idle += makeSettings({}).serialize();
        idle += makeData(1, Grpc::encodeMessage("junk"), true).serialize();
        conn.feed(idle);
        NOVA_CHECK_TRUE(conn.failed());
        NOVA_CHECK_EQ(conn.requestCount(), std::size_t(0));
    }
    {
        const Grpc::Registry registry = makeRegistry();
        std::string wire;
        Grpc::ServerConnection conn(registry, [&wire](const std::string& bytes) { wire += bytes; });
        conn.start();
        wire.clear();

        Hpack::Encoder enc;
        std::string in = preface();
        in += makeSettings({}).serialize();
        in += makeHeaders(1, enc.encode({{":method", "POST"},
                                         {":scheme", "http"},
                                         {":path", "/nova.echo.Echo/Say"},
                                         {":authority", "t"}}),
                          false).serialize();
        conn.feed(in);

        // cap se zyada body — ek gRPC message (4 MiB) + 5 byte framing header
        const std::size_t cap = Grpc::kDefaultMaxMessageSize + Grpc::kMessageHeaderSize;
        const std::string chunk(kDefaultMaxFrameSize, 'b');
        bool sawRst = false;
        for (std::size_t sent = 0; sent <= cap + chunk.size() && !sawRst; sent += chunk.size()) {
            wire.clear();
            conn.feed(makeData(1, chunk, false).serialize());
            // wire me RST_STREAM frame dhundo
            std::string rest = wire;
            while (!rest.empty()) {
                Frame f;
                std::size_t consumed = 0;
                if (parseFrame(rest, f, consumed) != 1) break;
                rest.erase(0, consumed);
                if (f.type == FrameRstStream && f.streamId == 1) sawRst = true;
            }
        }
        NOVA_CHECK_TRUE(sawRst);
        NOVA_CHECK_FALSE(conn.failed());                 // connection zinda
        NOVA_CHECK_EQ(conn.requestCount(), std::size_t(0));   // handler nahi chala
    }

    // ========================================================
    //  Finding 4: gRPC HPACK blocks arrival order me decode hote hain
    //  stream 1 ki body pending thi, stream 3 pehle complete hua — pehle
    //  stream 3 ka block pehle decode hota tha (shared dynamic table out
    //  of order) -> galat headers ya COMPRESSION_ERROR.
    // ========================================================
    {
        const Grpc::Registry registry = makeRegistry();
        std::string wire;
        Grpc::ServerConnection conn(registry, [&wire](const std::string& bytes) { wire += bytes; });
        conn.start();
        wire.clear();

        Hpack::Encoder enc;      // ek hi encoder -> shared dynamic table
        const std::string b1 = enc.encode({{":method", "POST"},
                                           {":scheme", "http"},
                                           {":path", "/nova.echo.Echo/Say"},
                                           {":authority", "t"},
                                           {"x-tag", "alpha"}});
        const std::string b3 = enc.encode({{":method", "POST"},
                                           {":scheme", "http"},
                                           {":path", "/nova.echo.Echo/Ping"},
                                           {":authority", "t"},
                                           {"x-tag", "beta"}});

        std::string in = preface();
        in += makeSettings({}).serialize();
        in += makeHeaders(1, b1, false).serialize();                        // body baaki
        in += makeHeaders(3, b3, false).serialize();                        // ye turant poora
        in += makeData(3, Grpc::encodeMessage("p3"), true).serialize();
        in += makeData(1, Grpc::encodeMessage("s1"), true).serialize();
        conn.feed(in);

        NOVA_CHECK_FALSE(conn.failed());
        NOVA_CHECK_EQ(conn.requestCount(), std::size_t(2));

        Hpack::Decoder dec;
        const std::map<std::uint32_t, StreamReply> replies = decodeByStream(wire, dec);
        NOVA_CHECK_EQ(replies.size(), std::size_t(2));

        const StreamReply r1 = replies.count(1) == 1 ? replies.at(1) : StreamReply();
        const StreamReply r3 = replies.count(3) == 1 ? replies.at(3) : StreamReply();
        NOVA_CHECK_STR_EQ(headerValue(r1.first, ":status"), std::string("200"));
        NOVA_CHECK_STR_EQ(trailerValue(r1, "grpc-status"), std::string("0"));
        NOVA_CHECK_STR_EQ(r1.body, Grpc::encodeMessage("say:s1"));      // sahi path decode hua
        NOVA_CHECK_STR_EQ(headerValue(r3.first, ":status"), std::string("200"));
        NOVA_CHECK_STR_EQ(trailerValue(r3, "grpc-status"), std::string("0"));
        NOVA_CHECK_STR_EQ(r3.body, Grpc::encodeMessage("ping:p3"));

        // ---- trailers bhi decode hote hain (table sync) par ignore ----
        wire.clear();
        const std::string b5 = enc.encode({{":method", "POST"},
                                           {":scheme", "http"},
                                           {":path", "/nova.echo.Echo/Say"},
                                           {":authority", "t"}});
        const std::string trailerBlock = enc.encode({{"x-client-trailer", "trail-value"}});
        std::string in5 = makeHeaders(5, b5, false).serialize();
        in5 += makeData(5, Grpc::encodeMessage("hi"), false).serialize();
        in5 += makeHeaders(5, trailerBlock, true).serialize();          // END_STREAM trailers
        conn.feed(in5);

        NOVA_CHECK_FALSE(conn.failed());
        NOVA_CHECK_EQ(conn.requestCount(), std::size_t(3));
        // wahi decoder — server ka encoder stateful hai (dynamic table connection-wide)
        const std::map<std::uint32_t, StreamReply> replies5 = decodeByStream(wire, dec);
        const StreamReply r5 = replies5.count(5) == 1 ? replies5.at(5) : StreamReply();
        NOVA_CHECK_STR_EQ(trailerValue(r5, "grpc-status"), std::string("0"));
        NOVA_CHECK_STR_EQ(r5.body, Grpc::encodeMessage("say:hi"));

        // trailer block ke dynamic inserts ke baad bhi next request theek decode ho
        wire.clear();
        const std::string b7 = enc.encode({{":method", "POST"},
                                           {":scheme", "http"},
                                           {":path", "/nova.echo.Echo/Ping"},
                                           {":authority", "t"},
                                           {"x-tag", "trail-value"}});
        conn.feed(makeHeaders(7, b7, true).serialize());   // khaali body -> INTERNAL, par decode theek
        NOVA_CHECK_FALSE(conn.failed());
        const std::map<std::uint32_t, StreamReply> replies7 = decodeByStream(wire, dec);
        const StreamReply r7 = replies7.count(7) == 1 ? replies7.at(7) : StreamReply();
        NOVA_CHECK_STR_EQ(trailerValue(r7, "grpc-status"), std::string("13"));   // INTERNAL
    }

    // ========================================================
    //  Finding 5 + 15: HTTP/3 response me Set-Cookie
    //  (a) responseToFields() cookies ko "set-cookie" fields banata hai
    //  (b) fieldsToResponse() unhe wapas cookies me daalta hai — comma-join nahi
    // ========================================================
    {
        Http::Response res(200);
        res.setHeader("content-type", "text/plain");
        res.setCookie("sid", "abc123");
        res.setCookie("pref", "dark:mode");
        res.removeCookie("old");                      // expired cookie (Expires me ',' hai)
        const std::vector<std::string> want = res.cookieHeaders();
        NOVA_CHECK_EQ(want.size(), std::size_t(3));

        const std::vector<Http3::Qpack::Field> fields = Http3::Message::responseToFields(res);
        std::vector<std::string> cookies;
        for (const Http3::Qpack::Field& f : fields) {
            if (f.name == "set-cookie") cookies.push_back(f.value);
        }
        NOVA_CHECK_EQ(cookies.size(), want.size());   // teeno cookies fields me hain
        for (std::size_t i = 0; i < cookies.size() && i < want.size(); ++i) {
            NOVA_CHECK_STR_EQ(cookies[i], want[i]);
        }
        // koi comma-joined line nahi
        for (const std::string& c : cookies) {
            NOVA_CHECK_TRUE(c.find("; Path=/, ") == std::string::npos);
        }

        // wapas response me: cookies alag rehni chahiye
        Http::Response back;
        NOVA_CHECK_TRUE(Http3::Message::fieldsToResponse(fields, back));
        NOVA_CHECK_EQ(back.status(), 200);
        NOVA_CHECK_EQ(back.cookies().size(), want.size());
        const std::vector<std::string> got = back.cookieHeaders();
        for (std::size_t i = 0; i < got.size() && i < want.size(); ++i) {
            NOVA_CHECK_STR_EQ(got[i], want[i]);
        }
        NOVA_CHECK_STR_EQ(back.header("content-type"), std::string("text/plain"));
        // set-cookie header me nahi ghusta (warna wo comma-join ho jati)
        NOVA_CHECK_TRUE(back.header("set-cookie").empty());

        // sirf-do-cookie wala minimum case: "a=1; Path=/" + "b=2; Path=/"
        const std::vector<Http3::Qpack::Field> twoCookies = {
            Http3::Qpack::Field(":status", "200"),
            Http3::Qpack::Field("set-cookie", "a=1; Path=/"),
            Http3::Qpack::Field("set-cookie", "b=2; Path=/")
        };
        Http::Response two;
        NOVA_CHECK_TRUE(Http3::Message::fieldsToResponse(twoCookies, two));
        NOVA_CHECK_EQ(two.cookies().size(), std::size_t(2));
        NOVA_CHECK_STR_EQ(two.cookieHeaders()[0], std::string("a=1; Path=/"));
        NOVA_CHECK_STR_EQ(two.cookieHeaders()[1], std::string("b=2; Path=/"));
        NOVA_CHECK_TRUE(two.header("set-cookie").empty());
    }

    // ========================================================
    //  Finding 11: QPACK Insert-With-Name-Reference (T=0) ka index
    //  dynamic table me RELATIVE hai (RFC 9204 §4.3.2) — pehle absolute
    //  maan liya jata tha, to galat name insert ho jata tha.
    // ========================================================
    {
        Http3::Qpack::Decoder dec(4096);
        NOVA_CHECK_TRUE(dec.setMaxTableCapacity(4096));
        NOVA_CHECK_TRUE(dec.feedEncoderStream(
            Http3::Qpack::EncoderInstruction::setDynamicTableCapacity(4096)));

        std::string stream;
        stream += Http3::Qpack::EncoderInstruction::insertWithoutNameReference("x-one", "v1");
        stream += Http3::Qpack::EncoderInstruction::insertWithoutNameReference("x-two", "v2");
        // T=0, relative 0 -> sabse naya insert ("x-two")
        stream += Http3::Qpack::EncoderInstruction::insertWithNameReference(false, 0, "v3");
        NOVA_CHECK_TRUE(dec.feedEncoderStream(stream));
        NOVA_CHECK_EQ(dec.table().count(), std::size_t(3));

        Http3::Qpack::Field f;
        NOVA_CHECK_TRUE(dec.table().lookup(2, f));        // abs 2 = relative 0 wala insert
        NOVA_CHECK_STR_EQ(f.name, std::string("x-two"));  // pehle "x-one" aa jata tha
        NOVA_CHECK_STR_EQ(f.value, std::string("v3"));

        // out-of-range relative index -> error
        NOVA_CHECK_FALSE(dec.feedEncoderStream(
            Http3::Qpack::EncoderInstruction::insertWithNameReference(false, 3, "boom")));

        // relative 1: 2 inserts ke baad -> abs (2 - 1 - 1) = 0 -> "x-one"
        // (pehle absolute 1 maan liya jata tha, to "x-two" aa jata tha)
        Http3::Qpack::Decoder dec2(4096);
        NOVA_CHECK_TRUE(dec2.setMaxTableCapacity(4096));
        std::string stream2;
        stream2 += Http3::Qpack::EncoderInstruction::setDynamicTableCapacity(4096);
        stream2 += Http3::Qpack::EncoderInstruction::insertWithoutNameReference("x-one", "v1");
        stream2 += Http3::Qpack::EncoderInstruction::insertWithoutNameReference("x-two", "v2");
        stream2 += Http3::Qpack::EncoderInstruction::insertWithNameReference(false, 1, "v9");
        NOVA_CHECK_TRUE(dec2.feedEncoderStream(stream2));
        NOVA_CHECK_EQ(dec2.table().count(), std::size_t(3));
        Http3::Qpack::Field f2;
        NOVA_CHECK_TRUE(dec2.table().lookup(2, f2));
        NOVA_CHECK_STR_EQ(f2.name, std::string("x-one"));
        NOVA_CHECK_STR_EQ(f2.value, std::string("v9"));
    }

    // ========================================================
    //  Finding 33: gRPC compressed flag sirf 0 ya 1
    //  (pehle 2-255 bhi "compressed" maan liye jate the)
    // ========================================================
    {
        // flag 0 -> Ok
        std::string payload;
        std::size_t consumed = 0;
        NOVA_CHECK_TRUE(Grpc::decodeMessage(Grpc::encodeMessage("hello"), payload, consumed) ==
                        Grpc::FrameStatus::Ok);
        NOVA_CHECK_STR_EQ(payload, std::string("hello"));

        // flag 1 -> Compressed (supported nahi)
        std::string compressed = Grpc::encodeMessage("hello");
        compressed[0] = static_cast<char>(1);
        NOVA_CHECK_TRUE(Grpc::decodeMessage(compressed, payload, consumed) ==
                        Grpc::FrameStatus::Compressed);

        // flag 2, 3, 255 -> InvalidFlag (protocol error, compression complaint nahi)
        for (int flag : {2, 3, 127, 255}) {
            std::string bad = Grpc::encodeMessage("hello");
            bad[0] = static_cast<char>(flag);
            NOVA_CHECK_TRUE(Grpc::decodeMessage(bad, payload, consumed) ==
                            Grpc::FrameStatus::InvalidFlag);
        }
        NOVA_CHECK_STR_EQ(std::string(Grpc::frameStatusName(Grpc::FrameStatus::InvalidFlag)),
                          std::string("invalid-flag"));
        NOVA_CHECK_FALSE(Grpc::isCompressedFrame(std::string("\x02", 1) + "abcd"));

        // decodeMessages() bhi kharab flag par false deta hai
        std::string bad = Grpc::encodeMessage("hello");
        bad[0] = static_cast<char>(9);
        std::vector<std::string> out;
        std::string error;
        NOVA_CHECK_FALSE(Grpc::decodeMessages(bad, out, &error));
        NOVA_CHECK_TRUE(error.find("invalid-flag") != std::string::npos);

        // server us request ko INTERNAL se jawab deta hai (handler nahi chalta)
        const Grpc::Registry registry = makeRegistry();
        std::string wire;
        Grpc::ServerConnection conn(registry, [&wire](const std::string& bytes) { wire += bytes; });
        conn.start();
        wire.clear();
        Hpack::Encoder enc;
        std::string in = preface();
        in += makeSettings({}).serialize();
        in += makeHeaders(1, enc.encode({{":method", "POST"},
                                         {":scheme", "http"},
                                         {":path", "/nova.echo.Echo/Say"},
                                         {":authority", "t"}}),
                          false).serialize();
        in += makeData(1, bad, true).serialize();
        conn.feed(in);
        NOVA_CHECK_FALSE(conn.failed());
        Hpack::Decoder dec;
        const std::map<std::uint32_t, StreamReply> replies = decodeByStream(wire, dec);
        const StreamReply r1 = replies.count(1) == 1 ? replies.at(1) : StreamReply();
        NOVA_CHECK_STR_EQ(trailerValue(r1, "grpc-status"), std::string("13"));   // INTERNAL
        NOVA_CHECK_TRUE(r1.body.empty());                                        // koi DATA nahi
    }
}
NOVA_TEST_END()
