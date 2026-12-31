// ============================================================
//  tests/Ai/AiStreamTest.cpp — Section F: asli POST streaming
//
//  Yahan tak nova::Http::Client ke paas sirf GET streaming (download)
//  tha, isliye HttpTransport::sendStream() poora SSE body ek hi tukde
//  me deta tha — delta tab tak nahi aata tha jab tak jawab poora na aa jaye.
//
//  Ab POST stream hota hai. Is test ka server nova::Http::Server hai
//  (127.0.0.1:0 par), handler SSE ko kai chunks me thoda-thoda delay se
//  likhta hai. Sab kuch OFFLINE — sirf loopback.
// ============================================================

#include <nova/Ai/AiError.hpp>
#include <nova/Ai/Client.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Types.hpp>
#include <nova/Http/Client.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Http/Stream.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Test.hpp>

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace nova;
using namespace nova::Ai;

namespace {

using Clock = std::chrono::steady_clock;

long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch())
        .count();
}

// SSE chunk ka ek delta (OpenAI format — ProviderMapper isi ko samajhta hai)
std::string sseDelta(const std::string& text)
{
    return "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"" + text + "\"}}]}\n\n";
}

const char* kDone = "data: [DONE]\n\n";

// server ki taraf se "aakhri chunk bhej diya" ka waqt (ms)
std::atomic<long long> gLastChunkSentMs{0};
// kitne chunk wire par gaye (server side ginti)
std::atomic<int> gChunksSent{0};
// aakhri request ka path/body/auth — check karne ke liye
std::mutex gGuard;
std::string gSeenPath;
std::string gSeenAuth;
std::string gSeenContentType;

// ============================================================
//  fake AI server — teen endpoint:
//    POST /v1/chat/completions -> SSE, kai chunks me (stream: true)
//    POST /v1/boom             -> 500 chunked (non-2xx streamed)
//    GET  /v1/plain            -> normal body (fallback + plain client test)
// ============================================================
// failChat = true -> /v1/chat/completions khud 500 (chunked) deta hai
bool startFakeAi(Server& server, const std::vector<std::string>& chunks, int delayMs,
                 bool failChat = false)
{
    server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(4);
    server.onRequest([&chunks, delayMs, failChat](const Http::Request& req, Http::Response& res) {
        {
            std::lock_guard<std::mutex> lock(gGuard);
            gSeenPath = req.path();
            gSeenAuth = req.header("Authorization");
            gSeenContentType = req.header("Content-Type");
        }

        if (req.isPost() && req.path() == "/v1/chat/completions") {
            if (failChat) {
                res.setStatus(500);
                res.setContentType("application/json");
                res.setChunked([](Http::ChunkWriter& out) {
                    out.write("{\"error\":{\"message\":\"model down hai\"}}");
                });
                return;
            }
            res.setStatus(200);
            res.setSseHeaders();
            res.setChunked([&chunks, delayMs](Http::ChunkWriter& out) {
                for (std::size_t i = 0; i < chunks.size(); ++i) {
                    out.write(chunks[i]);              // framed chunk -> turant wire par
                    gChunksSent.fetch_add(1);
                    if (i + 1 < chunks.size()) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
                    }
                }
                gLastChunkSentMs.store(nowMs());
            });
            return;
        }

        if (req.isPost() && req.path() == "/v1/boom") {
            // non-2xx bhi streamed — body chunks me hi jaati hai
            res.setStatus(500);
            res.setContentType("application/json");
            res.setChunked([](Http::ChunkWriter& out) {
                out.write("{\"error\":{\"message\":\"server garam hai\"}}");
            });
            return;
        }

        if (req.isGet() && req.path() == "/v1/plain") {
            res = Http::Response::json(Json::parse(R"({"ok":true})"));
            return;
        }

        res.setStatus(404).setBody("nahi mila");
    });
    return server.startAsync();
}

