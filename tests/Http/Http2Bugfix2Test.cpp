// ============================================================
//  nova::Http Http2 bugfix2 regression tests
//
//  Findings 3, 7, 8, 9, 11, 12, 34 ka ek-ek regression check:
//    3  - h2 responses me Set-Cookie headers
//    7  - HPACK header blocks arrival order me decode
//    8  - h2 client PING ka payload echo karta hai
//    9  - HEAD / 204 / 304 par jhooti "content-length: 0" nahi
//    11 - flow control + MAX_CONCURRENT_STREAMS + stream id + header block cap
//    12 - atke hue write wale connection ka bounded lifetime
//    34 - cleanHeaderText control chars + header name me ':'/' ' hatata hai
// ============================================================

#include <nova/Http/Http2.hpp>
#include <nova/Http/Hpack.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Test.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <cerrno>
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

void setTimeouts(sock_t fd, int seconds)
{
#if defined(_WIN32)
    DWORD ms = static_cast<DWORD>(seconds * 1000);
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
#else
    timeval tv;
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
}

sock_t dial(int port)
{
    netInit();
    sock_t fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == kNoSock) return kNoSock;
    setTimeouts(fd, 5);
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

// socket se jo bhi aaye (EOF/timeout tak) jama karo
std::string readAll(sock_t fd)
{
    std::string out;
    char buffer[8192];
    for (;;) {
        const int n = static_cast<int>(::recv(fd, buffer, static_cast<int>(sizeof(buffer)), 0));
        if (n <= 0) break;
        out.append(buffer, static_cast<std::size_t>(n));
    }
    return out;
}

// ---- in-process ServerSession harness (Http2Test.cpp wala pattern) ----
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

    // ek HEADERS/CONTINUATION block jodo aur decode karo
    static std::vector<HeaderField> decodeBlock(Hpack::Decoder& dec, const std::vector<Frame>& frames,
                                               std::uint32_t streamId)
    {
        std::string block;
        for (const Frame& f : frames) {
            if (f.streamId != streamId) continue;
            if (f.type == FrameHeaders) {
                std::string part;
                if (parseHeadersPayload(f, part)) block += part;
            } else if (f.type == FrameContinuation) {
                block += f.payload;
            }
        }
        std::vector<HeaderField> fields;
        dec.decode(block, fields);
        return fields;
    }
};

std::string headerValue(const std::vector<HeaderField>& fields, const std::string& name)
{
    for (const HeaderField& h : fields) {
        if (h.name == name) return h.value;
    }
    return std::string();
}

bool hasHeader(const std::vector<HeaderField>& fields, const std::string& name)
{
    for (const HeaderField& h : fields) {
        if (h.name == name) return true;
    }
    return false;
}

// ============================================================
//  chhota "fake" h2 server — Http2::Client ke behaviour ko
//  (PING echo + WINDOW_UPDATE) test karne ke liye
// ============================================================
class FakeH2Server {
public:
    struct Result {
        bool pingAckSeen = false;
        std::uint64_t pingAckPayload = 0;
        std::size_t connWindow = 0;       // stream 0 par diye gaye WINDOW_UPDATE ka total
        std::size_t streamWindow = 0;     // stream 1 par diye gaye WINDOW_UPDATE ka total
        bool headersSeen = false;
        bool settingsAckSeen = false;
    };

    FakeH2Server(std::uint64_t pingPayload, const std::string& body)
        : pingPayload_(pingPayload), body_(body)
    {
    }

    ~FakeH2Server() { stop(); }

    bool start()
    {
        netInit();
        listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        if (listenFd_ == kNoSock) return false;
        int one = 1;
        ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR,
                     reinterpret_cast<const char*>(&one), sizeof(one));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(0);
        ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) return false;
        if (::listen(listenFd_, 4) != 0) return false;
        socklen_t len = sizeof(addr);
        if (::getsockname(listenFd_, reinterpret_cast<sockaddr*>(&addr), &len) != 0) return false;
        port_ = ntohs(addr.sin_port);
        worker_ = std::thread([this]() { run(); });
        return true;
    }

    int port() const { return port_; }

    void join()
    {
        if (worker_.joinable()) worker_.join();
    }

    void stop()
    {
        if (listenFd_ != kNoSock) {
            closeFd(listenFd_);
            listenFd_ = kNoSock;
        }
        join();
    }

    Result result;

