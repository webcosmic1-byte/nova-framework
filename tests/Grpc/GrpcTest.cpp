// ============================================================
//  GrpcTest — nova::Grpc ka poora check
//
//  Kya cover hota hai:
//    1. message framing (5 byte header + payload) round-trip + bad length
//    2. status codes + grpc-status / grpc-message trailer encoding
//    3. Service + Registry (path -> handler)
//    4. ServerConnection — memory me hi frames daal kar response check
//    5. asli socket test: 127.0.0.1 par server, Grpc::Client se call
// ============================================================

#include <nova/Format/Protobuf.hpp>
#include <nova/Grpc.hpp>
#include <nova/Http/Http2.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

using nova::Grpc::Code;
using nova::Grpc::FrameStatus;
using nova::Grpc::Metadata;
using nova::Grpc::Registry;
using nova::Grpc::Server;
using nova::Grpc::ServerConnection;
using nova::Grpc::Service;
using nova::Grpc::Status;

namespace {

// ---------- helpers ----------

// server ne jo bytes bheje unko todo (test ka apna chhota client decoder)
struct Wire {
    std::vector<nova::Http::Hpack::HeaderField> firstHeaders;   // :status + content-type
    std::vector<nova::Http::Hpack::HeaderField> trailers;       // grpc-status + grpc-message
    std::string body;
    bool trailerEndStream = false;
    bool dataEndStream = false;
    int headersFrames = 0;
    int dataFrames = 0;
    int settingsFrames = 0;
    int otherFrames = 0;

    std::string header(const std::string& name) const
    {
        for (const auto& h : firstHeaders) {
            if (h.name == name) return h.value;
        }
        return std::string();
    }
    std::string trailer(const std::string& name) const
    {
        for (const auto& h : trailers) {
            if (h.name == name) return h.value;
        }
        return std::string();
    }
};

//  `decoder` ek hi connection ke saare header blocks decode karta hai
//  (server ka HPACK encoder dynamic table use karta hai, isliye decoder bhi
//  wahi ek hona chahiye).
Wire decodeWire(const std::string& wire, nova::Http::Hpack::Decoder& decoder)
{
    Wire out;
    std::string rest = wire;
    while (!rest.empty()) {
        nova::Http::Http2::Frame f;
        std::size_t consumed = 0;
        const int rc = nova::Http::Http2::parseFrame(rest, f, consumed);
        if (rc != 1) break;
        rest.erase(0, consumed);

        if (f.type == nova::Http::Http2::FrameSettings) {
            ++out.settingsFrames;
            continue;
        }
        if (f.type == nova::Http::Http2::FrameHeaders) {
            std::string block;
            if (!nova::Http::Http2::parseHeadersPayload(f, block)) continue;
            std::vector<nova::Http::Hpack::HeaderField> fields;
            if (!decoder.decode(block, fields)) continue;
            ++out.headersFrames;
            if (out.headersFrames == 1) {
                out.firstHeaders = fields;
            } else {
                out.trailers = fields;
                if ((f.flags & nova::Http::Http2::FlagEndStream) != 0) out.trailerEndStream = true;
            }
            continue;
        }
        if (f.type == nova::Http::Http2::FrameData) {
            std::string data;
            if (nova::Http::Http2::parseDataPayload(f, data)) out.body += data;
            ++out.dataFrames;
            if ((f.flags & nova::Http::Http2::FlagEndStream) != 0) out.dataEndStream = true;
            continue;
        }
        ++out.otherFrames;
    }
    return out;
}

// client ka request wire. preface sirf connection ke pehle request me jaata hai.
std::string clientRequestWire(const std::string& path, const std::string& framedBody,
                              bool withPreface = true)
{
    std::string wire;
    if (withPreface) {
        wire += nova::Http::Http2::preface();
        wire += nova::Http::Http2::makeSettings({{nova::Http::Http2::SettingEnablePush, 0}}).serialize();
    }

    nova::Http::Hpack::Encoder encoder;
    std::vector<nova::Http::Hpack::HeaderField> fields;
    fields.emplace_back(":method", "POST");
    fields.emplace_back(":scheme", "http");
    fields.emplace_back(":path", path);
    fields.emplace_back(":authority", "127.0.0.1:0");
    fields.emplace_back("content-type", "application/grpc");

    wire += nova::Http::Http2::makeHeaders(1, encoder.encode(fields), framedBody.empty()).serialize();
    if (!framedBody.empty()) wire += nova::Http::Http2::makeData(1, framedBody, true).serialize();
    return wire;
}

// echo service jo tests me use hoti hai
Registry makeEchoRegistry(bool* sawContentLength = nullptr)
{
    Registry registry;
    Service echo("nova.echo.Echo");
    echo.addMethod("Say", [sawContentLength](const std::string& request, std::string& response,
                                             const Metadata& metadata) -> Status {
        if (sawContentLength != nullptr) {
            *sawContentLength = metadata.find("content-length") != metadata.end();
        }
        response = request;
        return Status::success();
    });
    echo.addMethod("Upper", [](const std::string& request, std::string& response,
                               const Metadata&) -> Status {
        response = request;
        for (char& c : response) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        return Status::success();
    });
    echo.addMethod("Missing", [](const std::string&, std::string&,
                                 const Metadata&) -> Status {
        return Status(Code::NotFound, "user nahi mila");
    });
    echo.addMethod("Boom", [](const std::string&, std::string&, const Metadata&) -> Status {
        throw std::runtime_error("boom");
    });
    registry.registerService(std::move(echo));
    return registry;
}

} // namespace