AiConfig localConfig(int port)
{
    AiConfig config;
    config.apiKey = "sk-local";
    config.model = "gpt-4o-mini";
    config.baseUrl = "http://127.0.0.1:" + std::to_string(port) + "/v1";
    config.timeoutSeconds = 10;
    config.maxRetries = 0;
    return config;
}

} // namespace

NOVA_TEST_MAIN("AiStreamTest")
{
    // ============================================================
    //  1. Http::Client::postStream — chunk-by-chunk aata hai
    // ============================================================
    {
        gLastChunkSentMs.store(0);
        gChunksSent.store(0);
        std::vector<std::string> chunks = {sseDelta("Nam"), sseDelta("aste"), sseDelta("!"), kDone};

        Server server;
        NOVA_CHECK_MSG(startFakeAi(server, chunks, 120), "fake AI server start nahi hua");
        const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

        Http::Client client(base);
        client.timeout(10).connectTimeout(5).retry(0).keepAlive(false);
        client.withHeader("X-Test", "stream");

        std::vector<long long> chunkTimes;
        std::string got;
        const Http::ClientResponse res = client.postStream(
            "/v1/chat/completions", R"({"stream":true})", {{"Accept", "text/event-stream"}},
            [&](const char* data, std::size_t length) {
                chunkTimes.push_back(nowMs());
                got.append(data, length);
                return true;
            });

        NOVA_CHECK_EQ(res.status(), 200);
        NOVA_CHECK_TRUE(res.error().empty());
        NOVA_CHECK_STR_EQ(res.header("Content-Type"), "text/event-stream");
        NOVA_CHECK_STR_EQ(got,
                          sseDelta("Nam") + sseDelta("aste") + sseDelta("!") + kDone);

        // (a) tukde alag-alag aaye — ek hi baar me poora body nahi
        NOVA_CHECK_GE(chunkTimes.size(), static_cast<std::size_t>(3));
        // pehla tukda aakhri chunk bhejne se pehle hi client tak pahunch gaya
        NOVA_CHECK_LT(chunkTimes.front(), gLastChunkSentMs.load());
        // aur pehle aur aakhri tukde ke beech asli waqt gap hai (buffer nahi hua)
        NOVA_CHECK_GE(chunkTimes.back() - chunkTimes.front(), 150LL);
        // 2xx stream me body sink kha gaya — response.body() khali rehta hai
        NOVA_CHECK_TRUE(res.body().empty());
        // server ne path/auth/content-type theek dekha
        NOVA_CHECK_STR_EQ(gSeenPath, "/v1/chat/completions");
        NOVA_CHECK_STR_EQ(gSeenContentType, "application/json");

        server.stop();
    }

    // ============================================================
    //  2. AiClient::chatStream — deltas aate-aate callback chalta hai
    // ============================================================
    {
        gLastChunkSentMs.store(0);
        gChunksSent.store(0);
        std::vector<std::string> chunks = {sseDelta("Nam"), sseDelta("aste"), sseDelta(" duniya"),
                                           "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":5,"
                                           "\"completion_tokens\":3,\"total_tokens\":8}}\n\n",
                                           kDone};

        Server server;
        NOVA_CHECK_MSG(startFakeAi(server, chunks, 150), "fake AI server start nahi hua");

        AiClient ai(localConfig(server.boundPort()));

        std::vector<std::string> deltas;
        std::vector<long long> deltaTimes;
        const ChatResponse response = ai.chatStream(
            ChatRequest().withUser("namaste"), [&](const std::string& delta) {
                deltas.push_back(delta);
                deltaTimes.push_back(nowMs());
            });

        // (b) poora text theek joda gaya
        NOVA_CHECK_EQ(deltas.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(deltas[0], "Nam");
        NOVA_CHECK_STR_EQ(response.text, "Namaste duniya");
        NOVA_CHECK_EQ(response.usage.totalTokens, 8);

        // (a) pehla delta aakhri chunk jaane se pehle hi aa gaya
        NOVA_CHECK_LT(deltaTimes.front(), gLastChunkSentMs.load());
        // deltas ek saath nahi aaye — pehle aur aakhri me asli gap hai
        NOVA_CHECK_GE(deltaTimes.back() - deltaTimes.front(), 150LL);

        // SSE ke saath Authorization header bhi gaya (POST streaming path se)
        NOVA_CHECK_STR_EQ(gSeenAuth, "Bearer sk-local");

        server.stop();
    }

    // ============================================================
    //  3. sink false -> transfer wahin band, status/headers phir bhi mile
    // ============================================================
    {
        gLastChunkSentMs.store(0);
        std::vector<std::string> chunks = {sseDelta("ek"), sseDelta("do"), sseDelta("teen"),
                                           sseDelta("char"), kDone};

        Server server;
        NOVA_CHECK_MSG(startFakeAi(server, chunks, 200), "fake AI server start nahi hua");
        const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

        Http::Client client(base);
        client.timeout(10).retry(0);

        int calls = 0;
        const long long started = nowMs();
        const Http::ClientResponse res = client.postStream(
            "/v1/chat/completions", R"({"stream":true})", {},
            [&](const char*, std::size_t) {
                ++calls;
                return false;               // pehle hi tukde par band
            });
        const long long took = nowMs() - started;

        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_EQ(res.status(), 200);              // headers/status mil gaye
        NOVA_CHECK_TRUE(res.error().empty());          // aadha padha jawab = error nahi
        NOVA_CHECK_STR_EQ(res.header("Content-Type"), "text/event-stream");
        // poora stream (5 chunk x 200ms) padhne se kaafi jaldi laut aaya
        NOVA_CHECK_LT(took, 600LL);

        server.stop();
    }

    // ============================================================
    //  4. non-2xx streamed response — status aur error text dono aate hain
    // ============================================================
    {
        std::vector<std::string> chunks = {sseDelta("bekaar")};
        Server server;
        NOVA_CHECK_MSG(startFakeAi(server, chunks, 10), "fake AI server start nahi hua");
        const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

        Http::Client client(base);
        client.timeout(10).retry(0);
        std::string got;
        const Http::ClientResponse res = client.postStream(
            "/v1/boom", "{}", {}, [&](const char* data, std::size_t length) {
                got.append(data, length);
                return true;
            });
        NOVA_CHECK_EQ(res.status(), 500);
        NOVA_CHECK_TRUE(res.failed());
        NOVA_CHECK_FALSE(res.ok());
        NOVA_CHECK_TRUE(res.error().empty());          // transport theek tha, server ne 500 diya
        NOVA_CHECK_STR_EQ(got, R"({"error":{"message":"server garam hai"}})");
        NOVA_CHECK_TRUE(res.body().find("garam") != std::string::npos);   // error text bacha rehta hai

        server.stop();

        // AiClient bhi isi par AiError phenkta hai (stream ke raaste se)
        Server boomServer;
        NOVA_CHECK_MSG(startFakeAi(boomServer, chunks, 10, true), "boom server start nahi hua");
        AiClient ai(localConfig(boomServer.boundPort()));
        bool threw = false;
        int thrownStatus = 0;
        std::string thrownText;
        try {
            ai.chatStream(ChatRequest().withUser("namaste"), nullptr);
        } catch (const AiError& error) {
            threw = true;
            thrownStatus = error.status();
            thrownText = error.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_EQ(thrownStatus, 500);
        // error text streamed body se hi aaya (transport ne 8KB tak yaad rakha)
        NOVA_CHECK_TRUE(thrownText.find("model down hai") != std::string::npos);

        boomServer.stop();
    }

    // ============================================================
    //  5. purana plain HTTP/1.1 client call ab bhi theek hai
    // ============================================================
    {
        std::vector<std::string> chunks = {sseDelta("x"), kDone};
        Server server;
        NOVA_CHECK_MSG(startFakeAi(server, chunks, 10), "fake AI server start nahi hua");
        const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

        Http::Client client(base);
        client.timeout(10).retry(0).keepAlive(true);

        // plain GET (non-streaming)
        const Http::ClientResponse plain = client.get("/v1/plain");
        NOVA_CHECK_EQ(plain.status(), 200);
        NOVA_CHECK_STR_EQ(plain.body(), R"({"ok":true})");
        NOVA_CHECK_TRUE(plain.json()["ok"].toBool());

        // plain POST (non-streaming) — wahi server, 200 SSE body poora aata hai
        const Http::ClientResponse post =
            client.request("POST", "/v1/chat/completions", R"({"stream":false})", "application/json");
        NOVA_CHECK_EQ(post.status(), 200);
        NOVA_CHECK_STR_EQ(post.body(), sseDelta("x") + kDone);

        // keep-alive ke baad wahi client phir se stream kar sake
        std::string got;
        const Http::ClientResponse streamed = client.postStream(
            "/v1/chat/completions", R"({"stream":true})", {},
            [&](const char* data, std::size_t length) {
                got.append(data, length);
                return true;
            });
        NOVA_CHECK_EQ(streamed.status(), 200);
        NOVA_CHECK_STR_EQ(got, sseDelta("x") + kDone);

        // 404 wala rasta bhi pehle jaisa
        const Http::ClientResponse missing = client.get("/v1/kuch-nahi");
        NOVA_CHECK_EQ(missing.status(), 404);
        NOVA_CHECK_STR_EQ(missing.body(), "nahi mila");

        server.stop();
    }

    // ============================================================
    //  6. HttpTransport::sendStream — POST streaming, baaki fallback
    // ============================================================
    {
        std::vector<std::string> chunks = {sseDelta("a"), sseDelta("b"), kDone};
        Server server;
        NOVA_CHECK_MSG(startFakeAi(server, chunks, 100), "fake AI server start nahi hua");
        const std::string base = "http://127.0.0.1:" + std::to_string(server.boundPort());

        HttpTransport transport;

        TransportRequest request;
        request.method = "POST";
        request.url = base + "/v1/chat/completions";
        request.headers["Content-Type"] = "application/json";
        request.headers["Authorization"] = "Bearer sk-local";
        request.body = R"({"stream":true})";
        request.timeoutSeconds = 10;

        std::vector<std::size_t> sizes;
        std::string got;
        const TransportResponse response =
            transport.sendStream(request, [&](const char* data, std::size_t length) {
                sizes.push_back(length);
                got.append(data, length);
                return true;
            });
        NOVA_CHECK_EQ(response.status, 200);
        NOVA_CHECK_TRUE(response.error.empty());
        NOVA_CHECK_STR_EQ(response.header("Content-Type"), "text/event-stream");
        NOVA_CHECK_STR_EQ(got, sseDelta("a") + sseDelta("b") + kDone);
        NOVA_CHECK_GE(sizes.size(), static_cast<std::size_t>(2));   // tukdon me aaya

        // GET par purana fallback — poora body ek hi chunk me
        TransportRequest getRequest;
        getRequest.method = "GET";
        getRequest.url = base + "/v1/plain";
        getRequest.timeoutSeconds = 10;
        int getCalls = 0;
        std::string getBody;
        const TransportResponse getResponse =
            transport.sendStream(getRequest, [&](const char* data, std::size_t length) {
                ++getCalls;
                getBody.append(data, length);
                return true;
            });
        NOVA_CHECK_EQ(getResponse.status, 200);
        NOVA_CHECK_STR_EQ(getBody, R"({"ok":true})");
        NOVA_CHECK_EQ(getCalls, 1);

        server.stop();
    }
}

NOVA_TEST_END()