private:
    std::uint64_t pingPayload_ = 0;
    std::string body_;
    sock_t listenFd_ = kNoSock;
    int port_ = 0;
    std::thread worker_;

    void run()
    {
        sock_t fd = ::accept(listenFd_, nullptr, nullptr);
        if (fd == kNoSock) return;
        setTimeouts(fd, 3);

        // preface (24 bytes) padho
        std::string buf;
        char chunk[4096];
        while (buf.size() < kPrefaceSize) {
            const int n = static_cast<int>(::recv(fd, chunk, sizeof(chunk), 0));
            if (n <= 0) { closeFd(fd); return; }
            buf.append(chunk, static_cast<std::size_t>(n));
        }
        buf.erase(0, kPrefaceSize);

        // apni SETTINGS + PING + response (stream 1) bhej do
        std::string wire = makeSettings({}).serialize();
        wire += makePing(pingPayload_, false).serialize();

        Hpack::Encoder enc;
        std::vector<HeaderField> fields;
        fields.emplace_back(":status", "200");
        fields.emplace_back("content-type", "text/plain");
        fields.emplace_back("content-length", std::to_string(body_.size()));
        wire += makeHeaders(1, enc.encode(fields), false).serialize();
        const std::size_t half = body_.size() / 2;
        wire += makeData(1, body_.substr(0, half), false).serialize();
        wire += makeData(1, body_.substr(half), true).serialize();
        if (!sendBytes(fd, wire)) { closeFd(fd); return; }

        // ab client se aane wale frames padho (EOF/timeout tak)
        for (;;) {
            Frame f;
            std::size_t consumed = 0;
            const int rc = parseFrame(buf, f, consumed, kDefaultMaxFrameSize);
            if (rc == 0) {
                const int n = static_cast<int>(::recv(fd, chunk, sizeof(chunk), 0));
                if (n <= 0) break;
                buf.append(chunk, static_cast<std::size_t>(n));
                continue;
            }
            if (rc < 0) break;
            buf.erase(0, consumed);
            switch (f.type) {
            case FramePing:
                if ((f.flags & FlagAck) != 0) {
                    std::uint64_t opaque = 0;
                    if (parsePingPayload(f.payload, opaque)) {
                        result.pingAckSeen = true;
                        result.pingAckPayload = opaque;
                    }
                }
                break;
            case FrameWindowUpdate: {
                std::uint32_t inc = 0;
                if (parseWindowUpdatePayload(f.payload, inc)) {
                    if (f.streamId == 0) result.connWindow += inc;
                    else if (f.streamId == 1) result.streamWindow += inc;
                }
                break;
            }
            case FrameHeaders:
                result.headersSeen = true;
                break;
            case FrameSettings:
                if ((f.flags & FlagAck) != 0) result.settingsAckSeen = true;
                break;
            default:
                break;
            }
        }
        closeFd(fd);
    }
};

} // namespace

