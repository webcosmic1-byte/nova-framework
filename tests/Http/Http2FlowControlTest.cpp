// ============================================================
//  nova::Http Http2 flow-control regression tests (bug-report finding 5)
//
//    5a - outbound flow control: server peer ke connection/stream window se
//         aage DATA nahi bhejta, bacha hua body queue rehta hai aur
//         WINDOW_UPDATE par flush hota hai
//    5b - peer ka SETTINGS_INITIAL_WINDOW_SIZE (aur baad me badalne par
//         delta) manta hai
//    5c - peer ka SETTINGS_MAX_FRAME_SIZE manta hai
//    5d - WINDOW_UPDATE increment 0 = PROTOCOL_ERROR (stream 0 -> GOAWAY,
//         stream par -> RST_STREAM)
//    5e - band/unknown stream ka WINDOW_UPDATE ignore hota hai
//    5f - window 2^31-1 se aage -> FLOW_CONTROL_ERROR
// ============================================================

#include <nova/Http/Http2.hpp>
#include <nova/Http/Hpack.hpp>
#include <nova/Test.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

using namespace nova;
using namespace nova::Http;
using nova::Http::Hpack::HeaderField;
using namespace nova::Http::Http2;

namespace {

// ---- in-process ServerSession harness (Http2Test.cpp wala pattern) ----
struct SessionHarness {
    std::string out;
    Http2::ServerSession session;
    Hpack::Decoder decoder;

    explicit SessionHarness(std::function<void(Http::Request&, Http::Response&)> handler)
        : session([this](const std::string& bytes) { out += bytes; }, std::move(handler))
    {
    }

    // maxFrame: peer ne bada MAX_FRAME_SIZE diya ho to usi limit se parse karo
    std::vector<Frame> frames(std::uint32_t maxFrame = kDefaultMaxFrameSize)
    {
        std::vector<Frame> result;
        std::size_t pos = 0;
        for (;;) {
            Frame f;
            std::size_t consumed = 0;
            const int rc = parseFrame(out.substr(pos), f, consumed, maxFrame);
            if (rc != 1) break;
            pos += consumed;
            result.push_back(f);
        }
        out.erase(0, pos);
        return result;
    }

    void preamble()
    {
        session.feed(preface());
        session.feed(makeSettings({}).serialize());
        (void)frames();                     // apna SETTINGS + ACK nikal do
    }
};

// ek stream ke DATA frames ka total payload
std::size_t dataBytes(const std::vector<Frame>& frames, std::uint32_t streamId)
{
    std::size_t total = 0;
    for (const Frame& f : frames) {
        if (f.type == FrameData && f.streamId == streamId) total += f.payload.size();
    }
    return total;
}

bool sawEndStream(const std::vector<Frame>& frames, std::uint32_t streamId)
{
    for (const Frame& f : frames) {
        if (f.streamId != streamId) continue;
        if (f.type == FrameData && (f.flags & FlagEndStream) != 0) return true;
        if (f.type == FrameHeaders && (f.flags & FlagEndStream) != 0) return true;
    }
    return false;
}

std::size_t maxDataFrame(const std::vector<Frame>& frames, std::uint32_t streamId)
{
    std::size_t biggest = 0;
    for (const Frame& f : frames) {
        if (f.type == FrameData && f.streamId == streamId && f.payload.size() > biggest) {
            biggest = f.payload.size();
        }
    }
    return biggest;
}

std::uint32_t goawayCode(const std::vector<Frame>& frames)
{
    for (const Frame& f : frames) {
        if (f.type != FrameGoaway) continue;
        std::uint32_t last = 0;
        std::uint32_t code = 0;
        std::string debug;
        if (parseGoawayPayload(f.payload, last, code, debug)) return code;
    }
    return 0xFFFFFFFFu;
}

bool sawRstStream(const std::vector<Frame>& frames, std::uint32_t streamId, std::uint32_t code)
{
    for (const Frame& f : frames) {
        if (f.type != FrameRstStream || f.streamId != streamId) continue;
        std::uint32_t got = 0;
        if (parseRstStreamPayload(f.payload, got) && got == code) return true;
    }
    return false;
}

// ek GET request bhejo (END_STREAM headers par)
void sendGet(Http2::ServerSession& s, Hpack::Encoder& enc, std::uint32_t streamId,
             const std::string& path)
{
    s.feed(makeHeaders(streamId,
                       enc.encode({{":method", "GET"},
                                   {":scheme", "http"},
                                   {":path", path},
                                   {":authority", "flow.test"}}),
                       true)
               .serialize());
}

} // namespace

