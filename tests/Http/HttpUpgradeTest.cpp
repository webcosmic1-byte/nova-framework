// ============================================================
//  nova::Http — Section C: WEB / HTTP UPGRADE self-check
//
//  1  middleware pipeline (before/after, short-circuit, onion)
//  2  router upgrade (regex param, route(name, params), dump/load, group middleware)
//  3  multipart/form-data upload parsing
//  4  chunked / streaming responses + SSE
//  5  response cache + ETag + Last-Modified (304)
//  6  content negotiation (q-values)
//  7  gzip compression middleware
//  8  graceful shutdown (Server::shutdown + signals)
//  9  HTTP client upgrade (retry, multipart, cookie jar, download, keep-alive)
// 10  benchmark helper
// ============================================================

#include <nova/Test.hpp>

#include <nova/Format/Gzip.hpp>
#include <nova/Http/Bench.hpp>
#include <nova/Http/Client.hpp>
#include <nova/Http/Middleware.hpp>
#include <nova/Http/Multipart.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Http/Signals.hpp>
#include <nova/Http/Stream.hpp>

#include <atomic>
#include <csignal>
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
#  include <unistd.h>
#endif

using namespace nova;
using nova::Http::Request;
using nova::Http::Response;

namespace {

// ek raw socket par request bhejo, poora response (Connection: close) padho
std::string httpRaw(int port, const std::string& request)
{
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) return "";
#else
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return "";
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
        return "";
    }
    ::send(fd, request.data(), static_cast<int>(request.size()), 0);
    std::string out;
    char buffer[4096];
    for (;;) {
        const int n = ::recv(fd, buffer, sizeof(buffer), 0);
        if (n <= 0) break;
        out.append(buffer, static_cast<std::size_t>(n));
        if (out.size() > 512 * 1024) break;
    }
#if defined(_WIN32)
    ::closesocket(fd);
#else
    ::close(fd);
#endif
    return out;
}

// response ka body (headers ke baad ka sab kuch)
std::string bodyOf(const std::string& raw)
{
    const std::size_t pos = raw.find("\r\n\r\n");
    return pos == std::string::npos ? std::string() : raw.substr(pos + 4);
}

} // namespace