NOVA_TEST_MAIN("nova::Http Http2 bugfix2")
{
    // ========================================================
    //  Finding 3: h2 response me Set-Cookie headers aati hain
    // ========================================================
    {
        SessionHarness h([](Http::Request&, Http::Response& res) {
            res.setStatus(200);
            res.setBody("login ok");
            res.setCookie("sid", "abc123");             // bina ':' wali cookie
            res.setCookie("pref", "dark:mode");         // value me ':' — pehle kat jati thi
            res.removeCookie("old");                    // Expires me ':' hote hain
        });
        // wahi cookies ek normal Response se compare karne ke liye
        Http::Response mirror;
        mirror.setCookie("sid", "abc123");
        mirror.setCookie("pref", "dark:mode");
        mirror.removeCookie("old");
        const std::vector<std::string> want = mirror.cookieHeaders();
        NOVA_CHECK_EQ(want.size(), std::size_t(3));

        h.session.feed(preface());
        h.session.feed(makeSettings({}).serialize());
        (void)h.frames();

        Hpack::Encoder enc;
        h.session.feed(makeHeaders(1, enc.encode({{":method", "POST"},
                                                  {":scheme", "http"},
                                                  {":path", "/login"},
                                                  {":authority", "t"}}),
                                   false).serialize());
        h.session.feed(makeData(1, "u=p", true).serialize());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(1));

        const std::vector<Frame> frames = h.frames();
        const std::vector<HeaderField> fields = SessionHarness::decodeBlock(h.decoder, frames, 1);
        NOVA_CHECK_STR_EQ(headerValue(fields, ":status"), std::string("200"));

        std::vector<std::string> got;
        for (const HeaderField& f : fields) {
            if (f.name == "set-cookie") got.push_back(f.value);
        }
        NOVA_CHECK_EQ(got.size(), want.size());       // teeno cookies aayi
        for (std::size_t i = 0; i < got.size() && i < want.size(); ++i) {
            NOVA_CHECK_STR_EQ(got[i], want[i]);       // value poori, kati nahi
        }
        NOVA_CHECK_TRUE(headerValue(fields, "set-cookie").find("sid=abc123") != std::string::npos);
    }

    // ========================================================
    //  Finding 7: HPACK blocks arrival order me decode hote hain
    //  stream 1 ka body pending tha, stream 3 pehle complete hua —
    //  pehle stream 3 ka block pehle decode ho jata tha (shared
    //  dynamic table out of order) -> galat headers.
    // ========================================================
    {
        SessionHarness h([](Http::Request& req, Http::Response& res) {
            res.setStatus(200);
            res.setBody(req.path() + "|" + req.header("x-tag") + "|" + req.body());
        });
        h.session.feed(preface());
        h.session.feed(makeSettings({}).serialize());
        (void)h.frames();

        Hpack::Encoder enc;      // ek hi encoder -> shared dynamic table
        const std::string b1 = enc.encode({{":method", "POST"},
                                           {":scheme", "http"},
                                           {":path", "/one"},
                                           {":authority", "t"},
                                           {"x-tag", "alpha"}});
        const std::string b3 = enc.encode({{":method", "GET"},
                                           {":scheme", "http"},
                                           {":path", "/three"},
                                           {":authority", "t"},
                                           {"x-tag", "beta"}});

        // stream 1: headers aa gaye, body baaki
        h.session.feed(makeHeaders(1, b1, false).serialize());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(0));
        NOVA_CHECK_TRUE(h.frames().empty());
        NOVA_CHECK_FALSE(h.session.failed());

        // stream 3: poora complete (END_STREAM headers par)
        h.session.feed(makeHeaders(3, b3, true).serialize());
        NOVA_CHECK_FALSE(h.session.failed());         // decode out of order nahi hua
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(1));

        std::vector<Frame> frames = h.frames();
        std::vector<HeaderField> fields3 = SessionHarness::decodeBlock(h.decoder, frames, 3);
        NOVA_CHECK_STR_EQ(headerValue(fields3, ":status"), std::string("200"));
        std::string body3;
        for (const Frame& f : frames) {
            if (f.type == FrameData && f.streamId == 3) body3 += f.payload;
        }
        NOVA_CHECK_STR_EQ(body3, std::string("/three|beta|"));

        // ab stream 1 ka body
        h.session.feed(makeData(1, "payload", true).serialize());
        NOVA_CHECK_FALSE(h.session.failed());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(2));
        frames = h.frames();
        std::vector<HeaderField> fields1 = SessionHarness::decodeBlock(h.decoder, frames, 1);
        NOVA_CHECK_STR_EQ(headerValue(fields1, ":status"), std::string("200"));
        std::string body1;
        for (const Frame& f : frames) {
            if (f.type == FrameData && f.streamId == 1) body1 += f.payload;
        }
        NOVA_CHECK_STR_EQ(body1, std::string("/one|alpha|payload"));
    }

    // ========================================================
    //  Finding 9: HEAD / 204 / 304 par fabricated content-length: 0 nahi
    // ========================================================
    {
        SessionHarness h([](Http::Request& req, Http::Response& res) {
            if (req.path() == "/head") {
                res.setStatus(200);
                res.setBody("hello world");            // 11 bytes
            } else if (req.path() == "/204") {
                res.setStatus(204);
                res.setBody("ignored");
            } else {
                res.setStatus(304);
            }
        });
        h.session.feed(preface());
        h.session.feed(makeSettings({}).serialize());
        (void)h.frames();

        Hpack::Encoder enc;
        std::uint32_t sid = 1;
        auto ask = [&](const std::string& method, const std::string& path) {
            const std::string block = enc.encode({{":method", method},
                                                  {":scheme", "http"},
                                                  {":path", path},
                                                  {":authority", "t"}});
            h.session.feed(makeHeaders(sid, block, true).serialize());
            const std::vector<Frame> frames = h.frames();
            const std::vector<HeaderField> fields = SessionHarness::decodeBlock(h.decoder, frames, sid);
            bool endStreamOnHeaders = false;
            std::string body;
            for (const Frame& f : frames) {
                if (f.streamId != sid) continue;
                if (f.type == FrameHeaders && (f.flags & FlagEndStream) != 0) endStreamOnHeaders = true;
                if (f.type == FrameData) body += f.payload;
            }
            ++sid;
            ++sid;                                   // client stream ids odd: 1, 3, 5, 7
            return std::make_tuple(fields, endStreamOnHeaders, body);
        };

        // HEAD: body nahi jati, par content-length wahi (11) rehti hai
        {
            auto r = ask("HEAD", "/head");
            const std::vector<HeaderField>& fields = std::get<0>(r);
            NOVA_CHECK_STR_EQ(headerValue(fields, ":status"), std::string("200"));
            NOVA_CHECK_STR_EQ(headerValue(fields, "content-length"), std::string("11"));
            NOVA_CHECK_TRUE(std::get<1>(r));          // END_STREAM headers par
            NOVA_CHECK_STR_EQ(std::get<2>(r), std::string(""));
        }
        // 204: content-length header bilkul nahi
        {
            auto r = ask("GET", "/204");
            const std::vector<HeaderField>& fields = std::get<0>(r);
            NOVA_CHECK_STR_EQ(headerValue(fields, ":status"), std::string("204"));
            NOVA_CHECK_FALSE(hasHeader(fields, "content-length"));
            NOVA_CHECK_TRUE(std::get<1>(r));
            NOVA_CHECK_STR_EQ(std::get<2>(r), std::string(""));
        }
        // 304: content-length header bilkul nahi
        {
            auto r = ask("GET", "/304");
            const std::vector<HeaderField>& fields = std::get<0>(r);
            NOVA_CHECK_STR_EQ(headerValue(fields, ":status"), std::string("304"));
            NOVA_CHECK_FALSE(hasHeader(fields, "content-length"));
            NOVA_CHECK_TRUE(std::get<1>(r));
        }
        // normal GET par content-length sahi
        {
            auto r = ask("GET", "/head");
            const std::vector<HeaderField>& fields = std::get<0>(r);
            NOVA_CHECK_STR_EQ(headerValue(fields, "content-length"), std::string("11"));
            NOVA_CHECK_STR_EQ(std::get<2>(r), std::string("hello world"));
        }
    }

    // ========================================================
    //  Finding 11: server side limits
    // ========================================================
    {
        // ---- even stream id -> connection error ----
        {
            SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("x"); });
            h.session.feed(preface());
            (void)h.frames();
            Hpack::Encoder enc;
            h.session.feed(makeHeaders(2, enc.encode({{":method", "GET"},
                                                      {":path", "/"},
                                                      {":scheme", "http"}}),
                                       true).serialize());
            NOVA_CHECK_TRUE(h.session.failed());
            NOVA_CHECK_TRUE(h.session.goawaySent());
            NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(0));
        }
        // ---- stream id ghat raha ho -> PROTOCOL_ERROR ----
        {
            SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("x"); });
            h.session.feed(preface());
            (void)h.frames();
            Hpack::Encoder enc;
            h.session.feed(makeHeaders(5, enc.encode({{":method", "GET"},
                                                      {":path", "/a"},
                                                      {":scheme", "http"}}),
                                       true).serialize());
            NOVA_CHECK_FALSE(h.session.failed());
            h.session.feed(makeHeaders(3, enc.encode({{":method", "GET"},
                                                      {":path", "/b"},
                                                      {":scheme", "http"}}),
                                       true).serialize());
            NOVA_CHECK_TRUE(h.session.failed());
        }
        // ---- MAX_CONCURRENT_STREAMS: 100 khule streams, 101va refuse ----
        {
            SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("ok"); });
            h.session.feed(preface());
            (void)h.frames();
            Hpack::Encoder enc;
            const std::string block = enc.encode({{":method", "POST"},
                                                  {":path", "/hold"},
                                                  {":scheme", "http"}});
            for (std::uint32_t i = 0; i < kMaxConcurrentStreams; ++i) {
                const std::uint32_t sid = 1 + i * 2;      // odd ids
                h.session.feed(makeHeaders(sid, block, false).serialize());
            }
            NOVA_CHECK_FALSE(h.session.failed());
            NOVA_CHECK_EQ(h.session.activeStreams(), kMaxConcurrentStreams);
            NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(0));
            (void)h.frames();

            // 101va stream -> RST_STREAM(REFUSED_STREAM), connection zinda rehta hai
            const std::uint32_t extra = 1 + static_cast<std::uint32_t>(kMaxConcurrentStreams) * 2;
            h.session.feed(makeHeaders(extra, block, false).serialize());
            NOVA_CHECK_FALSE(h.session.failed());
            const std::vector<Frame> frames = h.frames();
            bool sawRst = false;
            for (const Frame& f : frames) {
                if (f.type == FrameRstStream && f.streamId == extra) {
                    std::uint32_t code = 0;
                    if (parseRstStreamPayload(f.payload, code)) {
                        sawRst = (code == ErrRefusedStream);
                    }
                }
            }
            NOVA_CHECK_TRUE(sawRst);
            NOVA_CHECK_EQ(h.session.activeStreams(), kMaxConcurrentStreams);

            // ek purana stream complete karo -> response aata hai, HPACK table bhi sync
            h.session.feed(makeData(1, "b", true).serialize());
            NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(1));
            NOVA_CHECK_FALSE(h.session.failed());
        }
        // ---- header block ka cap: 64 KB se bada -> GOAWAY(ENHANCE_YOUR_CALM) ----
        {
            SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("x"); });
            h.session.feed(preface());
            (void)h.frames();
            // HEADERS (END_HEADERS clear) + CONTINUATION tukde, total 64 KB se zyada
            h.session.feed(makeHeaders(1, std::string(16000, 'a'), true, false).serialize());
            NOVA_CHECK_FALSE(h.session.failed());
            for (int i = 0; i < 4 && !h.session.failed(); ++i) {
                Frame cont;
                cont.type = FrameContinuation;
                cont.streamId = 1;
                cont.payload = std::string(16000, 'a');
                h.session.feed(cont.serialize());
            }
            NOVA_CHECK_TRUE(h.session.failed());
            NOVA_CHECK_TRUE(h.session.goawaySent());
            // GOAWAY ka error code ENHANCE_YOUR_CALM hona chahiye
            std::uint32_t lastId = 0;
            std::uint32_t code = 0;
            std::string debug;
            bool sawGoaway = false;
            for (const Frame& f : h.frames()) {
                if (f.type == FrameGoaway && parseGoawayPayload(f.payload, lastId, code, debug)) {
                    sawGoaway = true;
                }
            }
            NOVA_CHECK_TRUE(sawGoaway);
            NOVA_CHECK_EQ(code, static_cast<std::uint32_t>(ErrEnhanceYourCalm));
        }
    }

    // ========================================================
    //  Finding 8 + 11 (client side): PING payload echo aur
    //  DATA consume karne par WINDOW_UPDATE
    // ========================================================
    {
        const std::uint64_t pingValue = 0x0102030405060708ull;
        const std::string body(30000, 'z');            // 2 DATA frames me jayegi
        FakeH2Server fake(pingValue, body);
        NOVA_CHECK_TRUE(fake.start());

        Http2::Client client;
        client.setHost("127.0.0.1").setPort(fake.port()).setTimeout(5000);
        Http2::ClientResponse response;
        const bool ok = client.request("GET", "/ping", "", response);
        fake.join();

        NOVA_CHECK_TRUE(ok);
        NOVA_CHECK_EQ(response.status, 200);
        NOVA_CHECK_EQ(response.body.size(), body.size());

        // Finding 8: PING ACK me wahi 8 bytes echo hote hain
        NOVA_CHECK_TRUE(fake.result.pingAckSeen);
        NOVA_CHECK_EQ(fake.result.pingAckPayload, pingValue);
        // Finding 11: jitna DATA consume kiya utni window wapas di (conn + stream)
        NOVA_CHECK_EQ(fake.result.connWindow, body.size());
        NOVA_CHECK_EQ(fake.result.streamWindow, body.size());
        NOVA_CHECK_TRUE(fake.result.headersSeen);
    }

    // ========================================================
    //  Finding 34: cleanHeaderText control chars hatata hai,
    //  header name me ':' aur ' ' nahi rehne deta
    // ========================================================
    {
        Http::Response res;
        res.setHeader("X-Ctl", std::string("a\x01") + "b\x0b" + "c\x1b" + "d\x7f" + "e\r\nf");
        NOVA_CHECK_STR_EQ(res.header("X-Ctl"), std::string("abcdef"));

        // value me normal space allowed hai
        res.setHeader("X-Space", "a b c");
        NOVA_CHECK_STR_EQ(res.header("X-Space"), std::string("a b c"));

        // naam me ':' aur ' ' nahi bachte (warna header split ho sakta hai)
        res.setHeader("X-Bad:Name", "v1");
        res.setHeader("X Sp", "v2");
        bool sawColonName = false;
        bool sawSpaceName = false;
        for (const auto& h : res.headers()) {
            if (h.first == "X-Bad:Name" || h.first.find(':') != std::string::npos) sawColonName = true;
            if (h.first == "X Sp" || h.first.find(' ') != std::string::npos) sawSpaceName = true;
        }
        NOVA_CHECK_FALSE(sawColonName);
        NOVA_CHECK_FALSE(sawSpaceName);
        NOVA_CHECK_STR_EQ(res.header("X-BadName"), std::string("v1"));
        NOVA_CHECK_STR_EQ(res.header("XSp"), std::string("v2"));

        // toRaw() me koi control char na ho
        const std::string raw = res.toRaw();
        bool control = false;
        for (char c : raw) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (uc < 0x20 && uc != '\r' && uc != '\n') control = true;
            if (uc == 0x7F) control = true;
        }
        NOVA_CHECK_FALSE(control);
        NOVA_CHECK_TRUE(raw.find("X-Bad:Name") == std::string::npos);
    }

    // ========================================================
    //  Finding 12: response padhna band kar dene wala client
    //  slot ko hamesha ke liye pin nahi kar sakta
    // ========================================================
    {
        Router router;
        router.get("/big", [](const Request&, Response& res) {
            res.setBody(std::string(4u * 1024u * 1024u, 'x'));   // 4 MB
        });
        router.get("/small", [](const Request&, Response& res) { res.setBody("ok"); });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(1).setMaxConnections(1);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();
        NOVA_CHECK_TRUE(port > 0);

        // hog: bada response maango par padho mat
        const sock_t hog = dial(port);
        NOVA_CHECK_TRUE(hog != kNoSock);
        NOVA_CHECK_TRUE(sendBytes(hog, "GET /big HTTP/1.1\r\nHost: x\r\n\r\n"));
        std::this_thread::sleep_for(std::chrono::milliseconds(300));

        // write-idle deadline (timeout * 4 = 4s) ke baad slot wapas milna chahiye
        bool freed = false;
        for (int i = 0; i < 12 && !freed; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            const sock_t fresh = dial(port);
            if (fresh == kNoSock) continue;
            if (sendBytes(fresh, "GET /small HTTP/1.1\r\nHost: x\r\n\r\n")) {
                const std::string raw = readAll(fresh);
                if (raw.find("200 OK") != std::string::npos &&
                    raw.find("ok") != std::string::npos) {
                    freed = true;
                }
            }
            closeFd(fresh);
        }
        NOVA_CHECK_TRUE(freed);

        closeFd(hog);
        server.stop();
        server.wait();
    }
}
NOVA_TEST_END()
