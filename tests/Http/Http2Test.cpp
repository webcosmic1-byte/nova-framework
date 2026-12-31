// ============================================================
//  nova::Http::Hpack + Http2 self-check
//  (RFC 7541 vectors, frame codec, h2c server on a real socket)
// ============================================================

#include <nova/Http/Http2.hpp>
#include <nova/Http/Hpack.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Test.hpp>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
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

// hex string -> bytes (RFC ke vectors likhne ke liye)
std::string fromHex(const std::string& hex)
{
    std::string out;
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
        const int hi = std::stoi(hex.substr(i, 1), nullptr, 16);
        const int lo = std::stoi(hex.substr(i + 1, 1), nullptr, 16);
        out.push_back(static_cast<char>((hi << 4) | lo));
    }
    return out;
}

// ---- chhota raw socket client (tests ke liye) ----
class RawSocket {
public:
#if defined(_WIN32)
    using SocketHandle = SOCKET;
    static constexpr SocketHandle InvalidSocket = INVALID_SOCKET;
#else
    using SocketHandle = int;
    static constexpr SocketHandle InvalidSocket = -1;
#endif

    ~RawSocket() { close(); }

    bool connectTo(int port)
    {
#if defined(_WIN32)
        WSADATA wsa;
        if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
        fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ == InvalidSocket) return false;

        const DWORD timeoutMs = 5000;
        ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO,
                     reinterpret_cast<const char*>(&timeoutMs),
                     static_cast<int>(sizeof(timeoutMs)));
#else
        fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ == InvalidSocket) return false;

        timeval tv;
        tv.tv_sec = 5;
        tv.tv_usec = 0;
        ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO,
                     reinterpret_cast<const char*>(&tv), sizeof(tv));
#endif

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<unsigned short>(port));
        ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (::connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            close();
            return false;
        }
        return true;
    }

    bool send(const std::string& bytes)
    {
        std::size_t off = 0;
        while (off < bytes.size()) {
            const int n = static_cast<int>(
                ::send(fd_, bytes.data() + off, static_cast<int>(bytes.size() - off), 0));
            if (n <= 0) return false;
            off += static_cast<std::size_t>(n);
        }
        return true;
    }

    // ek frame padho (9-byte header + payload). false = timeout / band.
    bool readFrame(Frame& out)
    {
        std::string head;
        if (!readExact(head, 9)) return false;
        FrameHeader header;
        if (!decodeFrameHeader(head.data(), head.size(), header)) return false;
        out.type = header.type;
        out.flags = header.flags;
        out.streamId = header.streamId;
        out.payload.clear();
        if (header.length > 0) {
            std::string body;
            if (!readExact(body, header.length)) return false;
            out.payload = body;
        }
        return true;
    }

    std::string readAll()
    {
        std::string out = buf_;
        buf_.clear();
        char buffer[4096];
        for (;;) {
            const int n = static_cast<int>(::recv(fd_, buffer, sizeof(buffer), 0));
            if (n <= 0) break;
            out.append(buffer, static_cast<std::size_t>(n));
        }
        return out;
    }

    void close()
    {
        if (fd_ == InvalidSocket) return;
#if defined(_WIN32)
        ::closesocket(fd_);
#else
        ::close(fd_);
#endif
        fd_ = InvalidSocket;
    }

private:
    // buffer me pehle se jo pada hai wo use karo, phir socket se padho
    // (ek recv me kai frames aa sakte hain — discard nahi hone chahiye)
    bool readExact(std::string& out, std::size_t count)
    {
        char buffer[4096];
        while (buf_.size() < count) {
            const int n = static_cast<int>(::recv(fd_, buffer, sizeof(buffer), 0));
            if (n <= 0) return false;
            buf_.append(buffer, static_cast<std::size_t>(n));
        }
        out = buf_.substr(0, count);
        buf_.erase(0, count);
        return true;
    }

    SocketHandle fd_ = InvalidSocket;
    std::string buf_;
};

// in-process ServerSession ke liye ek helper: emit bytes ko buffer me jama karta hai
struct SessionHarness {
    std::string out;
    Http2::ServerSession session;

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

} // namespace