NOVA_TEST_MAIN("nova::Http Section C upgrade")
{
#if !defined(_WIN32)
    std::signal(SIGPIPE, SIG_IGN);      // band socket par likhne se test process na mare
#endif
    // ============================================================
    //  1. middleware pipeline
    // ============================================================
    {
        Http::MiddlewarePipeline pipeline;
        std::string order;
        pipeline.add("first",
                     [&order](const Request&, Response& res) {
                         order += "b1;";
                         res.setHeader("X-First", "1");
                         return true;
                     },
                     [&order](const Request&, Response&) { order += "a1;"; });
        pipeline.add("second",
                     [&order](const Request&, Response&) {
                         order += "b2;";
                         return true;
                     },
                     [&order](const Request&, Response&) { order += "a2;"; });

        NOVA_CHECK_EQ(static_cast<int>(pipeline.size()), 2);
        NOVA_CHECK_TRUE(pipeline.has("first"));
        NOVA_CHECK_FALSE(pipeline.has("third"));
        NOVA_CHECK_FALSE(pipeline.empty());

        Request req = Request::create("GET", "/x");
        Response res;
        bool handlerRan = false;
        const bool proceeded = pipeline.runAll(req, res, [&]() {
            handlerRan = true;
            order += "handler;";
        });
        NOVA_CHECK_TRUE(proceeded);
        NOVA_CHECK_TRUE(handlerRan);
        NOVA_CHECK_STR_EQ(order, "b1;b2;handler;a1;a2;");
        NOVA_CHECK_STR_EQ(res.header("X-First"), "1");

        // short-circuit: pehla before false -> handler nahi chalta, baaki before bhi nahi
        Http::MiddlewarePipeline guard;
        std::string trace;
        guard.add("deny", [&trace](const Request&, Response& res) {
            trace += "deny;";
            res.setStatus(401);
            return false;
        });
        guard.add("never", [&trace](const Request&, Response&) {
            trace += "never;";
            return true;
        });
        Response blocked;
        bool ran = false;
        const bool ok = guard.runAll(req, blocked, [&]() { ran = true; });
        NOVA_CHECK_FALSE(ok);
        NOVA_CHECK_FALSE(ran);
        NOVA_CHECK_STR_EQ(trace, "deny;");
        NOVA_CHECK_EQ(blocked.status(), 401);

        // onion style: layer ke andar next() -> handler
        std::vector<Http::OnionMiddleware> layers;
        std::string onion;
        layers.push_back([&onion](const Request&, Response&, Http::NextFn next) {
            onion += "in;";
            next();
            onion += "out;";
        });
        layers.push_back([&onion](const Request&, Response&, Http::NextFn next) {
            onion += "in2;";
            next();
            onion += "out2;";
        });
        Http::MiddlewarePipeline::runOnion(layers, req, res, [&]() { onion += "handler;"; });
        NOVA_CHECK_STR_EQ(onion, "in;in2;handler;out2;out;");

        // onion me next() na bulao = short-circuit
        std::vector<Http::OnionMiddleware> stopper;
        stopper.push_back([](const Request&, Response& res, Http::NextFn) {
            res.setStatus(403);
        });
        bool innerRan = false;
        Http::MiddlewarePipeline::runOnion(stopper, req, res, [&]() { innerRan = true; });
        NOVA_CHECK_FALSE(innerRan);
    }

    // ============================================================
    //  2. router upgrade
    // ============================================================
    {
        Router router;
        router.get("/user/{id:\\d+}", [](const Request& req, Response& res) {
            res.setBody("num " + req.param("id"));
        });
        router.get("/user/{slug}", [](const Request& req, Response& res) {
            res.setBody("slug " + req.param("slug"));
        });

        {
            Request req = Request::create("GET", "/user/42");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.body(), "num 42");
        }
        {
            Request req = Request::create("GET", "/user/nova");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.body(), "slug nova");
        }

        // optional param + named route + route(name, params) alias
        Router named;
        named.get("/post/{id}/comment/{cid?}", [](const Request&, Response& res) {
            res.setBody("ok");
        }).name("post.comment");
        NOVA_CHECK_STR_EQ(named.route("post.comment", {{"id", "7"}, {"cid", "9"}}),
                          "/post/7/comment/9");
        NOVA_CHECK_STR_EQ(named.route("post.comment", {{"id", "7"}}), "/post/7/comment");
        NOVA_CHECK_STR_EQ(named.url("post.comment", {{"id", "7"}}), "/post/7/comment");
        NOVA_CHECK_STR_EQ(named.route("nope", {{"id", "7"}}), "");

        // group prefix + group middleware + per-route middleware
        Router grouped;
        int groupHits = 0;
        grouped.use("count", [&groupHits](const Request&, Response&) {
            ++groupHits;
            return true;
        });
        grouped.group("/api", {"count"}, [](Router& r) {
            r.get("/health", [](const Request&, Response& res) { res.setBody("healthy"); })
                .name("api.health");
        });
        NOVA_CHECK_TRUE(grouped.has("GET", "/api/health"));
        NOVA_CHECK_FALSE(grouped.has("GET", "/health"));
        {
            Request req = Request::create("GET", "/api/health");
            Response res;
            NOVA_CHECK_TRUE(grouped.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.body(), "healthy");
            NOVA_CHECK_EQ(groupHits, 1);
        }
        NOVA_CHECK_STR_EQ(grouped.url("api.health"), "/api/health");

        // anonymous per-route middleware + global after hook
        Router anon;
        std::string marks;
        anon.useAfter([&marks](const Request&, Response& res) {
            marks += "after;";
            res.setHeader("X-After", "yes");
        });
        anon.get("/one", [&marks](const Request&, Response& res) {
            marks += "handler;";
            res.setBody("one");
        }).middlewareFn([&marks](const Request&, Response&) {
            marks += "mw;";
            return true;
        });
        {
            Request req = Request::create("GET", "/one");
            Response res;
            NOVA_CHECK_TRUE(anon.dispatch(req, res));
            NOVA_CHECK_STR_EQ(marks, "mw;handler;after;");
            NOVA_CHECK_STR_EQ(res.header("X-After"), "yes");
        }

        // route cache: dump -> load -> matching wahi
        const std::string dump = named.dumpRoutes();
        NOVA_CHECK_TRUE(dump.find("/post/{id}/comment/{cid?}") != std::string::npos);
        Router cached;
        std::string error;
        NOVA_CHECK_TRUE(cached.loadRoutes(dump, &error));
        NOVA_CHECK_EQ(static_cast<int>(cached.routeCount()), 1);
        NOVA_CHECK_TRUE(cached.has("GET", "/post/3/comment/4"));
        NOVA_CHECK_TRUE(cached.hasRoute("post.comment"));
        NOVA_CHECK_FALSE(cached.loadRoutes("{not json", &error));
    }

    // ============================================================
    //  3. multipart upload parsing
    // ============================================================
    {
        const std::string boundary = "----novaTest123";
        std::string binary;
        binary += '\x00';
        binary += "\r\n\r\n";           // body ke andar CRLF CRLF — binary safe hona chahiye
        binary += '\xff';
        binary += "tail";

        std::string body;
        body += "--" + boundary + "\r\n";
        body += "Content-Disposition: form-data; name=\"title\"\r\n\r\n";
        body += "hello world\r\n";
        body += "--" + boundary + "\r\n";
        body += "Content-Disposition: form-data; name=\"avatar\"; filename=\"pic.bin\"\r\n";
        body += "Content-Type: application/octet-stream\r\n\r\n";
        body += binary;
        body += "\r\n";
        body += "--" + boundary + "--\r\n";

        Http::MultipartForm form;
        std::string error;
        const std::string contentType = "multipart/form-data; boundary=" + boundary;
        NOVA_CHECK_TRUE(Http::MultipartForm::parse(body, contentType, form, &error));
        NOVA_CHECK_EQ(static_cast<int>(form.fieldCount()), 1);
        NOVA_CHECK_EQ(static_cast<int>(form.fileCount()), 1);
        NOVA_CHECK_STR_EQ(form.field("title"), "hello world");
        NOVA_CHECK_TRUE(form.hasField("title"));
        NOVA_CHECK_FALSE(form.hasField("nope"));
        NOVA_CHECK_STR_EQ(form.field("nope", "fallback"), "fallback");
        NOVA_CHECK_TRUE(form.hasFile("avatar"));
        const Http::UploadedFile* file = form.file("avatar");
        NOVA_CHECK_TRUE(file != nullptr);
        if (file != nullptr) {
            NOVA_CHECK_STR_EQ(file->filename, "pic.bin");
            NOVA_CHECK_STR_EQ(file->contentType, "application/octet-stream");
            NOVA_CHECK_EQ(static_cast<int>(file->size()), static_cast<int>(binary.size()));
            NOVA_CHECK_TRUE(file->data == binary);
        }
        NOVA_CHECK_EQ(static_cast<int>(form.filesFor("avatar").size()), 1);

        // quoted boundary
        Http::MultipartForm quoted;
        const std::string quotedType = "multipart/form-data; boundary=\"" + boundary + "\"";
        NOVA_CHECK_TRUE(Http::MultipartForm::parse(body, quotedType, quoted, &error));
        NOVA_CHECK_STR_EQ(quoted.field("title"), "hello world");

        // galat content type -> false + error text
        Http::MultipartForm bad;
        NOVA_CHECK_FALSE(Http::MultipartForm::parse(body, "application/json", bad, &error));
        NOVA_CHECK_FALSE(error.empty());

        // Request se seedha parse
        Request req = Request::create("POST", "/upload");
        req.setHeader("Content-Type", contentType);
        req.setBody(body);
        Http::MultipartForm fromReq;
        NOVA_CHECK_TRUE(Http::MultipartForm::parseRequest(req, fromReq));
        NOVA_CHECK_STR_EQ(fromReq.field("title"), "hello world");

        // ek hi field ke do files
        std::string multi;
        multi += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"f\"; filename=\"a.txt\"\r\n\r\none\r\n";
        multi += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"f\"; filename=\"b.txt\"\r\n\r\ntwo\r\n";
        multi += "--" + boundary + "--\r\n";
        Http::MultipartForm two;
        NOVA_CHECK_TRUE(Http::MultipartForm::parse(multi, contentType, two));
        NOVA_CHECK_EQ(static_cast<int>(two.filesFor("f").size()), 2);
        NOVA_CHECK_STR_EQ(two.file("f")->data, "one");
    }

    // ============================================================
    //  4. chunked streaming + SSE
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(Http::Stream::chunk("hello"), "5\r\nhello\r\n");
        NOVA_CHECK_STR_EQ(Http::Stream::chunk(std::string(16, 'x')), "10\r\nxxxxxxxxxxxxxxxx\r\n");
        NOVA_CHECK_STR_EQ(Http::Stream::chunk(""), "");
        NOVA_CHECK_STR_EQ(Http::Stream::last(), "0\r\n\r\n");
        NOVA_CHECK_STR_EQ(Http::Stream::encode({"ab", "cde"}), "2\r\nab\r\n3\r\ncde\r\n0\r\n\r\n");

        std::vector<std::string> chunks;
        NOVA_CHECK_TRUE(Http::Stream::decode("2\r\nab\r\n3\r\ncde\r\n0\r\n\r\n", chunks));
        NOVA_CHECK_EQ(static_cast<int>(chunks.size()), 2);
        NOVA_CHECK_STR_EQ(chunks[0], "ab");
        NOVA_CHECK_STR_EQ(chunks[1], "cde");
        std::vector<std::string> broken;
        NOVA_CHECK_FALSE(Http::Stream::decode("zz\r\nab\r\n", broken));

        Http::ChunkWriter writer;
        NOVA_CHECK_TRUE(writer.empty());
        writer.write("pehla");
        writer.write("dusra");
        writer.writeRaw(": sse comment\n\n");
        NOVA_CHECK_EQ(static_cast<int>(writer.chunkCount()), 3);
        NOVA_CHECK_EQ(static_cast<int>(writer.bytesWritten()), 5 + 5 + 15);
        NOVA_CHECK_TRUE(writer.buffer().find("5\r\npehla\r\n") == 0);

        std::string sink;
        Http::ChunkWriter outside(&sink);
        outside.write("x");
        NOVA_CHECK_STR_EQ(sink, "1\r\nx\r\n");

        // SSE format
        NOVA_CHECK_STR_EQ(std::string(Http::Sse::contentType()), "text/event-stream");
        NOVA_CHECK_STR_EQ(Http::Sse::event("hello"), "data: hello\n\n");
        NOVA_CHECK_STR_EQ(Http::Sse::event("hello", "greet"), "event: greet\ndata: hello\n\n");
        NOVA_CHECK_STR_EQ(Http::Sse::event("hello", "greet", "7"), "event: greet\nid: 7\ndata: hello\n\n");
        NOVA_CHECK_STR_EQ(Http::Sse::event("a\nb"), "data: a\ndata: b\n\n");
        NOVA_CHECK_STR_EQ(Http::Sse::event("hi", "", "", 3000), "retry: 3000\ndata: hi\n\n");
        NOVA_CHECK_STR_EQ(Http::Sse::comment("ping"), ": ping\n\n");
        NOVA_CHECK_STR_EQ(Http::Sse::retry(500), "retry: 500\n\n");

        // Response streaming hooks
        Response res;
        NOVA_CHECK_FALSE(res.isChunked());
        res.setChunked([](Http::ChunkWriter& out) {
            out.write("a");
            out.write("bb");
        });
        NOVA_CHECK_TRUE(res.isChunked());
        NOVA_CHECK_TRUE(static_cast<bool>(res.chunkCallback()));
        Http::ChunkWriter probe;
        res.chunkCallback()(probe);
        NOVA_CHECK_STR_EQ(probe.buffer() + Http::Stream::last(), "1\r\na\r\n2\r\nbb\r\n0\r\n\r\n");
        res.setSseHeaders();
        NOVA_CHECK_STR_EQ(res.header("Content-Type"), "text/event-stream");
    }

    // ============================================================
    //  5. response cache + ETag + Last-Modified
    // ============================================================
    {
        NOVA_CHECK_EQ(static_cast<int>(Http::fnv1a64Hex("abc").size()), 16);
        NOVA_CHECK_STR_EQ(Http::fnv1a64Hex("abc"), Http::fnv1a64Hex("abc"));
        NOVA_CHECK_STR_NE(Http::fnv1a64Hex("abc"), Http::fnv1a64Hex("abd"));
        NOVA_CHECK_STR_EQ(Http::makeEtag("body"), "\"" + Http::fnv1a64Hex("body") + "\"");
        NOVA_CHECK_TRUE(Http::etagMatches("\"x\"", "\"x\""));
        NOVA_CHECK_TRUE(Http::etagMatches("W/\"x\"", "\"x\""));
        NOVA_CHECK_TRUE(Http::etagMatches("*", "\"x\""));
        NOVA_CHECK_FALSE(Http::etagMatches("\"y\"", "\"x\""));

        NOVA_CHECK_STR_EQ(Http::httpDate(0), "Thu, 01 Jan 1970 00:00:00 GMT");
        std::int64_t parsed = 0;
        NOVA_CHECK_TRUE(Http::parseHttpDate("Thu, 01 Jan 1970 00:00:00 GMT", parsed));
        NOVA_CHECK_EQ(static_cast<long long>(parsed), 0);
        NOVA_CHECK_STR_EQ(Http::httpDate(784111777), "Sun, 06 Nov 1994 08:49:37 GMT");
        NOVA_CHECK_FALSE(Http::parseHttpDate("garbage", parsed));

        Router router;
        Http::CacheOptions options;
        options.lastModified = true;
        options.lastModifiedEpoch = 1700000000;
        router.use(Http::responseCache(options));
        router.get("/data", [](const Request&, Response& res) {
            res.setContentType("text/plain").setBody("cache me");
        });

        {
            Request req = Request::create("GET", "/data");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.body(), "cache me");
            NOVA_CHECK_STR_EQ(res.etag(), Http::makeEtag("cache me"));
            NOVA_CHECK_STR_EQ(res.header("Last-Modified"), Http::httpDate(1700000000));
            NOVA_CHECK_STR_EQ(res.cacheControl(), "public, max-age=60");
        }
        {
            // If-None-Match -> 304, body khali
            Request req = Request::create("GET", "/data");
            req.setHeader("If-None-Match", Http::makeEtag("cache me"));
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_EQ(res.status(), 304);
            NOVA_CHECK_EQ(static_cast<int>(res.bodySize()), 0);
            NOVA_CHECK_STR_EQ(res.etag(), Http::makeEtag("cache me"));
        }
        {
            // purana etag -> 200 with body
            Request req = Request::create("GET", "/data");
            req.setHeader("If-None-Match", "\"purana\"");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_EQ(res.status(), 200);
            NOVA_CHECK_STR_EQ(res.body(), "cache me");
        }
        {
            // If-Modified-Since >= lastModified -> 304
            Request req = Request::create("GET", "/data");
            req.setHeader("If-Modified-Since", Http::httpDate(1700000000));
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_EQ(res.status(), 304);
        }
        {
            // If-Modified-Since purana -> 200
            Request req = Request::create("GET", "/data");
            req.setHeader("If-Modified-Since", Http::httpDate(1600000000));
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_EQ(res.status(), 200);
        }
    }

    // ============================================================
    //  6. content negotiation
    // ============================================================
    {
        const std::vector<Http::AcceptType> parsedAccept =
            Http::ContentNegotiator::parse("text/html;q=0.5, application/json;q=0.9, */*;q=0.1");
        NOVA_CHECK_EQ(static_cast<int>(parsedAccept.size()), 3);
        NOVA_CHECK_STR_EQ(parsedAccept[0].type, "application/json");
        NOVA_CHECK_NEAR(parsedAccept[0].q, 0.9, 1e-9);
        NOVA_CHECK_STR_EQ(parsedAccept[1].type, "text/html");
        NOVA_CHECK_STR_EQ(parsedAccept[2].type, "*/*");

        const std::vector<std::string> offers = {"application/json", "application/xml", "text/html"};
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("application/xml", offers), "application/xml");
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("text/html, application/json;q=0.8", offers),
                          "text/html");
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("application/json;q=0.9, text/html;q=0.4", offers),
                          "application/json");
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("text/*", offers), "text/html");
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("*/*", offers), "application/json");
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("", offers), "application/json");
        NOVA_CHECK_STR_EQ(Http::ContentNegotiator::best("image/png", offers), "");
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("text/html;q=0.7", "text/html"), 0.7, 1e-9);
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("application/json", "text/html"), 0.0, 1e-9);
        NOVA_CHECK_NEAR(Http::ContentNegotiator::qualityFor("*/*", "text/html"), 1.0, 1e-9);

        Router router;
        router.use(Http::contentNegotiation(Http::NegotiationOptions{}));
        router.get("/doc", [](const Request&, Response& res) {
            res.setContentType("application/json").setBody("{}");
        });
        {
            Request req = Request::create("GET", "/doc");
            req.setHeader("Accept", "application/xml");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_EQ(res.status(), 200);
            NOVA_CHECK_STR_EQ(res.contentType(), "application/xml");
            NOVA_CHECK_STR_EQ(res.header("X-Negotiated-Type"), "application/xml");
            NOVA_CHECK_TRUE(res.header("Vary").find("Accept") != std::string::npos);
        }
        {
            // ?format=json shortcut
            Request req = Request::create("GET", "/doc?format=json");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.contentType(), "application/json");
        }
        {
            // kuch bhi match nahi -> 406
            Request req = Request::create("GET", "/doc");
            req.setHeader("Accept", "image/png");
            Response res;
            router.dispatch(req, res);          // route mila, middleware ne rok diya
            NOVA_CHECK_EQ(res.status(), 406);
        }
    }

    // ============================================================
    //  7. gzip compression middleware
    // ============================================================
    {
        Router router;
        Http::CompressionOptions options;
        options.minSize = 64;
        router.use(Http::gzipCompression(options));
        const std::string payload = std::string(2000, 'a');
        router.get("/big", [payload](const Request&, Response& res) {
            res.setContentType("text/plain").setBody(payload);
        });
        router.get("/small", [](const Request&, Response& res) {
            res.setContentType("text/plain").setBody("chhota");
        });

        {
            Request req = Request::create("GET", "/big");
            req.setHeader("Accept-Encoding", "gzip, deflate");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.header("Content-Encoding"), "gzip");
            NOVA_CHECK_TRUE(res.header("Vary").find("Accept-Encoding") != std::string::npos);
            NOVA_CHECK_TRUE(res.bodySize() < payload.size());
            NOVA_CHECK_STR_EQ(Gzip::decompress(res.body()), payload);
            NOVA_CHECK_STR_EQ(res.header("Content-Length"), std::to_string(res.bodySize()));
        }
        {
            // Accept-Encoding nahi -> plain body
            Request req = Request::create("GET", "/big");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.header("Content-Encoding"), "");
            NOVA_CHECK_STR_EQ(res.body(), payload);
        }
        {
            // gzip;q=0 -> compress nahi
            Request req = Request::create("GET", "/big");
            req.setHeader("Accept-Encoding", "gzip;q=0");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.header("Content-Encoding"), "");
        }
        {
            // minSize se chhota body -> compress nahi
            Request req = Request::create("GET", "/small");
            req.setHeader("Accept-Encoding", "gzip");
            Response res;
            NOVA_CHECK_TRUE(router.dispatch(req, res));
            NOVA_CHECK_STR_EQ(res.header("Content-Encoding"), "");
            NOVA_CHECK_STR_EQ(res.body(), "chhota");
        }
    }

    // ============================================================
    //  8 + 9 + 10. live server: streaming, client upgrade, bench
    // ============================================================
    {
        Router router;
        router.get("/ping", [](const Request&, Response& res) { res.setBody("pong"); });
        router.get("/stream", [](const Request&, Response& res) {
            res.setChunked([](Http::ChunkWriter& out) {
                out.write("pehla");
                out.write("dusra");
            });
        });
        router.get("/sse", [](const Request&, Response& res) {
            res.setSseHeaders();
            res.setChunked([](Http::ChunkWriter& out) {
                out.writeRaw(Http::Sse::event("namaste", "greet", "1"));
                out.writeRaw(Http::Sse::event("bye", "bye"));
            });
        });

        std::atomic<int> flaky{0};
        router.get("/flaky", [&flaky](const Request&, Response& res) {
            if (flaky.fetch_add(1) < 2) {
                res.setStatus(500).setBody("boom");
                return;
            }
            res.setBody("theek");
        });

        router.post("/upload", [](const Request& req, Response& res) {
            Http::MultipartForm form;
            std::string error;
            if (!Http::MultipartForm::parseRequest(req, form, &error)) {
                res.setStatus(400).setBody("bad: " + error);
                return;
            }
            std::string out = form.field("title") + "|";
            const Http::UploadedFile* file = form.file("doc");
            out += file != nullptr ? file->filename + ":" + std::to_string(file->size()) : "none";
            res.setContentType("text/plain").setBody(out);
        });

        router.get("/set-cookie", [](const Request&, Response& res) {
            res.setCookie("sid", "abc123").setBody("ok");
        });
        router.get("/cookie-echo", [](const Request& req, Response& res) {
            res.setBody(req.header("Cookie"));
        });
        router.get("/big", [](const Request&, Response& res) {
            res.setBody(std::string(5000, 'z'));
        });

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setThreads(2);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();
        NOVA_CHECK_TRUE(port > 0);

        // ---- chunked response over the wire ----
        const std::string raw =
            httpRaw(port, "GET /stream HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
        NOVA_CHECK_TRUE(raw.find("200 OK") != std::string::npos);
        NOVA_CHECK_TRUE(raw.find("Transfer-Encoding: chunked") != std::string::npos);
        NOVA_CHECK_TRUE(raw.find("Content-Length") == std::string::npos);
        {
            std::vector<std::string> parts;
            NOVA_CHECK_TRUE(Http::Stream::decode(bodyOf(raw), parts));
            NOVA_CHECK_EQ(static_cast<int>(parts.size()), 2);
            NOVA_CHECK_STR_EQ(parts[0], "pehla");
            NOVA_CHECK_STR_EQ(parts[1], "dusra");
        }
        // ---- SSE over the wire ----
        const std::string sse =
            httpRaw(port, "GET /sse HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
        NOVA_CHECK_TRUE(sse.find("Content-Type: text/event-stream") != std::string::npos);
        NOVA_CHECK_TRUE(bodyOf(sse).find("event: greet") != std::string::npos);
        NOVA_CHECK_TRUE(bodyOf(sse).find("data: namaste") != std::string::npos);

        // ---- client: basic get ----
        Http::Client client(server.address());
        const Http::ClientResponse ping = client.get("/ping");
        NOVA_CHECK_TRUE(ping.ok());
        NOVA_CHECK_STR_EQ(ping.body(), "pong");
        NOVA_CHECK_EQ(ping.status(), 200);

        // ---- client: retry on 5xx ----
        client.retry(3, 1);
        const Http::ClientResponse flakyRes = client.get("/flaky");
        NOVA_CHECK_TRUE(flakyRes.ok());
        NOVA_CHECK_STR_EQ(flakyRes.body(), "theek");
        NOVA_CHECK_EQ(flaky.fetch_add(0), 3);
        client.retry(0, 0);

        // ---- client: multipart upload ----
        std::vector<Http::MultipartPart> parts;
        Http::MultipartPart title;
        title.name = "title";
        title.data = "mera document";
        parts.push_back(title);
        Http::MultipartPart doc;
        doc.name = "doc";
        doc.filename = "note.txt";
        doc.contentType = "text/plain";
        doc.data = "file ka data";
        parts.push_back(doc);
        const Http::ClientResponse uploaded = client.postMultipart("/upload", parts);
        NOVA_CHECK_TRUE(uploaded.ok());
        NOVA_CHECK_STR_EQ(uploaded.body(), "mera document|note.txt:12");

        // ---- client: cookie jar ----
        Http::CookieJar jar;
        Http::Client jarClient(server.address());
        jarClient.cookieJar(&jar);
        NOVA_CHECK_TRUE(jarClient.get("/set-cookie").ok());
        NOVA_CHECK_TRUE(jar.has("sid"));
        NOVA_CHECK_STR_EQ(jar.get("sid"), "abc123");
        NOVA_CHECK_STR_EQ(jarClient.get("/cookie-echo").body(), "sid=abc123");
        NOVA_CHECK_STR_EQ(jar.header(), "sid=abc123");
        NOVA_CHECK_EQ(static_cast<int>(jar.size()), 1);
        jar.set("theme", "dark");
        NOVA_CHECK_STR_EQ(jar.header(), "sid=abc123; theme=dark");
        jar.clear();
        NOVA_CHECK_TRUE(jar.cookies().empty());

        // ---- client: streaming download ----
        Http::Client dlClient(server.address());
        std::string downloaded;
        const Http::ClientResponse dl = dlClient.download(
            "/big", [&downloaded](const char* data, std::size_t length) {
                downloaded.append(data, length);
                return true;
            });
        NOVA_CHECK_TRUE(dl.ok());
        NOVA_CHECK_EQ(static_cast<int>(downloaded.size()), 5000);
        NOVA_CHECK_STR_EQ(downloaded, std::string(5000, 'z'));
        NOVA_CHECK_TRUE(dlClient.keepAlive(true).get("/ping").ok());

        // ---- 10. benchmark ----
        const Http::BenchResult bench = Http::Bench::httpGet("127.0.0.1", port, "/ping", 20);
        NOVA_CHECK_EQ(static_cast<int>(bench.requests), 20);
        NOVA_CHECK_EQ(static_cast<int>(bench.completed), 20);
        NOVA_CHECK_EQ(static_cast<int>(bench.failed), 0);
        NOVA_CHECK_TRUE(bench.requestsPerSecond > 0.0);
        NOVA_CHECK_TRUE(bench.elapsedMs > 0.0);
        std::uint64_t microIterations = 0;
        const double ops = Http::Bench::micro("increment", 100, [&microIterations] {
            ++microIterations;
        });
        NOVA_CHECK_EQ(microIterations, static_cast<std::uint64_t>(100));
        NOVA_CHECK_TRUE(ops > 0.0);

        // ---- 8. graceful shutdown + signals ----
        NOVA_CHECK_TRUE(Http::GracefulShutdown::install(&server));
        Http::GracefulShutdown::reset();
        NOVA_CHECK_FALSE(Http::GracefulShutdown::triggered());
        NOVA_CHECK_TRUE(server.shutdown(2000));
        NOVA_CHECK_FALSE(server.isRunning());
        NOVA_CHECK_EQ(static_cast<int>(server.activeConnections()), 0);
        Http::GracefulShutdown::trigger();
        NOVA_CHECK_TRUE(Http::GracefulShutdown::triggered());
        Http::GracefulShutdown::uninstall();
        Http::GracefulShutdown::reset();
    }
}

NOVA_TEST_END()