NOVA_TEST_MAIN("nova::Http::Http2 flow control")

    // ========================================================
    //  5a. default window (65535): bade response ka sirf utna hissa
    //      jata hai jitna connection + stream window allow kare
    // ========================================================
    {
        const std::string body(100000, 'A');
        SessionHarness h([&body](Http::Request&, Http::Response& res) {
            res.setStatus(200);
            res.setBody(body);
        });
        h.preamble();

        Hpack::Encoder enc;
        sendGet(h.session, enc, 1, "/big");

        std::vector<Frame> got = h.frames();
        std::size_t sent = dataBytes(got, 1);
        NOVA_CHECK_EQ(sent, std::size_t(65535));      // window se zyada nahi
        NOVA_CHECK_FALSE(sawEndStream(got, 1));       // body abhi baaki hai
        NOVA_CHECK_TRUE(maxDataFrame(got, 1) <= kDefaultMaxFrameSize);
        NOVA_CHECK_FALSE(h.session.failed());

        // stream window khali hai -> connection WINDOW_UPDATE akela kuch nahi bhejta
        h.session.feed(makeWindowUpdate(0, 10000).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(0));

        // ab stream window do -> tab jaata hai
        h.session.feed(makeWindowUpdate(1, 10000).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(10000));

        // connection window khul gaya par stream window khali -> phir bhi kuch nahi
        h.session.feed(makeWindowUpdate(0, 65535).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(0));

        // ab stream window bhi khul gaya -> bacha hua 24465 bytes END_STREAM ke saath
        h.session.feed(makeWindowUpdate(1, 65535).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(24465));   // 100000-65535-10000
        NOVA_CHECK_TRUE(sawEndStream(got, 1));        // aakhri DATA par END_STREAM
        NOVA_CHECK_EQ(h.session.activeStreams(), std::size_t(0));
        NOVA_CHECK_FALSE(h.session.failed());
    }

    // ========================================================
    //  5b. peer ka SETTINGS_INITIAL_WINDOW_SIZE chhota -> response
    //      usi window me ruk jata hai (ek shot me poora nahi jaata)
    // ========================================================
    {
        const std::string body(5000, 'B');
        SessionHarness h([&body](Http::Request&, Http::Response& res) {
            res.setStatus(200);
            res.setBody(body);
        });
        h.session.feed(preface());
        h.session.feed(makeSettings({{SettingInitialWindowSize, 1000}}).serialize());
        (void)h.frames();

        Hpack::Encoder enc;
        sendGet(h.session, enc, 1, "/small-window");

        std::vector<Frame> got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(1000));   // peer ki window
        NOVA_CHECK_TRUE(maxDataFrame(got, 1) <= 1000);
        NOVA_CHECK_FALSE(sawEndStream(got, 1));

        // stream WINDOW_UPDATE -> agla hissa
        h.session.feed(makeWindowUpdate(1, 2000).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(2000));

        // baaki bacha hua
        h.session.feed(makeWindowUpdate(1, 4000).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(2000));
        NOVA_CHECK_TRUE(sawEndStream(got, 1));
        NOVA_CHECK_FALSE(h.session.failed());
    }

    // ========================================================
    //  5b-2. SETTINGS_INITIAL_WINDOW_SIZE baad me badla -> khuli
    //        stream ka window delta se adjust hota hai (RFC 7540 §6.9.2)
    // ========================================================
    {
        const std::string body(6000, 'C');
        SessionHarness h([&body](Http::Request&, Http::Response& res) {
            res.setStatus(200);
            res.setBody(body);
        });
        h.session.feed(preface());
        h.session.feed(makeSettings({{SettingInitialWindowSize, 1000}}).serialize());
        (void)h.frames();

        Hpack::Encoder enc;
        sendGet(h.session, enc, 1, "/delta");

        std::vector<Frame> got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(1000));

        // window +2000 (delta) -> 2000 aur jaate hain
        h.session.feed(makeSettings({{SettingInitialWindowSize, 3000}}).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(2000));
        NOVA_CHECK_FALSE(sawEndStream(got, 1));

        // window ghataya (delta -2500) -> negative window, kuch nahi jaata
        h.session.feed(makeSettings({{SettingInitialWindowSize, 500}}).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(0));
        NOVA_CHECK_FALSE(h.session.failed());

        // ab stream WINDOW_UPDATE se hi khulega: -2500 + 5500 = 3000
        h.session.feed(makeWindowUpdate(1, 5500).serialize());
        got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(3000));
        NOVA_CHECK_TRUE(sawEndStream(got, 1));        // 1000 + 2000 + 3000 = 6000
        NOVA_CHECK_FALSE(h.session.failed());
    }

    // ========================================================
    //  5c. peer ka SETTINGS_MAX_FRAME_SIZE manta hai
    // ========================================================
    {
        const std::string body(40000, 'D');
        SessionHarness h([&body](Http::Request&, Http::Response& res) {
            res.setStatus(200);
            res.setBody(body);
        });
        h.session.feed(preface());
        h.session.feed(makeSettings({{SettingMaxFrameSize, 32768}}).serialize());
        (void)h.frames();

        Hpack::Encoder enc;
        sendGet(h.session, enc, 1, "/maxframe");

        // server 32768-byte frame bhejta hai -> usi limit se parse karo
        std::vector<Frame> got = h.frames(32768);
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(40000));
        NOVA_CHECK_EQ(maxDataFrame(got, 1), std::size_t(32768));
        NOVA_CHECK_TRUE(sawEndStream(got, 1));

        std::size_t dataFrames = 0;
        for (const Frame& f : got) {
            if (f.type == FrameData && f.streamId == 1) ++dataFrames;
        }
        NOVA_CHECK_EQ(dataFrames, std::size_t(2));    // 32768 + 7232
        NOVA_CHECK_FALSE(h.session.failed());
    }

    // ========================================================
    //  5d. WINDOW_UPDATE increment 0
    // ========================================================
    {
        // connection (stream 0) -> GOAWAY PROTOCOL_ERROR
        SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("ok"); });
        h.preamble();
        h.session.feed(makeWindowUpdate(0, 0).serialize());
        NOVA_CHECK_TRUE(h.session.failed());
        NOVA_CHECK_TRUE(h.session.goawaySent());
        const std::vector<Frame> got = h.frames();
        NOVA_CHECK_EQ(goawayCode(got), std::uint32_t(ErrProtocolError));

        // stream par -> RST_STREAM(PROTOCOL_ERROR), connection zinda
        SessionHarness s([](Http::Request&, Http::Response& res) { res.setBody("ok"); });
        s.preamble();
        Hpack::Encoder enc;
        // stream 1 khula hai (headers aaye, body baaki)
        s.session.feed(makeHeaders(1,
                                   enc.encode({{":method", "POST"},
                                               {":scheme", "http"},
                                               {":path", "/upload"},
                                               {":authority", "flow.test"}}),
                                   false)
                           .serialize());
        (void)s.frames();
        s.session.feed(makeWindowUpdate(1, 0).serialize());
        NOVA_CHECK_FALSE(s.session.failed());
        const std::vector<Frame> frames = s.frames();
        NOVA_CHECK_TRUE(sawRstStream(frames, 1, ErrProtocolError));
        NOVA_CHECK_EQ(goawayCode(frames), std::uint32_t(0xFFFFFFFFu));   // koi GOAWAY nahi
    }

    // ========================================================
    //  5e. band/unknown stream ka WINDOW_UPDATE ignore hota hai
    // ========================================================
    {
        SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("ok"); });
        h.preamble();
        Hpack::Encoder enc;
        sendGet(h.session, enc, 1, "/done");
        (void)h.frames();                             // response poora chala gaya

        h.session.feed(makeWindowUpdate(1, 1000).serialize());   // band stream
        NOVA_CHECK_TRUE(h.frames().empty());
        NOVA_CHECK_FALSE(h.session.failed());

        h.session.feed(makeWindowUpdate(9, 4096).serialize());   // unknown stream
        NOVA_CHECK_TRUE(h.frames().empty());
        NOVA_CHECK_FALSE(h.session.failed());

        // session abhi bhi kaam karta hai
        sendGet(h.session, enc, 3, "/after");
        const std::vector<Frame> got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 3), std::size_t(2));
        NOVA_CHECK_TRUE(sawEndStream(got, 3));
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(2));
    }

    // ========================================================
    //  5f. window 2^31-1 se aage -> FLOW_CONTROL_ERROR
    // ========================================================
    {
        // connection window
        SessionHarness h([](Http::Request&, Http::Response& res) { res.setBody("ok"); });
        h.preamble();
        h.session.feed(makeWindowUpdate(0, 0x7FFFFFFFu).serialize());
        NOVA_CHECK_TRUE(h.session.failed());
        NOVA_CHECK_EQ(goawayCode(h.frames()), std::uint32_t(ErrFlowControlError));

        // stream window
        SessionHarness s([](Http::Request&, Http::Response& res) { res.setBody("ok"); });
        s.preamble();
        Hpack::Encoder enc;
        s.session.feed(makeHeaders(1,
                                   enc.encode({{":method", "POST"},
                                               {":scheme", "http"},
                                               {":path", "/upload"},
                                               {":authority", "flow.test"}}),
                                   false)
                           .serialize());
        (void)s.frames();
        s.session.feed(makeWindowUpdate(1, 0x7FFFFFFFu).serialize());
        NOVA_CHECK_FALSE(s.session.failed());
        NOVA_CHECK_TRUE(sawRstStream(s.frames(), 1, ErrFlowControlError));
    }

    // ========================================================
    //  5g. chhota response (window me fit) ek hi shot me poora jata hai
    //      — pehle jaisa behaviour, koi regression nahi
    // ========================================================
    {
        SessionHarness h([](Http::Request&, Http::Response& res) {
            res.setStatus(200);
            res.setBody("hello flow");
        });
        h.preamble();
        Hpack::Encoder enc;
        sendGet(h.session, enc, 1, "/hello");
        const std::vector<Frame> got = h.frames();
        NOVA_CHECK_EQ(dataBytes(got, 1), std::size_t(10));
        NOVA_CHECK_TRUE(sawEndStream(got, 1));
        NOVA_CHECK_EQ(h.session.activeStreams(), std::size_t(0));
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(1));
        NOVA_CHECK_FALSE(h.session.failed());
    }

NOVA_TEST_END()