NOVA_TEST_MAIN("nova::Grpc")
{
    // ============================================================
    //  1. message framing
    // ============================================================
    {
        const std::string wire = nova::Grpc::encodeMessage("hello");
        NOVA_CHECK_EQ(wire.size(), static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(wire[0])), 0);   // flag 0
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(wire[1])), 0);   // length BE
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(wire[2])), 0);
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(wire[3])), 0);
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(wire[4])), 5);
        NOVA_CHECK_STR_EQ(wire.substr(5), std::string("hello"));
        NOVA_CHECK_FALSE(nova::Grpc::isCompressedFrame(wire));

        // round-trip
        std::string payload;
        std::size_t consumed = 0;
        const FrameStatus st = nova::Grpc::decodeMessage(wire, payload, consumed);
        NOVA_CHECK_TRUE(st == FrameStatus::Ok);
        NOVA_CHECK_STR_EQ(payload, std::string("hello"));
        NOVA_CHECK_EQ(consumed, static_cast<std::size_t>(10));
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::frameStatusName(st)), std::string("ok"));
    }

    {
        // khaali payload: 5 byte header, 0 payload
        const std::string wire = nova::Grpc::encodeMessage("");
        NOVA_CHECK_EQ(wire.size(), static_cast<std::size_t>(5));
        std::string payload = "kuch to hoga";
        std::size_t consumed = 0;
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessage(wire, payload, consumed) == FrameStatus::Ok);
        NOVA_CHECK_TRUE(payload.empty());
        NOVA_CHECK_EQ(consumed, static_cast<std::size_t>(5));
    }

    {
        // bada payload (300 byte) — length big-endian sahi likhi ja rahi hai?
        const std::string big(300, 'x');
        const std::string wire = nova::Grpc::encodeMessage(big);
        NOVA_CHECK_EQ(wire.size(), static_cast<std::size_t>(305));
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(wire[2])), 0);     // 300 = 0x0000012C
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(wire[3])), 1);
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(wire[4])), 0x2C);
        std::string payload;
        std::size_t consumed = 0;
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessage(wire, payload, consumed) == FrameStatus::Ok);
        NOVA_CHECK_STR_EQ(payload, big);
    }

    {
        // ek stream me do message
        const std::string wire = nova::Grpc::encodeMessages({"pehla", "dusra"});
        std::vector<std::string> got;
        std::string error;
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessages(wire, got, &error));
        NOVA_CHECK_EQ(got.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(got[0], std::string("pehla"));
        NOVA_CHECK_STR_EQ(got[1], std::string("dusra"));
        NOVA_CHECK_TRUE(error.empty());
    }

    {
        // bad length: header bolta hai 10 byte, buffer me sirf 3
        std::string bad;
        bad.push_back(static_cast<char>(0));
        bad.push_back(static_cast<char>(0));
        bad.push_back(static_cast<char>(0));
        bad.push_back(static_cast<char>(0));
        bad.push_back(static_cast<char>(10));
        bad += "abc";
        std::string payload;
        std::size_t consumed = 7;
        const FrameStatus st = nova::Grpc::decodeMessage(bad, payload, consumed);
        NOVA_CHECK_TRUE(st == FrameStatus::Incomplete);
        NOVA_CHECK_EQ(consumed, static_cast<std::size_t>(0));   // kuch nahi khaya
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::frameStatusName(st)), std::string("incomplete"));

        // 4 byte se chhota buffer
        std::string tiny(3, '\0');
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessage(tiny, payload, consumed) == FrameStatus::Incomplete);
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessage("", payload, consumed) == FrameStatus::Incomplete);

        // buffer se zyada bada declared length
        std::string huge;
        huge.push_back(static_cast<char>(0));
        huge.push_back(static_cast<char>(0xFF));
        huge.push_back(static_cast<char>(0xFF));
        huge.push_back(static_cast<char>(0xFF));
        huge.push_back(static_cast<char>(0xFF));
        huge += "abcd";
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessage(huge, payload, consumed) == FrameStatus::TooLarge);
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::frameStatusName(FrameStatus::TooLarge)),
                          std::string("too-large"));

        // chhota maxSize
        const std::string ok5 = nova::Grpc::encodeMessage("hello");
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessage(ok5, payload, consumed, 4) == FrameStatus::TooLarge);
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessage(ok5, payload, consumed, 5) == FrameStatus::Ok);
    }

    {
        // compressed flag = 1 — support nahi
        std::string compressed = nova::Grpc::encodeMessage("hello");
        compressed[0] = static_cast<char>(1);
        NOVA_CHECK_TRUE(nova::Grpc::isCompressedFrame(compressed));
        std::string payload;
        std::size_t consumed = 0;
        const FrameStatus st = nova::Grpc::decodeMessage(compressed, payload, consumed);
        NOVA_CHECK_TRUE(st == FrameStatus::Compressed);
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::frameStatusName(st)), std::string("compressed"));

        std::vector<std::string> got;
        std::string error;
        NOVA_CHECK_FALSE(nova::Grpc::decodeMessages(compressed, got, &error));
        NOVA_CHECK_FALSE(error.empty());
    }

    {
        // kharab frame ke baad decodeMessages false deta hai
        std::vector<std::string> got;
        std::string error;
        const std::string wire = nova::Grpc::encodeMessage("ok") + std::string("\x00\x00\x00\x00\x09", 5) + "ab";
        NOVA_CHECK_FALSE(nova::Grpc::decodeMessages(wire, got, &error));
        NOVA_CHECK_EQ(got.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(got[0], std::string("ok"));
        NOVA_CHECK_FALSE(error.empty());
        // khaali buffer -> zero message, koi error nahi
        std::vector<std::string> none;
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessages("", none, &error));
        NOVA_CHECK_TRUE(none.empty());
    }

    // ============================================================
    //  2. status codes + trailers
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::codeName(Code::Ok)), std::string("OK"));
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::codeName(Code::NotFound)), std::string("NOT_FOUND"));
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::codeName(Code::Unauthenticated)),
                          std::string("UNAUTHENTICATED"));
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::codeName(Code::InvalidArgument)),
                          std::string("INVALID_ARGUMENT"));
        NOVA_CHECK_STR_EQ(std::string(nova::Grpc::codeName(Code::Unimplemented)),
                          std::string("UNIMPLEMENTED"));

        // saare 17 codes ka number + naam
        NOVA_CHECK_EQ(nova::Grpc::kLastStatusCode, 16);
        NOVA_CHECK_EQ(static_cast<int>(Code::Ok), 0);
        NOVA_CHECK_EQ(static_cast<int>(Code::Cancelled), 1);
        NOVA_CHECK_EQ(static_cast<int>(Code::Unknown), 2);
        NOVA_CHECK_EQ(static_cast<int>(Code::InvalidArgument), 3);
        NOVA_CHECK_EQ(static_cast<int>(Code::DeadlineExceeded), 4);
        NOVA_CHECK_EQ(static_cast<int>(Code::NotFound), 5);
        NOVA_CHECK_EQ(static_cast<int>(Code::AlreadyExists), 6);
        NOVA_CHECK_EQ(static_cast<int>(Code::PermissionDenied), 7);
        NOVA_CHECK_EQ(static_cast<int>(Code::ResourceExhausted), 8);
        NOVA_CHECK_EQ(static_cast<int>(Code::FailedPrecondition), 9);
        NOVA_CHECK_EQ(static_cast<int>(Code::Aborted), 10);
        NOVA_CHECK_EQ(static_cast<int>(Code::OutOfRange), 11);
        NOVA_CHECK_EQ(static_cast<int>(Code::Unimplemented), 12);
        NOVA_CHECK_EQ(static_cast<int>(Code::Internal), 13);
        NOVA_CHECK_EQ(static_cast<int>(Code::Unavailable), 14);
        NOVA_CHECK_EQ(static_cast<int>(Code::DataLoss), 15);
        NOVA_CHECK_EQ(static_cast<int>(Code::Unauthenticated), 16);

        // value -> code
        Code code = Code::Ok;
        NOVA_CHECK_TRUE(nova::Grpc::codeFromValue(5, code));
        NOVA_CHECK_TRUE(code == Code::NotFound);
        NOVA_CHECK_FALSE(nova::Grpc::codeFromValue(17, code));
        NOVA_CHECK_FALSE(nova::Grpc::codeFromValue(-1, code));

        // naam -> code (case/underscore ki parwah nahi)
        NOVA_CHECK_TRUE(nova::Grpc::codeFromName("NOT_FOUND", code));
        NOVA_CHECK_TRUE(code == Code::NotFound);
        NOVA_CHECK_TRUE(nova::Grpc::codeFromName("notfound", code));
        NOVA_CHECK_TRUE(code == Code::NotFound);
        NOVA_CHECK_TRUE(nova::Grpc::codeFromName("invalid-argument", code));
        NOVA_CHECK_TRUE(code == Code::InvalidArgument);
        NOVA_CHECK_FALSE(nova::Grpc::codeFromName("kuch bhi", code));
        NOVA_CHECK_FALSE(nova::Grpc::codeFromName("", code));
    }

    {
        const Status ok = Status::success();
        NOVA_CHECK_TRUE(ok.ok());
        NOVA_CHECK_EQ(ok.codeValue(), 0);
        NOVA_CHECK_STR_EQ(ok.name(), std::string("OK"));
        NOVA_CHECK_STR_EQ(ok.toString(), std::string("OK"));
        NOVA_CHECK_TRUE(ok.message().empty());

        const Status bad(Code::NotFound, "user nahi mila");
        NOVA_CHECK_FALSE(bad.ok());
        NOVA_CHECK_EQ(bad.codeValue(), 5);
        NOVA_CHECK_STR_EQ(bad.message(), std::string("user nahi mila"));
        NOVA_CHECK_STR_EQ(bad.toString(), std::string("NOT_FOUND: user nahi mila"));

        const Status plain = Status::error(Code::Internal);
        NOVA_CHECK_FALSE(plain.ok());
        NOVA_CHECK_STR_EQ(plain.toString(), std::string("INTERNAL"));
    }

    {
        // trailers
        const Metadata okTrailers = Status::success().toTrailers();
        NOVA_CHECK_EQ(okTrailers.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(nova::Grpc::metadataGet(okTrailers, "grpc-status"), std::string("0"));
        NOVA_CHECK_FALSE(nova::Grpc::metadataHas(okTrailers, "grpc-message"));

        const Metadata badTrailers = Status(Code::NotFound, "user nahi mila").toTrailers();
        NOVA_CHECK_EQ(badTrailers.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(nova::Grpc::metadataGet(badTrailers, "grpc-status"), std::string("5"));
        // gRPC spec: %x20-%x7E waisa hi rehta hai, isliye space %20 nahi banta
        NOVA_CHECK_STR_EQ(nova::Grpc::metadataGet(badTrailers, "grpc-message"),
                          std::string("user nahi mila"));

        const Status back = Status::fromTrailers(badTrailers);
        NOVA_CHECK_FALSE(back.ok());
        NOVA_CHECK_EQ(back.codeValue(), 5);
        NOVA_CHECK_STR_EQ(back.message(), std::string("user nahi mila"));

        // multiline / percent / non-ascii message round-trip
        const std::string weird = "line1\nline2 100% \xC3\xA9 ok";
        const Status round = Status::fromTrailers(Status(Code::Aborted, weird).toTrailers());
        NOVA_CHECK_STR_EQ(round.message(), weird);
        NOVA_CHECK_EQ(round.codeValue(), 10);
        NOVA_CHECK_STR_EQ(nova::Grpc::percentEncode("100%"), std::string("100%25"));
        NOVA_CHECK_STR_EQ(nova::Grpc::percentEncode("a\nb"), std::string("a%0Ab"));
        NOVA_CHECK_STR_EQ(nova::Grpc::percentDecode("100%25"), std::string("100%"));
        NOVA_CHECK_STR_EQ(nova::Grpc::percentDecode("a%20b"), std::string("a b"));
        NOVA_CHECK_STR_EQ(nova::Grpc::percentDecode("a%2"), std::string("a%2"));
    }

    {
        // grpc-status hi na mile -> UNKNOWN
        const Status missing = Status::fromTrailers(Metadata{{"content-type", "application/grpc"}});
        NOVA_CHECK_FALSE(missing.ok());
        NOVA_CHECK_TRUE(missing.code() == Code::Unknown);
        NOVA_CHECK_STR_EQ(missing.message(), std::string("missing grpc-status"));

        // kharab value
        const Status junk = Status::fromTrailers(Metadata{{"grpc-status", "abc"}});
        NOVA_CHECK_TRUE(junk.code() == Code::Unknown);
        NOVA_CHECK_STR_EQ(junk.message(), std::string("bad grpc-status: abc"));

        // out of range value
        const Status far = Status::fromTrailers(Metadata{{"grpc-status", "99"}});
        NOVA_CHECK_TRUE(far.code() == Code::Unknown);

        // key uppercase ho to bhi chalna chahiye
        const Status upper = Status::fromTrailers(Metadata{{"GRPC-STATUS", "3"}});
        NOVA_CHECK_TRUE(upper.code() == Code::InvalidArgument);
    }

    // ============================================================
    //  3. Service + Registry
    // ============================================================
    {
        NOVA_CHECK_TRUE(Service::isValidServiceName("nova.echo.Echo"));
        NOVA_CHECK_TRUE(Service::isValidServiceName("Echo"));
        NOVA_CHECK_TRUE(Service::isValidServiceName("a_b.c-d.E2"));
        NOVA_CHECK_FALSE(Service::isValidServiceName(""));
        NOVA_CHECK_FALSE(Service::isValidServiceName(".lead"));
        NOVA_CHECK_FALSE(Service::isValidServiceName("trail."));
        NOVA_CHECK_FALSE(Service::isValidServiceName("a..b"));
        NOVA_CHECK_FALSE(Service::isValidServiceName("bad name"));

        NOVA_CHECK_TRUE(Service::isValidMethodName("Say"));
        NOVA_CHECK_TRUE(Service::isValidMethodName("say_1"));
        NOVA_CHECK_TRUE(Service::isValidMethodName("_internal"));
        NOVA_CHECK_FALSE(Service::isValidMethodName(""));
        NOVA_CHECK_FALSE(Service::isValidMethodName("1bad"));
        NOVA_CHECK_FALSE(Service::isValidMethodName("a.b"));
        NOVA_CHECK_FALSE(Service::isValidMethodName("with space"));
    }

    {
        Service svc("nova.echo.Echo");
        NOVA_CHECK_STR_EQ(svc.name(), std::string("nova.echo.Echo"));
        auto handler = [](const std::string& in, std::string& out, const Metadata&) -> Status {
            out = in;
            return Status::success();
        };
        NOVA_CHECK_TRUE(svc.addMethod("Say", handler));
        NOVA_CHECK_FALSE(svc.addMethod("Say", handler));          // duplicate
        NOVA_CHECK_FALSE(svc.addMethod("bad name", handler));     // galat naam
        NOVA_CHECK_FALSE(svc.addMethod("Empty", nullptr));        // khaali handler
        NOVA_CHECK_EQ(svc.methodCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(svc.fullPath("Say"), std::string("/nova.echo.Echo/Say"));
        NOVA_CHECK_TRUE(svc.hasMethod("Say"));
        NOVA_CHECK_FALSE(svc.hasMethod("Nope"));
        NOVA_CHECK_TRUE(svc.find("Say") != nullptr);
        NOVA_CHECK_TRUE(svc.find("Nope") == nullptr);
        NOVA_CHECK_EQ(svc.methods().size(), static_cast<std::size_t>(1));
    }

    {
        Registry registry;
        NOVA_CHECK_EQ(registry.methodCount(), static_cast<std::size_t>(0));
        NOVA_CHECK_TRUE(registry.find("/nova.echo.Echo/Say") == nullptr);

        bool sawContentLength = false;
        Registry filled = makeEchoRegistry(&sawContentLength);
        NOVA_CHECK_EQ(filled.serviceCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(filled.methodCount(), static_cast<std::size_t>(4));
        NOVA_CHECK_TRUE(filled.find("/nova.echo.Echo/Say") != nullptr);
        NOVA_CHECK_TRUE(filled.find("/nova.echo.Echo/Upper") != nullptr);
        NOVA_CHECK_TRUE(filled.find("/nova.echo.Echo/Nope") == nullptr);
        NOVA_CHECK_TRUE(filled.find("/kisi.aur.Service/Say") == nullptr);
        NOVA_CHECK_TRUE(filled.hasMethod("/nova.echo.Echo/Say"));
        NOVA_CHECK_EQ(filled.paths().size(), static_cast<std::size_t>(4));
        NOVA_CHECK_EQ(filled.serviceNames().size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(filled.serviceNames()[0], std::string("nova.echo.Echo"));

        // duplicate service
        Service again("nova.echo.Echo");
        again.addMethod("Say", [](const std::string&, std::string&, const Metadata&) {
            return Status::success();
        });
        NOVA_CHECK_FALSE(filled.registerService(std::move(again)));

        // khaali service
        NOVA_CHECK_FALSE(filled.registerService(Service("khaali.Service")));
        // galat naam wali service
        NOVA_CHECK_FALSE(filled.registerService(Service("bad name")));

        // seedha path se
        Registry direct;
        NOVA_CHECK_TRUE(direct.addMethod("/pkg.S/M", [](const std::string&, std::string&,
                                                        const Metadata&) { return Status::success(); }));
        NOVA_CHECK_FALSE(direct.addMethod("/pkg.S/M", [](const std::string&, std::string&,
                                                         const Metadata&) { return Status::success(); }));
        NOVA_CHECK_FALSE(direct.addMethod("pkg.S/M", [](const std::string&, std::string&,
                                                        const Metadata&) { return Status::success(); }));
        NOVA_CHECK_FALSE(direct.addMethod("/onlyservice", [](const std::string&, std::string&,
                                                             const Metadata&) { return Status::success(); }));
        NOVA_CHECK_FALSE(direct.addMethod("/pkg.S/", [](const std::string&, std::string&,
                                                        const Metadata&) { return Status::success(); }));
        NOVA_CHECK_FALSE(direct.addMethod("/pkg.S/M", nullptr));
        NOVA_CHECK_EQ(direct.methodCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(direct.serviceCount(), static_cast<std::size_t>(1));
        direct.clear();
        NOVA_CHECK_EQ(direct.methodCount(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(direct.serviceCount(), static_cast<std::size_t>(0));

        // path helpers
        NOVA_CHECK_STR_EQ(Registry::makePath("pkg.S", "M"), std::string("/pkg.S/M"));
        std::string svcName;
        std::string methodName;
        NOVA_CHECK_TRUE(Registry::splitPath("/pkg.S/M", svcName, methodName));
        NOVA_CHECK_STR_EQ(svcName, std::string("pkg.S"));
        NOVA_CHECK_STR_EQ(methodName, std::string("M"));
        NOVA_CHECK_FALSE(Registry::splitPath("/noslash", svcName, methodName));
        NOVA_CHECK_FALSE(Registry::splitPath("/pkg.S/", svcName, methodName));
        NOVA_CHECK_FALSE(Registry::splitPath("", svcName, methodName));
    }

    // ============================================================
    //  4. ServerConnection — memory me frames (socket ke bina)
    // ============================================================
    {
        const Registry registry = makeEchoRegistry();
        std::string wire;
        ServerConnection conn(registry, [&wire](const std::string& bytes) { wire += bytes; });
        conn.start();
        NOVA_CHECK_FALSE(conn.prefaceSeen());

        // pehla frame SETTINGS hona chahiye
        nova::Http::Http2::Frame first;
        std::size_t consumed = 0;
        NOVA_CHECK_EQ(nova::Http::Http2::parseFrame(wire, first, consumed), 1);
        NOVA_CHECK_EQ(static_cast<int>(first.type), static_cast<int>(nova::Http::Http2::FrameSettings));
        NOVA_CHECK_EQ(first.streamId, static_cast<std::uint32_t>(0));

        nova::Http::Hpack::Decoder decoder;   // server ke encoder ka jodidar
        wire.clear();
        conn.feed(clientRequestWire("/nova.echo.Echo/Say", nova::Grpc::encodeMessage("hello")));
        NOVA_CHECK_TRUE(conn.prefaceSeen());
        NOVA_CHECK_FALSE(conn.failed());
        NOVA_CHECK_EQ(conn.requestCount(), static_cast<std::size_t>(1));

        const Wire res = decodeWire(wire, decoder);
        NOVA_CHECK_EQ(res.headersFrames, 2);                       // response headers + trailers
        NOVA_CHECK_EQ(res.dataFrames, 1);
        NOVA_CHECK_STR_EQ(res.header(":status"), std::string("200"));
        NOVA_CHECK_STR_EQ(res.header("content-type"), std::string("application/grpc"));
        NOVA_CHECK_STR_EQ(res.trailer("grpc-status"), std::string("0"));
        NOVA_CHECK_TRUE(res.trailerEndStream);
        NOVA_CHECK_FALSE(res.dataEndStream);
        NOVA_CHECK_STR_EQ(res.body, nova::Grpc::encodeMessage("hello"));

        std::string payload;
        std::size_t used = 0;
        NOVA_CHECK_TRUE(nova::Grpc::decodeMessage(res.body, payload, used) == FrameStatus::Ok);
        NOVA_CHECK_STR_EQ(payload, std::string("hello"));

        // unknown path -> UNIMPLEMENTED (12), koi DATA nahi
        wire.clear();
        conn.feed(clientRequestWire("/kisi.aur.Service/Nope", nova::Grpc::encodeMessage("x"), false));
        const Wire unknown = decodeWire(wire, decoder);
        NOVA_CHECK_STR_EQ(unknown.header(":status"), std::string("200"));
        NOVA_CHECK_STR_EQ(unknown.trailer("grpc-status"), std::string("12"));
        NOVA_CHECK_TRUE(unknown.trailerEndStream);
        NOVA_CHECK_TRUE(unknown.body.empty());
        NOVA_CHECK_EQ(unknown.dataFrames, 0);
        NOVA_CHECK_EQ(conn.requestCount(), static_cast<std::size_t>(2));

        // handler ne error diya -> wahi status + percent-encoded message
        wire.clear();
        conn.feed(clientRequestWire("/nova.echo.Echo/Missing", nova::Grpc::encodeMessage("x"), false));
        const Wire missing = decodeWire(wire, decoder);
        NOVA_CHECK_STR_EQ(missing.trailer("grpc-status"), std::string("5"));
        NOVA_CHECK_STR_EQ(missing.trailer("grpc-message"), std::string("user nahi mila"));
        NOVA_CHECK_TRUE(missing.body.empty());

        // handler ne exception phenka -> INTERNAL (13)
        wire.clear();
        conn.feed(clientRequestWire("/nova.echo.Echo/Boom", nova::Grpc::encodeMessage("x"), false));
        const Wire boom = decodeWire(wire, decoder);
        NOVA_CHECK_STR_EQ(boom.trailer("grpc-status"), std::string("13"));
        NOVA_CHECK_TRUE(boom.body.empty());

        // khaali body (framed message hi nahi) -> INTERNAL
        wire.clear();
        conn.feed(clientRequestWire("/nova.echo.Echo/Say", "", false));
        const Wire emptyBody = decodeWire(wire, decoder);
        NOVA_CHECK_STR_EQ(emptyBody.trailer("grpc-status"), std::string("13"));
        NOVA_CHECK_FALSE(conn.failed());
    }

    {
        // galat preface -> connection fail
        const Registry registry = makeEchoRegistry();
        std::string wire;
        ServerConnection conn(registry, [&wire](const std::string& bytes) { wire += bytes; });
        conn.start();
        conn.feed("GET / HTTP/1.1\r\nHost: x\r\n\r\n");
        NOVA_CHECK_TRUE(conn.failed());
        NOVA_CHECK_FALSE(conn.prefaceSeen());
    }

    // ============================================================
    //  5. asli socket: 127.0.0.1 par server + Grpc::Client
    // ============================================================
    {
        bool sawContentLength = false;
        Server server;
        {
            Service echo("nova.echo.Echo");
            echo.addMethod("Say", [&sawContentLength](const std::string& request, std::string& response,
                                                      const Metadata& metadata) -> Status {
                sawContentLength = metadata.find("content-length") != metadata.end();
                response = request;
                return Status::success();
            });
            echo.addMethod("Upper", [](const std::string& request, std::string& response,
                                       const Metadata&) -> Status {
                response = request;
                for (char& c : response) {
                    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
                }
                return Status::success();
            });
            echo.addMethod("Missing", [](const std::string&, std::string&, const Metadata&) -> Status {
                return Status(Code::NotFound, "user nahi mila");
            });
            echo.addMethod("Boom", [](const std::string&, std::string&, const Metadata&) -> Status {
                throw std::runtime_error("boom");
            });
            NOVA_CHECK_TRUE(server.registry().registerService(std::move(echo)));
        }
        NOVA_CHECK_EQ(server.registry().methodCount(), static_cast<std::size_t>(4));

        NOVA_CHECK_TRUE(server.listen("127.0.0.1", 0));          // port 0 -> OS se
        NOVA_CHECK_TRUE(server.running());
        NOVA_CHECK_TRUE(server.port() > 0);

        nova::Grpc::Client client;
        client.setHost("127.0.0.1").setPort(server.port()).setTimeout(5000);

        // --- 1) echo: framed response + grpc-status 0 ---
        std::string out;
        Status st = client.call("/nova.echo.Echo/Say", "hello grpc", out);
        NOVA_CHECK_TRUE(st.ok());
        NOVA_CHECK_EQ(st.codeValue(), 0);
        NOVA_CHECK_STR_EQ(out, std::string("hello grpc"));
        NOVA_CHECK_EQ(client.httpStatus(), 200);
        NOVA_CHECK_STR_EQ(nova::Grpc::metadataGet(client.lastTrailers(), "grpc-status"),
                          std::string("0"));
        NOVA_CHECK_STR_EQ(nova::Grpc::metadataGet(client.lastTrailers(), "content-type"),
                          std::string("application/grpc"));
        NOVA_CHECK_TRUE(sawContentLength);   // handler ko request metadata mila

        // --- 2) dusra method, bada payload (10000 byte) ---
        std::string big(10000, 'a');
        std::string bigOut;
        st = client.call("/nova.echo.Echo/Upper", big, bigOut);
        NOVA_CHECK_TRUE(st.ok());
        NOVA_CHECK_EQ(bigOut.size(), static_cast<std::size_t>(10000));
        NOVA_CHECK_EQ(static_cast<int>(bigOut[0]), static_cast<int>('A'));
        NOVA_CHECK_EQ(static_cast<int>(bigOut[9999]), static_cast<int>('A'));

        // --- 3) unknown path -> UNIMPLEMENTED (12) ---
        std::string noneOut = "purana";
        st = client.call("/kisi.aur.Service/Nope", "x", noneOut);
        NOVA_CHECK_FALSE(st.ok());
        NOVA_CHECK_TRUE(st.code() == Code::Unimplemented);
        NOVA_CHECK_EQ(st.codeValue(), 12);
        NOVA_CHECK_TRUE(noneOut.empty());
        NOVA_CHECK_STR_EQ(nova::Grpc::metadataGet(client.lastTrailers(), "grpc-status"),
                          std::string("12"));

        // --- 4) handler error -> NOT_FOUND (5) + message ---
        st = client.call("/nova.echo.Echo/Missing", "x", noneOut);
        NOVA_CHECK_FALSE(st.ok());
        NOVA_CHECK_TRUE(st.code() == Code::NotFound);
        NOVA_CHECK_STR_EQ(st.message(), std::string("user nahi mila"));

        // --- 5) handler exception -> INTERNAL (13) ---
        st = client.call("/nova.echo.Echo/Boom", "x", noneOut);
        NOVA_CHECK_FALSE(st.ok());
        NOVA_CHECK_TRUE(st.code() == Code::Internal);
        NOVA_CHECK_FALSE(st.message().empty());

        // --- 6) protobuf payload (Codec helper) ---
        nova::Protobuf::Schema schema;
        schema.fields.push_back({"id", 1, nova::Protobuf::Type::Int64, false});
        schema.fields.push_back({"name", 2, nova::Protobuf::Type::String, false});
        schema.fields.push_back({"active", 3, nova::Protobuf::Type::Bool, false});
        nova::Json message = nova::Json::object();
        message["id"] = 42;
        message["name"] = "Nova";
        message["active"] = true;
        const std::string requestBytes = nova::Grpc::Codec::encode(schema, message);
        NOVA_CHECK_FALSE(requestBytes.empty());
        std::string responseBytes;
        st = client.call("/nova.echo.Echo/Say", requestBytes, responseBytes);
        NOVA_CHECK_TRUE(st.ok());
        NOVA_CHECK_STR_EQ(responseBytes, requestBytes);
        const nova::Json decoded = nova::Grpc::Codec::decode(schema, responseBytes);
        NOVA_CHECK_STR_EQ(decoded["name"].asString(), std::string("Nova"));
        NOVA_CHECK_EQ(decoded["id"].toInt(), 42);
        NOVA_CHECK_TRUE(decoded["active"].toBool());

        // framed message helper (encodeMessage/decodeMessage)
        const std::string framed = nova::Grpc::Codec::encodeMessage(schema, message);
        NOVA_CHECK_STR_EQ(framed, nova::Grpc::encodeMessage(requestBytes));
        const nova::Json fromFramed = nova::Grpc::Codec::decodeMessage(schema, framed);
        NOVA_CHECK_STR_EQ(fromFramed["name"].asString(), std::string("Nova"));
        NOVA_CHECK_THROWS(nova::Grpc::Codec::decodeMessage(schema, std::string("\x01\x00\x00\x00\x00", 5)));

        // --- 7) khaali response bhi OK rehta hai ---
        std::string emptyOut = "purana";
        st = client.call("/nova.echo.Echo/Say", "", emptyOut);
        NOVA_CHECK_TRUE(st.ok());
        NOVA_CHECK_TRUE(emptyOut.empty());

        // --- 8) band port -> UNAVAILABLE (14) ---
        nova::Grpc::Client dead;
        dead.setHost("127.0.0.1").setPort(1).setTimeout(800);
        std::string deadOut;
        const Status deadStatus = dead.call("/nova.echo.Echo/Say", "x", deadOut);
        NOVA_CHECK_FALSE(deadStatus.ok());
        NOVA_CHECK_TRUE(deadStatus.code() == Code::Unavailable);
        NOVA_CHECK_FALSE(dead.lastError().empty());

        NOVA_CHECK_GE(server.connectionCount(), static_cast<std::size_t>(1));
        server.stop();
        NOVA_CHECK_FALSE(server.running());
    }

    // ============================================================
    //  6. do servers ek saath? nahi — par band server ke baad dobara
    //     listen chalna chahiye
    // ============================================================
    {
        Server server;
        server.registry().addMethod("/nova.echo.Echo/Say", [](const std::string& in, std::string& out,
                                                              const Metadata&) {
            out = "dobara:" + in;
            return Status::success();
        });
        NOVA_CHECK_TRUE(server.listen("127.0.0.1", 0));
        const int firstPort = server.port();
        NOVA_CHECK_TRUE(firstPort > 0);

        nova::Grpc::Client client;
        client.setHost("127.0.0.1").setPort(firstPort).setTimeout(5000);
        std::string out;
        Status st = client.call("/nova.echo.Echo/Say", "x", out);
        NOVA_CHECK_TRUE(st.ok());
        NOVA_CHECK_STR_EQ(out, std::string("dobara:x"));
        server.stop();
        NOVA_CHECK_FALSE(server.running());

        // stop ke baad dobara listen
        NOVA_CHECK_TRUE(server.listen("127.0.0.1", 0));
        client.setPort(server.port());
        out.clear();
        st = client.call("/nova.echo.Echo/Say", "y", out);
        NOVA_CHECK_TRUE(st.ok());
        NOVA_CHECK_STR_EQ(out, std::string("dobara:y"));
        server.stop();
    }
}
NOVA_TEST_END()