NOVA_TEST_MAIN("nova::Http::Hpack + Http2")
{
    // ========================================================
    //  1. HPACK integers (RFC 7541 §5.1 + Appendix C.1)
    // ========================================================
    {
        const std::string ten = Http::Hpack::encodeInteger(10, 5, 0x00);
        NOVA_CHECK_STR_EQ(ten, std::string(1, static_cast<char>(0x0a)));

        const std::string big = Http::Hpack::encodeInteger(1337, 5, 0x00);
        NOVA_CHECK_STR_EQ(big, fromHex("1f9a0a"));

        const std::string octet = Http::Hpack::encodeInteger(42, 8, 0x00);
        NOVA_CHECK_STR_EQ(octet, std::string(1, static_cast<char>(0x2a)));

        std::size_t pos = 0;
        std::uint64_t value = 0;
        NOVA_CHECK_TRUE(Http::Hpack::decodeInteger(big, pos, 5, value));
        NOVA_CHECK_EQ(value, std::uint64_t(1337));
        NOVA_CHECK_EQ(pos, std::size_t(3));

        // truncated continuation -> false
        const std::string truncated = fromHex("1f9a");
        pos = 0;
        NOVA_CHECK_FALSE(Http::Hpack::decodeInteger(truncated, pos, 5, value));

        // bad prefix width
        pos = 0;
        NOVA_CHECK_FALSE(Http::Hpack::decodeInteger(ten, pos, 0, value));

        // 8-bit prefix bade value ke saath
        const std::string wide = Http::Hpack::encodeInteger(5000, 8, 0x00);
        pos = 0;
        NOVA_CHECK_TRUE(Http::Hpack::decodeInteger(wide, pos, 8, value));
        NOVA_CHECK_EQ(value, std::uint64_t(5000));
    }

    // ========================================================
    //  2. HPACK Huffman (RFC 7541 Appendix B)
    // ========================================================
    {
        // C.4.1 me "www.example.com" ka Huffman encoding
        std::string decoded;
        NOVA_CHECK_TRUE(Http::Hpack::huffmanDecode(fromHex("f1e3c2e5f23a6ba0ab90f4ff"), decoded));
        NOVA_CHECK_STR_EQ(decoded, std::string("www.example.com"));

        // "no-cache" (C.4.2)
        NOVA_CHECK_TRUE(Http::Hpack::huffmanDecode(fromHex("a8eb10649cbf"), decoded));
        NOVA_CHECK_STR_EQ(decoded, std::string("no-cache"));

        // round-trip: ASCII + binary
        const std::string samples[] = {"", "a", "hello world", "www.example.com",
                                       "/index.html?x=1&y=2", std::string("\x00\x01\xff\x7f")};
        for (const std::string& s : samples) {
            const std::string encoded = Http::Hpack::huffmanEncode(s);
            NOVA_CHECK_EQ(encoded.size(), Http::Hpack::huffmanEncodedLength(s));
            NOVA_CHECK_TRUE(Http::Hpack::huffmanDecode(encoded, decoded));
            NOVA_CHECK_STR_EQ(decoded, s);
        }

        // '0' (0x30) ka code 00000 (5 bits) — sab zeros, pad nahi ho sakta
        // pad = saare 1 bits; ek 0 bit padding galat hai
        const std::string badPad = fromHex("0000");
        NOVA_CHECK_FALSE(Http::Hpack::huffmanDecode(badPad, decoded));
    }

    // ========================================================
    //  3. static table (RFC 7541 Appendix A)
    // ========================================================
    {
        NOVA_CHECK_EQ(Http::Hpack::staticTableSize(), std::size_t(61));
        HeaderField f;
        NOVA_CHECK_TRUE(Http::Hpack::staticEntry(2, f));
        NOVA_CHECK_STR_EQ(f.name, std::string(":method"));
        NOVA_CHECK_STR_EQ(f.value, std::string("GET"));
        NOVA_CHECK_TRUE(Http::Hpack::staticEntry(16, f));
        NOVA_CHECK_STR_EQ(f.value, std::string("gzip, deflate"));
        NOVA_CHECK_TRUE(Http::Hpack::staticEntry(61, f));
        NOVA_CHECK_STR_EQ(f.name, std::string("www-authenticate"));
        NOVA_CHECK_TRUE(Http::Hpack::staticEntry(38, f));
        NOVA_CHECK_STR_EQ(f.name, std::string("host"));
        NOVA_CHECK_FALSE(Http::Hpack::staticEntry(0, f));
        NOVA_CHECK_FALSE(Http::Hpack::staticEntry(62, f));
    }

    // ========================================================
    //  4. RFC 7541 Appendix C vectors
    // ========================================================
    {
        // C.2.1 — literal with incremental indexing
        Http::Hpack::Decoder dec;
        std::vector<HeaderField> fields;
        NOVA_CHECK_TRUE(dec.decode(fromHex("400a637573746f6d2d6b65790d637573746f6d2d686561646572"), fields));
        NOVA_CHECK_EQ(fields.size(), std::size_t(1));
        NOVA_CHECK_STR_EQ(fields[0].name, std::string("custom-key"));
        NOVA_CHECK_STR_EQ(fields[0].value, std::string("custom-header"));
        NOVA_CHECK_EQ(dec.entryCount(), std::size_t(1));
        NOVA_CHECK_EQ(dec.tableSize(), std::size_t(55));   // 10 + 13 + 32

        // C.2.2 — literal without indexing: table me nahi jata
        Http::Hpack::Decoder dec2;
        NOVA_CHECK_TRUE(dec2.decode(fromHex("040c2f73616d706c652f70617468"), fields));
        NOVA_CHECK_EQ(fields.size(), std::size_t(1));
        NOVA_CHECK_STR_EQ(fields[0].name, std::string(":path"));
        NOVA_CHECK_STR_EQ(fields[0].value, std::string("/sample/path"));
        NOVA_CHECK_EQ(dec2.entryCount(), std::size_t(0));

        // C.4.1 — pehla request, poori tarah indexed + Huffman
        Http::Hpack::Decoder dec3;
        NOVA_CHECK_TRUE(dec3.decode(fromHex("828684418cf1e3c2e5f23a6ba0ab90f4ff"), fields));
        NOVA_CHECK_EQ(fields.size(), std::size_t(4));
        NOVA_CHECK_STR_EQ(fields[0].name, std::string(":method"));
        NOVA_CHECK_STR_EQ(fields[0].value, std::string("GET"));
        NOVA_CHECK_STR_EQ(fields[1].value, std::string("http"));
        NOVA_CHECK_STR_EQ(fields[2].value, std::string("/"));
        NOVA_CHECK_STR_EQ(fields[3].name, std::string(":authority"));
        NOVA_CHECK_STR_EQ(fields[3].value, std::string("www.example.com"));
        NOVA_CHECK_EQ(dec3.entryCount(), std::size_t(1));

        // C.4.2 — wahi context, ab "cache-control: no-cache" dynamic table se
        NOVA_CHECK_TRUE(dec3.decode(fromHex("828684be5886a8eb10649cbf"), fields));
        NOVA_CHECK_EQ(fields.size(), std::size_t(5));
        NOVA_CHECK_STR_EQ(fields[4].name, std::string("cache-control"));
        NOVA_CHECK_STR_EQ(fields[4].value, std::string("no-cache"));

        // C.4.3 — teesra request, naya path + custom header
        NOVA_CHECK_TRUE(dec3.decode(fromHex("828785bf408825a849e95ba97d7f8925a849e95bb8e8b4bf"), fields));
        NOVA_CHECK_EQ(fields.size(), std::size_t(5));
        NOVA_CHECK_STR_EQ(fields[2].value, std::string("/index.html"));
        NOVA_CHECK_STR_EQ(fields[4].name, std::string("custom-key"));
        NOVA_CHECK_STR_EQ(fields[4].value, std::string("custom-value"));

        // galat block: index 0
        NOVA_CHECK_FALSE(dec3.decode(fromHex("80"), fields));
    }

    // ========================================================
    //  5. Encoder / Decoder round-trip + dynamic table
    // ========================================================
    {
        Http::Hpack::Encoder enc;
        Http::Hpack::Decoder dec;
        const std::vector<HeaderField> headers = {
            {":method", "GET"},
            {":scheme", "http"},
            {":path", "/api/users"},
            {":authority", "example.com"},
            {"accept", "application/json"},
            {"user-agent", "nova-test/1.0"},
            {"x-custom", "value-1"},
        };
        const std::string block = enc.encode(headers);
        std::vector<HeaderField> out;
        NOVA_CHECK_TRUE(dec.decode(block, out));
        NOVA_CHECK_EQ(out.size(), headers.size());
        for (std::size_t i = 0; i < headers.size() && i < out.size(); ++i) {
            NOVA_CHECK_STR_EQ(out[i].name, headers[i].name);
            NOVA_CHECK_STR_EQ(out[i].value, headers[i].value);
        }

        // doosri baar wahi list -> chhota block (dynamic table se indexed)
        const std::string block2 = enc.encode(headers);
        NOVA_CHECK_TRUE(block2.size() < block.size());
        NOVA_CHECK_TRUE(dec.decode(block2, out));
        NOVA_CHECK_EQ(out.size(), headers.size());
        NOVA_CHECK_STR_EQ(out[2].value, std::string("/api/users"));

        // Huffman encode bhi decode ho jata hai
        Http::Hpack::Encoder huff;
        huff.setHuffman(true);
        Http::Hpack::Decoder hdec;
        const std::string hblock = huff.encode({{"x-huff", "www.example.com"}});
        NOVA_CHECK_TRUE(hdec.decode(hblock, out));
        NOVA_CHECK_EQ(out.size(), std::size_t(1));
        NOVA_CHECK_STR_EQ(out[0].value, std::string("www.example.com"));

        // NeverIndexed / WithoutIndexing: dynamic table nahi badalti
        Http::Hpack::Encoder plain;
        Http::Hpack::Decoder pdec;
        const std::string noIndex =
            plain.encodeField("x-secret", "hunter2", Http::Hpack::Indexing::NeverIndexed);
        NOVA_CHECK_EQ(plain.entryCount(), std::size_t(0));
        NOVA_CHECK_TRUE(pdec.decode(noIndex, out));
        NOVA_CHECK_STR_EQ(out[0].name, std::string("x-secret"));
        NOVA_CHECK_STR_EQ(out[0].value, std::string("hunter2"));
        NOVA_CHECK_EQ(pdec.entryCount(), std::size_t(0));

        const std::string withoutIndex =
            plain.encodeField("x-plain", "abc", Http::Hpack::Indexing::WithoutIndexing);
        NOVA_CHECK_EQ(plain.entryCount(), std::size_t(0));
        NOVA_CHECK_TRUE(pdec.decode(withoutIndex, out));
        NOVA_CHECK_STR_EQ(out[0].value, std::string("abc"));
        NOVA_CHECK_EQ(pdec.entryCount(), std::size_t(0));
    }

    // ========================================================
    //  6. dynamic table size limit + eviction
    // ========================================================
    {
        Http::Hpack::Encoder enc(128);
        Http::Hpack::Decoder dec(128);
        std::vector<HeaderField> out;
        for (int i = 0; i < 10; ++i) {
            const std::string name = "x-key-" + std::to_string(i);
            const std::string value = "value-" + std::to_string(i);
            NOVA_CHECK_TRUE(dec.decode(enc.encodeField(name, value), out));
            NOVA_CHECK_STR_EQ(out[0].value, value);
        }
        NOVA_CHECK_TRUE(enc.tableSize() <= enc.maxTableSize());
        NOVA_CHECK_TRUE(dec.tableSize() <= dec.maxTableSize());
        NOVA_CHECK_EQ(enc.tableSize(), dec.tableSize());
        NOVA_CHECK_EQ(enc.entryCount(), dec.entryCount());

        // limit 0 -> koi entry nahi
        Http::Hpack::Encoder zero(0);
        Http::Hpack::Decoder zdec(0);
        NOVA_CHECK_TRUE(zdec.decode(zero.encodeField("a", "b"), out));
        NOVA_CHECK_STR_EQ(out[0].value, std::string("b"));
        NOVA_CHECK_EQ(zero.entryCount(), std::size_t(0));
        NOVA_CHECK_EQ(zdec.entryCount(), std::size_t(0));

        // dynamic table size update (RFC 7541 §6.3)
        Http::Hpack::Encoder upd(4096);
        Http::Hpack::Decoder udec(4096);
        const std::string updBlock =
            upd.encodeSizeUpdate(64) + upd.encodeField("x-one", "1");
        NOVA_CHECK_EQ(upd.maxTableSize(), std::size_t(64));
        NOVA_CHECK_TRUE(udec.decode(updBlock, out));
        NOVA_CHECK_STR_EQ(out[0].value, std::string("1"));
        NOVA_CHECK_EQ(udec.maxTableSize(), std::size_t(64));

        // size update field ke baad -> galat
        const std::string badOrder =
            upd.encodeField("x-two", "2", Http::Hpack::Indexing::WithoutIndexing) +
            Http::Hpack::encodeInteger(32, 5, 0x20);
        NOVA_CHECK_FALSE(udec.decode(badOrder, out));
    }

    // ========================================================
    //  7. frame codec
    // ========================================================
    {
        // 9-byte header
        const std::string header = encodeFrameHeader(16, FrameSettings, FlagAck, 0);
        NOVA_CHECK_EQ(header.size(), std::size_t(9));
        NOVA_CHECK_STR_EQ(header, fromHex("000010040100000000"));
        FrameHeader decoded;
        NOVA_CHECK_TRUE(decodeFrameHeader(header.data(), header.size(), decoded));
        NOVA_CHECK_EQ(decoded.length, std::uint32_t(16));
        NOVA_CHECK_EQ(static_cast<int>(decoded.type), static_cast<int>(FrameSettings));
        NOVA_CHECK_EQ(static_cast<int>(decoded.flags), static_cast<int>(FlagAck));
        NOVA_CHECK_EQ(decoded.streamId, std::uint32_t(0));
        NOVA_CHECK_FALSE(decodeFrameHeader(header.data(), 5, decoded));

        // stream id ka R bit ignore hota hai
        FrameHeader withR;
        NOVA_CHECK_TRUE(decodeFrameHeader(fromHex("000000010000000003").data(), 9, withR));
        NOVA_CHECK_EQ(withR.streamId, std::uint32_t(3));

        // frame round-trip
        const Frame settings = makeSettings({{SettingMaxFrameSize, 16384},
                                             {SettingInitialWindowSize, 65535}});
        NOVA_CHECK_EQ(settings.payload.size(), std::size_t(12));
        const std::string wire = settings.serialize();
        Frame parsed;
        std::size_t consumed = 0;
        NOVA_CHECK_EQ(parseFrame(wire, parsed, consumed), 1);
        NOVA_CHECK_EQ(consumed, wire.size());
        NOVA_CHECK_EQ(static_cast<int>(parsed.type), static_cast<int>(FrameSettings));
        std::vector<std::pair<std::uint16_t, std::uint32_t>> list;
        NOVA_CHECK_TRUE(parseSettingsPayload(parsed.payload, list));
        NOVA_CHECK_EQ(list.size(), std::size_t(2));
        NOVA_CHECK_EQ(list[0].first, std::uint16_t(SettingMaxFrameSize));
        NOVA_CHECK_EQ(list[0].second, std::uint32_t(16384));
        NOVA_CHECK_EQ(list[1].second, std::uint32_t(65535));

        // adhoora buffer -> 0
        NOVA_CHECK_EQ(parseFrame(wire.substr(0, 9), parsed, consumed), 0);
        NOVA_CHECK_EQ(parseFrame(wire.substr(0, 4), parsed, consumed), 0);

        // max frame size se bada -> -1
        Frame huge;
        huge.type = FrameData;
        huge.streamId = 1;
        huge.payload = std::string(20000, 'x');
        NOVA_CHECK_EQ(parseFrame(huge.serialize(), parsed, consumed), -1);

        // SETTINGS ACK / PING / PING ACK / GOAWAY / WINDOW_UPDATE / RST_STREAM
        NOVA_CHECK_EQ(makeSettingsAck().payload.size(), std::size_t(0));
        NOVA_CHECK_EQ(static_cast<int>(makeSettingsAck().flags), static_cast<int>(FlagAck));

        const Frame ping = makePing(0x0102030405060708ull, false);
        std::uint64_t opaque = 0;
        NOVA_CHECK_TRUE(parsePingPayload(ping.payload, opaque));
        NOVA_CHECK_EQ(opaque, std::uint64_t(0x0102030405060708ull));
        NOVA_CHECK_EQ(makePing(7, true).flags, FlagAck);

        const Frame goaway = makeGoaway(5, ErrProtocolError, "bye");
        std::uint32_t last = 0;
        std::uint32_t code = 0;
        std::string debug;
        NOVA_CHECK_TRUE(parseGoawayPayload(goaway.payload, last, code, debug));
        NOVA_CHECK_EQ(last, std::uint32_t(5));
        NOVA_CHECK_EQ(code, std::uint32_t(ErrProtocolError));
        NOVA_CHECK_STR_EQ(debug, std::string("bye"));

        std::uint32_t increment = 0;
        NOVA_CHECK_TRUE(parseWindowUpdatePayload(makeWindowUpdate(1, 1024).payload, increment));
        NOVA_CHECK_EQ(increment, std::uint32_t(1024));
        NOVA_CHECK_FALSE(parseWindowUpdatePayload("abc", increment));

        std::uint32_t errCode = 0;
        NOVA_CHECK_TRUE(parseRstStreamPayload(makeRstStream(3, ErrCancel).payload, errCode));
        NOVA_CHECK_EQ(errCode, std::uint32_t(ErrCancel));
        NOVA_CHECK_EQ(makeRstStream(3, ErrCancel).streamId, std::uint32_t(3));

        // PRIORITY
        std::uint32_t dep = 0;
        std::uint8_t weight = 0;
        bool exclusive = false;
        NOVA_CHECK_TRUE(parsePriorityPayload(makePriority(3, 1, 15, true).payload, dep, weight, exclusive));
        NOVA_CHECK_EQ(dep, std::uint32_t(1));
        NOVA_CHECK_EQ(static_cast<int>(weight), 15);
        NOVA_CHECK_TRUE(exclusive);

        // DATA with padding
        Frame data = makeData(1, "hello", true);
        data.flags |= FlagPadded;
        data.payload = std::string(1, static_cast<char>(3)) + "hello" + std::string(3, '\0');
        std::string bodyOut;
        NOVA_CHECK_TRUE(parseDataPayload(data, bodyOut));
        NOVA_CHECK_STR_EQ(bodyOut, std::string("hello"));
        NOVA_CHECK_TRUE((data.flags & FlagEndStream) != 0);

        // DATA with padding > payload -> false
        Frame badPad = makeData(1, "", false);
        badPad.flags |= FlagPadded;
        badPad.payload = std::string(1, static_cast<char>(9));
        NOVA_CHECK_FALSE(parseDataPayload(badPad, bodyOut));

        // HEADERS with padding + priority
        Frame headers = makeHeaders(1, fromHex("828684"), true);
        headers.flags |= FlagPadded | FlagPriority;
        headers.payload = std::string(1, static_cast<char>(2)) + fromHex("00000001") + " " +
                          fromHex("828684") + std::string(2, '\0');
        std::string block;
        bool hasPriority = false;
        NOVA_CHECK_TRUE(parseHeadersPayload(headers, block, &hasPriority));
        NOVA_CHECK_TRUE(hasPriority);
        NOVA_CHECK_STR_EQ(block, fromHex("828684"));

        // plain HEADERS
        Frame plainHeaders = makeHeaders(1, "abc", false);
        NOVA_CHECK_TRUE(parseHeadersPayload(plainHeaders, block, &hasPriority));
        NOVA_CHECK_FALSE(hasPriority);
        NOVA_CHECK_STR_EQ(block, std::string("abc"));
        NOVA_CHECK_TRUE((plainHeaders.flags & FlagEndHeaders) != 0);

        // priority flag par 5 byte se kam payload -> false
        Frame shortPrio = makeHeaders(1, "x", false);
        shortPrio.flags |= FlagPriority;
        NOVA_CHECK_FALSE(parseHeadersPayload(shortPrio, block));
    }

    // ========================================================
    //  8. ServerSession (transport ke bina)
    // ========================================================
    {
        SessionHarness h([](Http::Request& req, Http::Response& res) {
            res.setStatus(200);
            res.setHeader("Content-Type", "text/plain");
            res.setBody("echo:" + req.method() + " " + req.path() + " " + req.body());
        });

        h.session.feed(preface());
        NOVA_CHECK_TRUE(h.session.prefaceSeen());
        std::vector<Frame> frames = h.frames();
        NOVA_CHECK_EQ(frames.size(), std::size_t(1));
        NOVA_CHECK_EQ(static_cast<int>(frames[0].type), static_cast<int>(FrameSettings));
        NOVA_CHECK_EQ(frames[0].streamId, std::uint32_t(0));

        // client ka SETTINGS -> ACK
        h.session.feed(makeSettings({{SettingInitialWindowSize, 65535}}).serialize());
        frames = h.frames();
        NOVA_CHECK_EQ(frames.size(), std::size_t(1));
        NOVA_CHECK_EQ(static_cast<int>(frames[0].type), static_cast<int>(FrameSettings));
        NOVA_CHECK_EQ(static_cast<int>(frames[0].flags), static_cast<int>(FlagAck));
        NOVA_CHECK_EQ(h.session.peerSetting(SettingInitialWindowSize), std::uint32_t(65535));

        // PING -> PING ACK wahi 8 bytes
        h.session.feed(makePing(0xAABBCCDDEEFF0011ull, false).serialize());
        frames = h.frames();
        NOVA_CHECK_EQ(frames.size(), std::size_t(1));
        NOVA_CHECK_EQ(static_cast<int>(frames[0].type), static_cast<int>(FramePing));
        NOVA_CHECK_EQ(static_cast<int>(frames[0].flags), static_cast<int>(FlagAck));
        std::uint64_t echoed = 0;
        NOVA_CHECK_TRUE(parsePingPayload(frames[0].payload, echoed));
        NOVA_CHECK_EQ(echoed, std::uint64_t(0xAABBCCDDEEFF0011ull));

        // request: HEADERS (END_HEADERS, body ke liye END_STREAM nahi) + DATA (END_STREAM)
        Http::Hpack::Encoder enc;
        const std::string block = enc.encode({{":method", "POST"},
                                             {":scheme", "http"},
                                             {":path", "/echo"},
                                             {":authority", "test.local"},
                                             {"content-type", "text/plain"}});
        h.session.feed(makeHeaders(1, block, false).serialize());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(0));   // body ka wait
        NOVA_CHECK_TRUE(h.frames().empty());

        h.session.feed(makeData(1, "ping", true).serialize());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(1));
        frames = h.frames();
        // WINDOW_UPDATE (conn + stream) + HEADERS + DATA
        bool sawWindowConn = false;
        bool sawWindowStream = false;
        bool sawHeaders = false;
        bool sawData = false;
        std::string respBlock;
        std::string respBody;
        for (const Frame& f : frames) {
            if (f.type == FrameWindowUpdate && f.streamId == 0) sawWindowConn = true;
            if (f.type == FrameWindowUpdate && f.streamId == 1) sawWindowStream = true;
            if (f.type == FrameHeaders && f.streamId == 1) {
                sawHeaders = true;
                respBlock = f.payload;
                NOVA_CHECK_TRUE((f.flags & FlagEndHeaders) != 0);
                NOVA_CHECK_TRUE((f.flags & FlagEndStream) == 0);   // body alag frame me
            }
            if (f.type == FrameData && f.streamId == 1) {
                sawData = true;
                respBody += f.payload;
                NOVA_CHECK_TRUE((f.flags & FlagEndStream) != 0);
            }
        }
        NOVA_CHECK_TRUE(sawWindowConn);
        NOVA_CHECK_TRUE(sawWindowStream);
        NOVA_CHECK_TRUE(sawHeaders);
        NOVA_CHECK_TRUE(sawData);
        NOVA_CHECK_STR_EQ(respBody, std::string("echo:POST /echo ping"));

        Http::Hpack::Decoder dec;
        std::vector<HeaderField> respFields;
        NOVA_CHECK_TRUE(dec.decode(respBlock, respFields));
        NOVA_CHECK_TRUE(respFields.size() >= 2);
        NOVA_CHECK_STR_EQ(respFields[0].name, std::string(":status"));
        NOVA_CHECK_STR_EQ(respFields[0].value, std::string("200"));
        bool sawType = false;
        bool sawLength = false;
        for (const HeaderField& f : respFields) {
            if (f.name == "content-type" && f.value == "text/plain") sawType = true;
            if (f.name == "content-length" && f.value == std::to_string(respBody.size())) sawLength = true;
            NOVA_CHECK_TRUE(f.name != "connection");           // hop-by-hop nahi jate
            NOVA_CHECK_TRUE(f.name != "transfer-encoding");
        }
        NOVA_CHECK_TRUE(sawType);
        NOVA_CHECK_TRUE(sawLength);

        // doosri request usi connection par (stream 3, dynamic table shared)
        h.session.feed(makeHeaders(3, enc.encode({{":method", "GET"},
                                                  {":scheme", "http"},
                                                  {":path", "/echo"},
                                                  {":authority", "test.local"}}),
                                   true)
                           .serialize());
        NOVA_CHECK_EQ(h.session.requestCount(), std::size_t(2));
        frames = h.frames();
        NOVA_CHECK_TRUE(!frames.empty());

        // GOAWAY
        h.session.shutdown();
        NOVA_CHECK_TRUE(h.session.goawaySent());
        frames = h.frames();
        NOVA_CHECK_EQ(frames.size(), std::size_t(1));
        NOVA_CHECK_EQ(static_cast<int>(frames[0].type), static_cast<int>(FrameGoaway));
        std::uint32_t glast = 0;
        std::uint32_t gcode = 0;
        std::string gdebug;
        NOVA_CHECK_TRUE(parseGoawayPayload(frames[0].payload, glast, gcode, gdebug));
        NOVA_CHECK_EQ(gcode, std::uint32_t(ErrNoError));
        NOVA_CHECK_EQ(glast, std::uint32_t(3));
    }

    // ========================================================
    //  9. ServerSession: galat preface / bada frame / CONTINUATION
    // ========================================================
    {
        SessionHarness bad([](Http::Request&, Http::Response& res) { res.setBody("x"); });
        bad.session.feed("GET / HTTP/1.1\r\nHost: x\r\n\r\n................");
        NOVA_CHECK_TRUE(bad.session.failed());

        SessionHarness big([](Http::Request&, Http::Response& res) { res.setBody("x"); });
        big.session.feed(preface());
        Frame huge;
        huge.type = FrameData;
        huge.streamId = 1;
        huge.payload = std::string(17000, 'x');
        big.session.feed(huge.serialize());
        NOVA_CHECK_TRUE(big.session.failed());

        // header block CONTINUATION me toota hua
        SessionHarness cont([](Http::Request&, Http::Response& res) { res.setBody("ok"); });
        cont.session.feed(preface());
        Http::Hpack::Encoder enc;
        const std::string block = enc.encode({{":method", "GET"}, {":path", "/cont"},
                                             {":scheme", "http"}, {":authority", "h"}});
        const std::size_t half = block.size() / 2;
        cont.session.feed(makeHeaders(1, block.substr(0, half), true, false).serialize());
        NOVA_CHECK_EQ(cont.session.requestCount(), std::size_t(0));
        Frame continuation;
        continuation.type = FrameContinuation;
        continuation.flags = FlagEndHeaders;
        continuation.streamId = 1;
        continuation.payload = block.substr(half);
        cont.session.feed(continuation.serialize());
        NOVA_CHECK_EQ(cont.session.requestCount(), std::size_t(1));
        NOVA_CHECK_TRUE(!cont.session.failed());
    }

    // ========================================================
    //  10. asli socket par h2c server (127.0.0.1, port 0)
    // ========================================================
    {
        Router router;
        router.get("/hello", [](const Http::Request&, Http::Response& res) {
            res.setHeader("Content-Type", "text/plain");
            res.setBody("hello h2c");
        });
        router.post("/echo", [](const Http::Request& req, Http::Response& res) {
            res.setHeader("Content-Type", "application/json");
            res.setBody("{\"echo\":\"" + req.body() + "\"}");
        });
        router.get("/big", [](const Http::Request&, Http::Response& res) {
            res.setBody(std::string(40000, 'B'));
        });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setThreads(2);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();
        NOVA_CHECK_TRUE(port > 0);

        // ---- raw HTTP/2 client socket ----
        RawSocket sock;
        NOVA_CHECK_TRUE(sock.connectTo(port));
        NOVA_CHECK_TRUE(sock.send(preface()));
        NOVA_CHECK_TRUE(sock.send(makeSettings({{SettingEnablePush, 0}}).serialize()));

        bool gotSettings = false;
        bool gotSettingsAck = false;
        Frame frame;
        for (int i = 0; i < 4 && (!gotSettings || !gotSettingsAck); ++i) {
            if (!sock.readFrame(frame)) break;
            if (frame.type == FrameSettings && (frame.flags & FlagAck) == 0) gotSettings = true;
            if (frame.type == FrameSettings && (frame.flags & FlagAck) != 0) gotSettingsAck = true;
        }
        NOVA_CHECK_TRUE(gotSettings);
        NOVA_CHECK_TRUE(gotSettingsAck);

        // PING -> PING ACK
        NOVA_CHECK_TRUE(sock.send(makePing(42, false).serialize()));
        bool gotPingAck = false;
        for (int i = 0; i < 4 && !gotPingAck; ++i) {
            if (!sock.readFrame(frame)) break;
            if (frame.type == FramePing && (frame.flags & FlagAck) != 0) {
                std::uint64_t opaque = 0;
                if (parsePingPayload(frame.payload, opaque) && opaque == 42) gotPingAck = true;
            }
        }
        NOVA_CHECK_TRUE(gotPingAck);

        // GET /hello
        Http::Hpack::Encoder enc;
        NOVA_CHECK_TRUE(sock.send(makeHeaders(1,
                                             enc.encode({{":method", "GET"},
                                                         {":scheme", "http"},
                                                         {":path", "/hello"},
                                                         {":authority", "127.0.0.1"}}),
                                             true)
                                     .serialize()));

        Http::Hpack::Decoder dec;
        int status = 0;
        std::string body;
        std::string block;
        bool headersDone = false;
        bool streamDone = false;
        for (int i = 0; i < 20 && !streamDone; ++i) {
            if (!sock.readFrame(frame)) break;
            if (frame.streamId != 1) continue;
            if (frame.type == FrameHeaders) {
                block += frame.payload;
                if ((frame.flags & FlagEndHeaders) != 0) {
                    std::vector<HeaderField> fields;
                    NOVA_CHECK_TRUE(dec.decode(block, fields));
                    for (const HeaderField& f : fields) {
                        if (f.name == ":status") status = std::atoi(f.value.c_str());
                    }
                    headersDone = true;
                }
                if ((frame.flags & FlagEndStream) != 0) streamDone = true;
            } else if (frame.type == FrameData) {
                body += frame.payload;
                if ((frame.flags & FlagEndStream) != 0) streamDone = true;
            }
        }
        NOVA_CHECK_TRUE(headersDone);
        NOVA_CHECK_TRUE(streamDone);
        NOVA_CHECK_EQ(status, 200);
        NOVA_CHECK_STR_EQ(body, std::string("hello h2c"));

        // POST /echo usi connection par (stream 3)
        NOVA_CHECK_TRUE(sock.send(makeHeaders(3,
                                             enc.encode({{":method", "POST"},
                                                         {":scheme", "http"},
                                                         {":path", "/echo"},
                                                         {":authority", "127.0.0.1"},
                                                         {"content-type", "text/plain"}}),
                                             false)
                                     .serialize()));
        NOVA_CHECK_TRUE(sock.send(makeData(3, "h2 body", true).serialize()));

        status = 0;
        body.clear();
        block.clear();
        streamDone = false;
        bool sawWindowUpdate = false;
        for (int i = 0; i < 30 && !streamDone; ++i) {
            if (!sock.readFrame(frame)) break;
            if (frame.type == FrameWindowUpdate) sawWindowUpdate = true;
            if (frame.streamId != 3) continue;
            if (frame.type == FrameHeaders) {
                block += frame.payload;
                if ((frame.flags & FlagEndHeaders) != 0) {
                    std::vector<HeaderField> fields;
                    NOVA_CHECK_TRUE(dec.decode(block, fields));
                    for (const HeaderField& f : fields) {
                        if (f.name == ":status") status = std::atoi(f.value.c_str());
                    }
                }
                if ((frame.flags & FlagEndStream) != 0) streamDone = true;
            } else if (frame.type == FrameData) {
                body += frame.payload;
                if ((frame.flags & FlagEndStream) != 0) streamDone = true;
            }
        }
        NOVA_CHECK_TRUE(streamDone);
        NOVA_CHECK_EQ(status, 200);
        NOVA_CHECK_STR_EQ(body, std::string("{\"echo\":\"h2 body\"}"));
        NOVA_CHECK_TRUE(sawWindowUpdate);       // flow control WINDOW_UPDATE aaya

        // bada response (40000 bytes) -> kai DATA frames me toota hua
        NOVA_CHECK_TRUE(sock.send(makeHeaders(5,
                                             enc.encode({{":method", "GET"},
                                                         {":scheme", "http"},
                                                         {":path", "/big"},
                                                         {":authority", "127.0.0.1"}}),
                                             true)
                                     .serialize()));
        body.clear();
        streamDone = false;
        int dataFrames = 0;
        for (int i = 0; i < 40 && !streamDone; ++i) {
            if (!sock.readFrame(frame)) break;
            if (frame.streamId != 5) continue;
            if (frame.type == FrameData) {
                ++dataFrames;
                NOVA_CHECK_TRUE(frame.payload.size() <= kDefaultMaxFrameSize);
                body += frame.payload;
                if ((frame.flags & FlagEndStream) != 0) streamDone = true;
            } else if (frame.type == FrameHeaders && (frame.flags & FlagEndStream) != 0) {
                streamDone = true;
            }
        }
        NOVA_CHECK_TRUE(streamDone);
        NOVA_CHECK_EQ(body.size(), std::size_t(40000));
        NOVA_CHECK_TRUE(dataFrames >= 3);
        sock.close();

        // ---- wahi server HTTP/1.1 bhi chalata hai ----
        const std::size_t acceptedBefore = server.connectionCount();
        const std::size_t requestsBefore = server.requestCount();
        RawSocket http1;
        NOVA_CHECK_TRUE(http1.connectTo(port));
        NOVA_CHECK_TRUE(http1.send("GET /hello HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n"));
        const std::string raw = http1.readAll();
        if (raw.find("HTTP/1.1 200 OK") != 0) {
            // Windows CI par yahi check fail hua tha (response khali aaya) — kya
            // mila wo stderr par chhapo taaki agle run me wajah dikhe.
            std::fprintf(stderr,
                         "[diag] raw=%zu first=[%.80s] conns=%zu accepted=%zu(+%zu) "
                         "requests=%zu(+%zu)\n",
                         raw.size(), raw.c_str(), server.activeConnections(),
                         server.connectionCount(),
                         server.connectionCount() - acceptedBefore, server.requestCount(),
                         server.requestCount() - requestsBefore);
            // doosri koshish usi server par
            RawSocket http1b;
            const bool c2 = http1b.connectTo(port);
            const bool s2 = c2 && http1b.send("GET /hello HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                                              "Connection: close\r\n\r\n");
            const std::string raw2 = s2 ? http1b.readAll() : std::string();
            std::fprintf(stderr, "[diag2] retry connect=%d send=%d size=%zu accepted=%zu requests=%zu\n",
                         static_cast<int>(c2), static_cast<int>(s2), raw2.size(),
                         server.connectionCount(), server.requestCount());
            // teesri koshish: bilkul naya server (HTTP/1.1 is process me chalta hai ya nahi)
            {
                Router r2;
                r2.get("/hello", [](const Http::Request&, Http::Response& res) {
                    res.setHeader("Content-Type", "text/plain");
                    res.setBody("hello h2c");
                });
                Server fresh(r2);
                fresh.setHost("127.0.0.1").setPort(0).setThreads(2);
                const bool started = fresh.startAsync();
                RawSocket h3;
                bool c3 = false;
                bool s3 = false;
                std::string raw3;
                if (started) {
                    c3 = h3.connectTo(fresh.boundPort());
                    s3 = c3 && h3.send("GET /hello HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                                       "Connection: close\r\n\r\n");
                    if (s3) raw3 = h3.readAll();
                }
                std::fprintf(stderr, "[diag3] fresh server started=%d connect=%d send=%d size=%zu "
                             "accepted=%zu requests=%zu first=[%.60s]\n",
                             static_cast<int>(started), static_cast<int>(c3), static_cast<int>(s3),
                             raw3.size(), fresh.connectionCount(), fresh.requestCount(),
                             raw3.c_str());
                fresh.stop();
                fresh.wait();
            }
            std::fflush(stderr);
        }
        NOVA_CHECK_TRUE(raw.find("HTTP/1.1 200 OK") == 0);
        NOVA_CHECK_TRUE(raw.find("hello h2c") != std::string::npos);
        http1.close();

        // ---- built-in chhota client ----
        Http2::Client client;
        client.setHost("127.0.0.1").setPort(port).setTimeout(5000);
        Http2::ClientResponse response;
        NOVA_CHECK_TRUE(client.request("GET", "/hello", "", response));
        NOVA_CHECK_EQ(response.status, 200);
        NOVA_CHECK_STR_EQ(response.body, std::string("hello h2c"));
        NOVA_CHECK_STR_EQ(response.header("content-type"), std::string("text/plain"));

        Http2::ClientResponse postResponse;
        NOVA_CHECK_TRUE(client.request("POST", "/echo", "client body", postResponse));
        NOVA_CHECK_EQ(postResponse.status, 200);
        NOVA_CHECK_STR_EQ(postResponse.body, std::string("{\"echo\":\"client body\"}"));

        // 404 route bhi h2 par
        Http2::ClientResponse missing;
        NOVA_CHECK_TRUE(client.request("GET", "/nope", "", missing));
        NOVA_CHECK_EQ(missing.status, 404);

        server.stop();
        server.wait();
    }
}
NOVA_TEST_END()
