// ============================================================
//  tests/Ai/AiMediaTest.cpp — Section F, part 3: media/data API clients
//
//  Chaar clients: Embeddings, Speech (STT + TTS), ImageGen, Moderation.
//  Sab kuch OFFLINE: FakeTransport se canned jawab, aur ek loopback
//  nova::Http::Server (127.0.0.1:0) se asli HTTP round trip. Internet par
//  koi call nahi jaati.
// ============================================================

#include <nova/Ai/Embeddings.hpp>
#include <nova/Ai/ImageGen.hpp>
#include <nova/Ai/Moderation.hpp>
#include <nova/Ai/Speech.hpp>
#include <nova/Ai/Types.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Test.hpp>

#include <mutex>
#include <string>
#include <vector>

using namespace nova;
using namespace nova::Ai;

namespace {

// ============================================================
//  FakeTransport — canned jawab, koi network nahi
// ============================================================
class FakeTransport : public Transport {
public:
    std::vector<TransportRequest> calls;
    std::vector<TransportResponse> replies;      // queue; khali hone par aakhri reply repeat
    TransportResponse last_;
    bool hasLast_ = false;

    FakeTransport& reply(const TransportResponse& response)
    {
        replies.push_back(response);
        return *this;
    }

    FakeTransport& replyJson(const std::string& body, int status = 200)
    {
        TransportResponse response;
        response.status = status;
        response.body = body;
        response.headers["Content-Type"] = "application/json";
        return reply(response);
    }

    // queue me se ek-ek reply nikalta hai; queue khali ho to aakhri reply
    // repeat hota hai (retry tests me kaam aata hai)
    TransportResponse send(const TransportRequest& request) override
    {
        calls.push_back(request);
        if (!replies.empty()) {
            last_ = replies.front();
            replies.erase(replies.begin());
            hasLast_ = true;
            return last_;
        }
        if (hasLast_) return last_;
        TransportResponse none;
        none.status = 0;
        none.error = "FakeTransport: koi reply nahi diya gaya";
        return none;
    }

    const TransportRequest& last() const { return calls.back(); }
    std::string lastBody() const { return calls.empty() ? std::string() : calls.back().body; }
    std::size_t count() const { return calls.size(); }
};

// ek embedding jawab banao; indexes jaan-boojh kar ulte order me dete hain
// taaki client ka sorting test ho jaye
std::string embeddingBody(const std::vector<std::vector<double>>& vectors,
                          const std::vector<int>& indexes, long long promptTokens = 8)
{
    Json data = Json::array();
    for (std::size_t i = 0; i < vectors.size(); ++i) {
        Json embedding = Json::array();
        for (double value : vectors[i]) embedding.pushBack(Json(value));

        Json item = Json::object();
        item["object"] = "embedding";
        item["index"] = indexes[i];
        item["embedding"] = embedding;
        data.pushBack(item);
    }

    Json usage = Json::object();
    usage["prompt_tokens"] = promptTokens;
    usage["total_tokens"] = promptTokens;

    Json body = Json::object();
    body["object"] = "list";
    body["model"] = "text-embedding-3-small";
    body["data"] = data;
    body["usage"] = usage;
    return body.dump();
}

AiConfig testConfig()
{
    AiConfig config;
    config.apiKey = "sk-test";
    config.maxRetries = 0;          // retry test alag se retries on karte hain
    config.timeoutSeconds = 7;
    return config;
}

} // namespace

NOVA_TEST_MAIN("nova::Ai media/data API clients")
// ============================================================
//  1. Embeddings — request mapping (URL, headers, body)
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(embeddingBody({{0.1, 0.2, 0.3}}, {0}));

    EmbeddingsClient emb(testConfig());
    emb.setTransport(fake);

    const EmbeddingResponse res = emb.embeddings("namaste duniya");

    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(1));
    const TransportRequest& req = fake->last();
    NOVA_CHECK_STR_EQ(req.method, "POST");
    NOVA_CHECK_STR_EQ(req.url, "https://api.openai.com/v1/embeddings");
    NOVA_CHECK_STR_EQ(req.header("Authorization"), "Bearer sk-test");
    NOVA_CHECK_STR_EQ(req.header("Content-Type"), "application/json");
    NOVA_CHECK_EQ(req.timeoutSeconds, 7);                 // AiConfig se aaya

    const Json sent = Json::parse(fake->lastBody());
    NOVA_CHECK_STR_EQ(sent["model"].asString(), "text-embedding-3-small");
    NOVA_CHECK_TRUE(sent["input"].isString());            // ek text -> string
    NOVA_CHECK_STR_EQ(sent["input"].asString(), "namaste duniya");
    NOVA_CHECK_FALSE(sent.contains("dimensions"));        // 0 = bheja hi nahi
    NOVA_CHECK_FALSE(sent.contains("encoding_format"));

    // jawab
    NOVA_CHECK_EQ(res.vectors.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(res.vectors[0].size(), static_cast<std::size_t>(3));
    NOVA_CHECK_NEAR(res.vectors[0][1], 0.2, 1e-9);
    NOVA_CHECK_EQ(res.usage.promptTokens, 8);
    NOVA_CHECK_EQ(res.usage.totalTokens, 8);
    NOVA_CHECK_STR_EQ(res.model, "text-embedding-3-small");
    NOVA_CHECK_EQ(emb.requestCount(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(emb.retryCount(), static_cast<std::size_t>(0));
}

// ============================================================
//  2. Embeddings — batch body (input array), dimensions, model override
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(embeddingBody({{1.0, 0.0}, {0.0, 1.0}, {1.0, 1.0}}, {0, 1, 2}, 21));

    AiConfig config = testConfig();
    config.baseUrl = "http://127.0.0.1:9999/v1";          // trailing slash ke bina
    EmbeddingsClient emb(config);
    emb.setTransport(fake);
    emb.setModel("text-embedding-3-large");
    emb.setDimensions(2);

    EmbeddingRequest options;
    options.encodingFormat = "float";
    options.user = "nova-test";
    options.extraBody = Json::object();
    options.extraBody["truncate"] = "END";

    const EmbeddingResponse res = emb.embeddings(std::vector<std::string>{"pehla", "doosra", "teesra"}, options);

    NOVA_CHECK_STR_EQ(fake->last().url, "http://127.0.0.1:9999/v1/embeddings");
    const Json sent = Json::parse(fake->lastBody());
    NOVA_CHECK_TRUE(sent["input"].isArray());
    NOVA_CHECK_EQ(sent["input"].size(), static_cast<std::size_t>(3));
    NOVA_CHECK_STR_EQ(sent["input"][1].asString(), "doosra");
    NOVA_CHECK_STR_EQ(sent["model"].asString(), "text-embedding-3-large");
    NOVA_CHECK_EQ(sent["dimensions"].toInt(), 2);
    NOVA_CHECK_STR_EQ(sent["encoding_format"].asString(), "float");
    NOVA_CHECK_STR_EQ(sent["user"].asString(), "nova-test");
    NOVA_CHECK_STR_EQ(sent["truncate"].asString(), "END");   // extraBody merge hua

    NOVA_CHECK_EQ(res.vectors.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_EQ(res.usage.totalTokens, 21);

    // per-request model override client ke model ko haraata hai
    fake->replyJson(embeddingBody({{1.0}}, {0}));
    EmbeddingRequest overrideModel;
    overrideModel.model = "text-embedding-ada-002";
    emb.embeddings("ek", overrideModel);
    NOVA_CHECK_STR_EQ(Json::parse(fake->lastBody())["model"].asString(), "text-embedding-ada-002");
}

// ============================================================
//  3. Embeddings — batch ordering (data[] ulta aaya, vectors seedha)
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    // indexes: teesre wala pehle, pehla wala aakhir me
    fake->replyJson(embeddingBody({{3.0, 3.0}, {1.0, 1.0}, {2.0, 2.0}}, {2, 0, 1}));

    EmbeddingsClient emb(testConfig());
    emb.setTransport(fake);

    const std::vector<std::vector<double>> vectors = emb.embedBatch({"a", "b", "c"});
    NOVA_CHECK_EQ(vectors.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_NEAR(vectors[0][0], 1.0, 1e-9);            // index 0
    NOVA_CHECK_NEAR(vectors[1][0], 2.0, 1e-9);            // index 1
    NOVA_CHECK_NEAR(vectors[2][0], 3.0, 1e-9);            // index 2

    // embed() shortcut ek hi vector deta hai
    fake->replyJson(embeddingBody({{0.5, 0.25}}, {0}));
    const std::vector<double> single = emb.embed("ek");
    NOVA_CHECK_EQ(single.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_NEAR(single[1], 0.25, 1e-9);

    // vector count input se match na kare -> AiError
    fake->replyJson(embeddingBody({{1.0}, {2.0}}, {0, 1}));
    NOVA_CHECK_THROWS(emb.embeddings(std::vector<std::string>{"a", "b", "c"}));
}

// ============================================================
//  4. Embeddings — errors, retry, cosine
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"error":{"message":"input galat hai","type":"invalid_request_error"}})", 400);

    EmbeddingsClient emb(testConfig());
    emb.setTransport(fake);

    bool threw = false;
    try {
        emb.embeddings("kuch");
    } catch (const AiError& e) {
        threw = true;
        NOVA_CHECK_EQ(e.status(), 400);
        NOVA_CHECK_FALSE(e.retryable());
        NOVA_CHECK_TRUE(std::string(e.what()).find("input galat hai") != std::string::npos);
    }
    NOVA_CHECK_TRUE(threw);

    // 200 par JSON hi nahi -> AiError
    fake->replyJson("ye JSON nahi hai", 200);
    NOVA_CHECK_THROWS(emb.embeddings("kuch"));

    // khali input / khali text -> bina network ke throw
    const std::size_t before = fake->count();
    NOVA_CHECK_THROWS(emb.embeddings(std::vector<std::string>{}));
    NOVA_CHECK_THROWS(emb.embeddings(""));
    NOVA_CHECK_EQ(fake->count(), before);

    // 429 par retry (base delay 0 -> test fast)
    auto retryFake = std::make_shared<FakeTransport>();
    retryFake->replyJson(R"({"error":{"message":"slow down"}})", 429);
    retryFake->replyJson(embeddingBody({{1.0, 2.0}}, {0}));

    AiConfig retryConfig = testConfig();
    retryConfig.maxRetries = 2;
    retryConfig.retryBaseDelayMs = 0;
    EmbeddingsClient retrying(retryConfig);
    retrying.setTransport(retryFake);

    const EmbeddingResponse ok = retrying.embeddings("retry");
    NOVA_CHECK_EQ(ok.vectors.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(retryFake->count(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(retrying.requestCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(retrying.retryCount(), static_cast<std::size_t>(1));

    // network error (status 0) bhi retry hota hai, aur retries khatam hone par throw
    auto deadFake = std::make_shared<FakeTransport>();     // koi reply nahi -> status 0
    AiConfig oneRetry = testConfig();
    oneRetry.maxRetries = 1;
    oneRetry.retryBaseDelayMs = 0;
    EmbeddingsClient dead(oneRetry);
    dead.setTransport(deadFake);
    bool networkThrew = false;
    try {
        dead.embeddings("kuch");
    } catch (const AiError& e) {
        networkThrew = true;
        NOVA_CHECK_EQ(e.status(), 0);
        NOVA_CHECK_TRUE(e.retryable());
    }
    NOVA_CHECK_TRUE(networkThrew);
    NOVA_CHECK_EQ(deadFake->count(), static_cast<std::size_t>(2));   // 1 + 1 retry

    // ---- cosine ----
    NOVA_CHECK_NEAR(EmbeddingsClient::cosine({1.0, 0.0}, {1.0, 0.0}), 1.0, 1e-9);
    NOVA_CHECK_NEAR(EmbeddingsClient::cosine({1.0, 0.0}, {0.0, 1.0}), 0.0, 1e-9);
    NOVA_CHECK_NEAR(EmbeddingsClient::cosine({1.0, 0.0}, {-1.0, 0.0}), -1.0, 1e-9);
    NOVA_CHECK_NEAR(EmbeddingsClient::cosine({1.0, 1.0}, {2.0, 2.0}), 1.0, 1e-9);
    NOVA_CHECK_NEAR(EmbeddingsClient::cosine({0.0, 0.0}, {1.0, 0.0}), 0.0, 1e-9);   // zero vector
    NOVA_CHECK_THROWS(EmbeddingsClient::cosine({1.0, 2.0}, {1.0}));                 // lambai alag
    NOVA_CHECK_THROWS(EmbeddingsClient::cosine({}, {}));                            // khali
}

// ============================================================
//  5. Speech STT — multipart body ka shape
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"text":"namaste, mausam kaisa hai?"})");

    SpeechClient speech(testConfig());
    speech.setTransport(fake);

    const std::string wav = std::string("RIFF") + std::string("\x01\x02\x03", 3);
    const TranscriptionResult tr = speech.transcribe(wav, "sawaal.wav", "hi");

    NOVA_CHECK_STR_EQ(tr.text, "namaste, mausam kaisa hai?");
    NOVA_CHECK_STR_EQ(tr.language, "");                    // plain json me nahi aata
    NOVA_CHECK_NEAR(tr.durationSeconds, 0.0, 1e-9);

    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(1));
    const TransportRequest& req = fake->last();
    NOVA_CHECK_STR_EQ(req.method, "POST");
    NOVA_CHECK_STR_EQ(req.url, "https://api.openai.com/v1/audio/transcriptions");
    NOVA_CHECK_STR_EQ(req.header("Authorization"), "Bearer sk-test");

    // Content-Type header me multipart + boundary
    const std::string contentType = req.header("Content-Type");
    const std::string prefix = "multipart/form-data; boundary=";
    NOVA_CHECK_EQ(contentType.rfind(prefix, 0), static_cast<std::size_t>(0));
    const std::string boundary = contentType.substr(prefix.size());
    NOVA_CHECK_TRUE(boundary.size() > 8);

    const std::string& body = req.body;
    // model field
    NOVA_CHECK_TRUE(body.find("Content-Disposition: form-data; name=\"model\"\r\n\r\nwhisper-1\r\n")
                    != std::string::npos);
    // language field
    NOVA_CHECK_TRUE(body.find("Content-Disposition: form-data; name=\"language\"\r\n\r\nhi\r\n")
                    != std::string::npos);
    // response_format field (default json)
    NOVA_CHECK_TRUE(body.find("name=\"response_format\"\r\n\r\njson\r\n") != std::string::npos);
    // file part — filename + audio Content-Type + asli bytes
    NOVA_CHECK_TRUE(body.find("Content-Disposition: form-data; name=\"file\"; filename=\"sawaal.wav\"\r\n")
                    != std::string::npos);
    NOVA_CHECK_TRUE(body.find("Content-Type: audio/wav\r\n\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(body.find(wav) != std::string::npos);
    // pehla aur aakhri boundary
    NOVA_CHECK_TRUE(body.rfind("--" + boundary + "\r\n", 0) == static_cast<std::size_t>(0));
    NOVA_CHECK_TRUE(body.size() > 4
                    && body.compare(body.size() - (boundary.size() + 6), std::string::npos,
                                    "--" + boundary + "--\r\n") == 0);

    // language na do -> field hi nahi jaata
    fake->replyJson(R"({"text":"hello"})");
    speech.transcribe(wav, "clip.mp3");
    const std::string& body2 = fake->lastBody();
    NOVA_CHECK_TRUE(body2.find("name=\"language\"") == std::string::npos);
    NOVA_CHECK_TRUE(body2.find("filename=\"clip.mp3\"") != std::string::npos);
    NOVA_CHECK_TRUE(body2.find("Content-Type: audio/mpeg") != std::string::npos);
    NOVA_CHECK_STR_EQ(speech.transcribeText(wav, "clip.mp3"), "hello");
}

// ============================================================
//  6. Speech STT — verbose_json, plain text format, errors, retry
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"text":"ek do teen","language":"hindi","duration":2.5,
                        "model":"whisper-1"})");

    SpeechClient speech(testConfig());
    speech.setTransport(fake);
    speech.setSttModel("whisper-large-v3").setSttResponseFormat("verbose_json");

    const TranscriptionResult tr = speech.transcribe("data", "a.wav", "hi");
    NOVA_CHECK_STR_EQ(tr.text, "ek do teen");
    NOVA_CHECK_STR_EQ(tr.language, "hindi");
    NOVA_CHECK_NEAR(tr.durationSeconds, 2.5, 1e-9);
    NOVA_CHECK_STR_EQ(tr.model, "whisper-1");
    NOVA_CHECK_TRUE(tr.raw.isObject());
    NOVA_CHECK_TRUE(fake->lastBody().find("whisper-large-v3") != std::string::npos);
    NOVA_CHECK_TRUE(fake->lastBody().find("verbose_json") != std::string::npos);

    // "text" format -> jawab plain text hota hai, JSON parse nahi hota
    speech.setSttResponseFormat("text");
    fake->replyJson("seedha text jawab", 200);
    const TranscriptionResult plain = speech.transcribe("data", "a.wav");
    NOVA_CHECK_STR_EQ(plain.text, "seedha text jawab");
    NOVA_CHECK_TRUE(plain.raw.isNull());

    // "json" format par JSON na aaye -> AiError
    speech.setSttResponseFormat("json");
    fake->replyJson("ye JSON nahi hai", 200);
    NOVA_CHECK_THROWS(speech.transcribe("data", "a.wav"));

    // 401 -> AiError, retryable nahi
    fake->replyJson(R"({"error":{"message":"galat api key"}})", 401);
    bool threw = false;
    try {
        speech.transcribe("data", "a.wav");
    } catch (const AiError& e) {
        threw = true;
        NOVA_CHECK_EQ(e.status(), 401);
        NOVA_CHECK_FALSE(e.retryable());
        NOVA_CHECK_TRUE(std::string(e.what()).find("galat api key") != std::string::npos);
    }
    NOVA_CHECK_TRUE(threw);

    // khali audio -> bina network ke throw
    const std::size_t before = fake->count();
    NOVA_CHECK_THROWS(speech.transcribe("", "a.wav"));
    NOVA_CHECK_EQ(fake->count(), before);

    // 500 -> retry
    auto retryFake = std::make_shared<FakeTransport>();
    retryFake->replyJson(R"({"error":{"message":"server down"}})", 500);
    retryFake->replyJson(R"({"text":"ab theek"})");
    AiConfig retryConfig = testConfig();
    retryConfig.maxRetries = 1;
    retryConfig.retryBaseDelayMs = 0;
    SpeechClient retrying(retryConfig);
    retrying.setTransport(retryFake);
    NOVA_CHECK_STR_EQ(retrying.transcribe("data", "a.wav").text, "ab theek");
    NOVA_CHECK_EQ(retryFake->count(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(retrying.retryCount(), static_cast<std::size_t>(1));
}

// ============================================================
//  7. Speech TTS — JSON body aur raw audio bytes
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    TransportResponse audio;
    audio.status = 200;
    audio.body = std::string("ID3\x04\x00", 5);           // nakli mp3 bytes
    audio.headers["Content-Type"] = "audio/mpeg";
    fake->reply(audio);

    SpeechClient speech(testConfig());
    speech.setTransport(fake);

    const std::string bytes = speech.speak("namaste duniya", "nova", "opus");
    NOVA_CHECK_EQ(bytes.size(), static_cast<std::size_t>(5));
    NOVA_CHECK_STR_EQ(bytes.substr(0, 3), "ID3");

    const TransportRequest& req = fake->last();
    NOVA_CHECK_STR_EQ(req.method, "POST");
    NOVA_CHECK_STR_EQ(req.url, "https://api.openai.com/v1/audio/speech");
    NOVA_CHECK_STR_EQ(req.header("Content-Type"), "application/json");
    NOVA_CHECK_STR_EQ(req.header("Authorization"), "Bearer sk-test");

    const Json sent = Json::parse(req.body);
    NOVA_CHECK_STR_EQ(sent["model"].asString(), "tts-1");
    NOVA_CHECK_STR_EQ(sent["input"].asString(), "namaste duniya");
    NOVA_CHECK_STR_EQ(sent["voice"].asString(), "nova");
    NOVA_CHECK_STR_EQ(sent["response_format"].asString(), "opus");

    // default voice/format client ki setting se
    speech.setVoice("alloy").setTtsFormat("wav").setTtsModel("tts-1-hd");
    fake->reply(audio);
    speech.speak("default wala");
    const Json sent2 = Json::parse(fake->lastBody());
    NOVA_CHECK_STR_EQ(sent2["voice"].asString(), "alloy");
    NOVA_CHECK_STR_EQ(sent2["response_format"].asString(), "wav");
    NOVA_CHECK_STR_EQ(sent2["model"].asString(), "tts-1-hd");

    // khali text -> throw, network call nahi
    const std::size_t before = fake->count();
    NOVA_CHECK_THROWS(speech.speak(""));
    NOVA_CHECK_EQ(fake->count(), before);

    // error body JSON ho to message wahi aata hai
    fake->replyJson(R"({"error":{"message":"voice nahi mila"}})", 400);
    bool threw = false;
    try {
        speech.speak("kuch", "unknown-voice");
    } catch (const AiError& e) {
        threw = true;
        NOVA_CHECK_EQ(e.status(), 400);
        NOVA_CHECK_TRUE(std::string(e.what()).find("voice nahi mila") != std::string::npos);
    }
    NOVA_CHECK_TRUE(threw);

    // 429 -> retry
    auto retryFake = std::make_shared<FakeTransport>();
    retryFake->replyJson(R"({"error":{"message":"rate limit"}})", 429);
    retryFake->reply(audio);
    AiConfig retryConfig = testConfig();
    retryConfig.maxRetries = 1;
    retryConfig.retryBaseDelayMs = 0;
    SpeechClient retrying(retryConfig);
    retrying.setTransport(retryFake);
    NOVA_CHECK_EQ(retrying.speak("hello").size(), static_cast<std::size_t>(5));
    NOVA_CHECK_EQ(retryFake->count(), static_cast<std::size_t>(2));
}

// ============================================================
//  8. MultipartForm + audioContentType helpers
// ============================================================
{
    MultipartForm form("----nova-test");
    form.add("model", "whisper-1");
    form.addFile("file", "a.wav", "ABC", "audio/wav");

    NOVA_CHECK_STR_EQ(form.boundary(), "----nova-test");
    NOVA_CHECK_STR_EQ(form.contentType(), "multipart/form-data; boundary=----nova-test");

    const std::string expected =
        "------nova-test\r\n"
        "Content-Disposition: form-data; name=\"model\"\r\n"
        "\r\n"
        "whisper-1\r\n"
        "------nova-test\r\n"
        "Content-Disposition: form-data; name=\"file\"; filename=\"a.wav\"\r\n"
        "Content-Type: audio/wav\r\n"
        "\r\n"
        "ABC\r\n"
        "------nova-test--\r\n";
    NOVA_CHECK_STR_EQ(form.body(), expected);

    // default Content-Type
    MultipartForm other("b");
    other.addFile("file", "x.bin", "data");
    NOVA_CHECK_TRUE(other.body().find("Content-Type: application/octet-stream") != std::string::npos);

    // khud banaya hua boundary unique lagta hai
    NOVA_CHECK_TRUE(MultipartForm::makeBoundary() != MultipartForm::makeBoundary());
    NOVA_CHECK_EQ(MultipartForm::makeBoundary().rfind("----nova", 0), static_cast<std::size_t>(0));

    // filename se audio ka Content-Type
    NOVA_CHECK_STR_EQ(SpeechClient::audioContentType("a.wav"), "audio/wav");
    NOVA_CHECK_STR_EQ(SpeechClient::audioContentType("a.MP3"), "audio/mpeg");
    NOVA_CHECK_STR_EQ(SpeechClient::audioContentType("a.ogg"), "audio/ogg");
    NOVA_CHECK_STR_EQ(SpeechClient::audioContentType("a.m4a"), "audio/mp4");
    NOVA_CHECK_STR_EQ(SpeechClient::audioContentType("a.flac"), "audio/flac");
    NOVA_CHECK_STR_EQ(SpeechClient::audioContentType("a.unknown"), "application/octet-stream");
    NOVA_CHECK_STR_EQ(SpeechClient::audioContentType("no-extension"), "application/octet-stream");
}

// ============================================================
//  9. ImageGen — request body mapping
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"created":1700000000,
                        "data":[{"url":"https://images.example.com/1.png",
                                 "revised_prompt":"ek chhota neela haathi"}]})");

    ImageGenClient images(testConfig());
    images.setTransport(fake);

    const ImageGenerationResponse res = images.generate("ek chhota neela haathi");

    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(1));
    const TransportRequest& req = fake->last();
    NOVA_CHECK_STR_EQ(req.method, "POST");
    NOVA_CHECK_STR_EQ(req.url, "https://api.openai.com/v1/images/generations");
    NOVA_CHECK_STR_EQ(req.header("Authorization"), "Bearer sk-test");
    NOVA_CHECK_STR_EQ(req.header("Content-Type"), "application/json");

    const Json sent = Json::parse(req.body);
    NOVA_CHECK_STR_EQ(sent["model"].asString(), "dall-e-3");
    NOVA_CHECK_STR_EQ(sent["prompt"].asString(), "ek chhota neela haathi");
    NOVA_CHECK_EQ(sent["n"].toInt(), 1);
    NOVA_CHECK_STR_EQ(sent["size"].asString(), "1024x1024");
    NOVA_CHECK_FALSE(sent.contains("response_format"));   // set nahi kiya to nahi jaata

    NOVA_CHECK_EQ(res.images.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(res.images[0].hasUrl());
    NOVA_CHECK_STR_EQ(res.images[0].url, "https://images.example.com/1.png");
    NOVA_CHECK_STR_EQ(res.images[0].revisedPrompt, "ek chhota neela haathi");
    NOVA_CHECK_FALSE(res.images[0].hasBytes());           // url wale jawab me bytes nahi
    NOVA_CHECK_STR_EQ(res.model, "dall-e-3");             // jawab me model na ho to request wala

    // per-call size / n / model + response_format setting
    fake->replyJson(R"({"data":[{"url":"https://images.example.com/2.png"},
                                {"url":"https://images.example.com/3.png"}]})");
    images.setResponseFormat("url");
    const ImageGenerationResponse two = images.generate("pahad par subah", "512x512", 2, "dall-e-2");
    const Json sent2 = Json::parse(fake->lastBody());
    NOVA_CHECK_STR_EQ(sent2["model"].asString(), "dall-e-2");
    NOVA_CHECK_STR_EQ(sent2["size"].asString(), "512x512");
    NOVA_CHECK_EQ(sent2["n"].toInt(), 2);
    NOVA_CHECK_STR_EQ(sent2["response_format"].asString(), "url");
    NOVA_CHECK_EQ(two.images.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(two.images[1].url, "https://images.example.com/3.png");
}

// ============================================================
// 10. ImageGen — base64 decode, generateBytes, errors
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    // "Hello" ka base64 = "SGVsbG8="
    fake->replyJson(R"({"data":[{"b64_json":"SGVsbG8="},
                                {"b64_json":"Tk9WQQ==","revised_prompt":"badla hua"}]})");

    ImageGenClient images(testConfig());
    images.setTransport(fake);
    images.setResponseFormat("b64_json");

    const ImageGenerationResponse res = images.generate("namaste", "256x256", 2);
    NOVA_CHECK_EQ(res.images.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(res.images[0].base64, "SGVsbG8=");
    NOVA_CHECK_STR_EQ(res.images[0].bytes, "Hello");
    NOVA_CHECK_TRUE(res.images[0].hasBytes());
    NOVA_CHECK_FALSE(res.images[0].hasUrl());
    NOVA_CHECK_STR_EQ(res.images[1].bytes, "NOVA");
    NOVA_CHECK_STR_EQ(res.images[1].revisedPrompt, "badla hua");

    // generateBytes shortcut
    fake->replyJson(R"({"data":[{"b64_json":"SGVsbG8="}]})");
    const std::vector<std::string> bytes = images.generateBytes("namaste");
    NOVA_CHECK_EQ(bytes.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(bytes[0], "Hello");

    // provider ne url diya (b64 nahi) -> generateBytes throw karta hai
    fake->replyJson(R"({"data":[{"url":"https://images.example.com/x.png"}]})");
    NOVA_CHECK_THROWS(images.generateBytes("namaste"));

    // jawab me galat base64 -> AiError
    fake->replyJson(R"({"data":[{"b64_json":"@@@ ye base64 nahi hai @@@"}]})");
    NOVA_CHECK_THROWS(images.generate("namaste"));

    // khud se decodeBase64
    NOVA_CHECK_STR_EQ(ImageGenClient::decodeBase64("Tk9WQQ=="), "NOVA");
    NOVA_CHECK_STR_EQ(ImageGenClient::decodeBase64("SGVsbG8="), "Hello");
    NOVA_CHECK_THROWS(ImageGenClient::decodeBase64("!!!!"));

    // koi image nahi -> throw
    fake->replyJson(R"({"data":[]})");
    NOVA_CHECK_THROWS(images.generate("namaste"));

    // data hi nahi -> throw
    fake->replyJson(R"({"created":1700000000})");
    NOVA_CHECK_THROWS(images.generate("namaste"));

    // khali prompt -> bina network ke throw
    const std::size_t before = fake->count();
    NOVA_CHECK_THROWS(images.generate(""));
    NOVA_CHECK_EQ(fake->count(), before);

    // 400 -> AiError
    fake->replyJson(R"({"error":{"message":"prompt policy todta hai"}})", 400);
    bool threw = false;
    try {
        images.generate("kuch");
    } catch (const AiError& e) {
        threw = true;
        NOVA_CHECK_EQ(e.status(), 400);
        NOVA_CHECK_FALSE(e.retryable());
        NOVA_CHECK_TRUE(std::string(e.what()).find("policy") != std::string::npos);
    }
    NOVA_CHECK_TRUE(threw);

    // 503 -> retry
    auto retryFake = std::make_shared<FakeTransport>();
    retryFake->replyJson(R"({"error":{"message":"busy"}})", 503);
    retryFake->replyJson(R"({"data":[{"url":"https://images.example.com/ok.png"}]})");
    AiConfig retryConfig = testConfig();
    retryConfig.maxRetries = 1;
    retryConfig.retryBaseDelayMs = 0;
    ImageGenClient retrying(retryConfig);
    retrying.setTransport(retryFake);
    NOVA_CHECK_STR_EQ(retrying.generate("namaste").images[0].url,
                      "https://images.example.com/ok.png");
    NOVA_CHECK_EQ(retryFake->count(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(retrying.retryCount(), static_cast<std::size_t>(1));
}

// ============================================================
// 11. Moderation — request mapping aur jawab ka parsing
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"id":"modr-1","model":"omni-moderation-latest","results":[{
        "flagged":true,
        "categories":{"harassment":true,"hate":false,"violence":false},
        "category_scores":{"harassment":0.87,"hate":0.02,"violence":0.05}}]})");

    ModerationClient mod(testConfig());
    mod.setTransport(fake);

    const ModerationResult r = mod.moderate("tum bevakoof ho");

    NOVA_CHECK_EQ(fake->count(), static_cast<std::size_t>(1));
    const TransportRequest& req = fake->last();
    NOVA_CHECK_STR_EQ(req.method, "POST");
    NOVA_CHECK_STR_EQ(req.url, "https://api.openai.com/v1/moderations");
    NOVA_CHECK_STR_EQ(req.header("Authorization"), "Bearer sk-test");
    NOVA_CHECK_STR_EQ(req.header("Content-Type"), "application/json");

    const Json sent = Json::parse(req.body);
    NOVA_CHECK_STR_EQ(sent["model"].asString(), "omni-moderation-latest");
    NOVA_CHECK_TRUE(sent["input"].isString());
    NOVA_CHECK_STR_EQ(sent["input"].asString(), "tum bevakoof ho");

    NOVA_CHECK_TRUE(r.flagged);
    NOVA_CHECK_EQ(r.categoryScores.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_NEAR(r.score("harassment"), 0.87, 1e-9);
    NOVA_CHECK_NEAR(r.score("hate"), 0.02, 1e-9);
    NOVA_CHECK_NEAR(r.score("kuch-aur"), 0.0, 1e-9);        // na ho to 0
    NOVA_CHECK_STR_EQ(r.topCategory(), "harassment");
    NOVA_CHECK_NEAR(r.topScore(), 0.87, 1e-9);
    NOVA_CHECK_EQ(r.categories.size(), static_cast<std::size_t>(1));   // sirf true wale
    NOVA_CHECK_TRUE(r.isCategory("harassment"));
    NOVA_CHECK_FALSE(r.isCategory("hate"));
    NOVA_CHECK_STR_EQ(r.model, "omni-moderation-latest");
    NOVA_CHECK_TRUE(r.raw.isObject());

    // model override
    mod.setModel("text-moderation-latest");
    fake->replyJson(R"({"results":[{"flagged":false,"categories":{},
                                     "category_scores":{"violence":0.4,"hate":0.1}}]})");
    const ModerationResult clean = mod.moderate("namaste");
    NOVA_CHECK_STR_EQ(Json::parse(fake->lastBody())["model"].asString(), "text-moderation-latest");
    NOVA_CHECK_FALSE(clean.flagged);
    NOVA_CHECK_STR_EQ(clean.topCategory(), "violence");
    NOVA_CHECK_EQ(clean.categories.size(), static_cast<std::size_t>(0));
}

// ============================================================
// 12. Moderation — batch, isFlagged, errors, retry
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"results":[
        {"flagged":false,"categories":{"hate":false},"category_scores":{"hate":0.01}},
        {"flagged":true,"categories":{"hate":true},"category_scores":{"hate":0.93}}]})");

    ModerationClient mod(testConfig());
    mod.setTransport(fake);

    const ModerationResponse all = mod.moderate(std::vector<std::string>{"hello", "dhamki"});
    NOVA_CHECK_EQ(all.results.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_FALSE(all.results[0].flagged);
    NOVA_CHECK_TRUE(all.results[1].flagged);
    NOVA_CHECK_STR_EQ(all.results[1].topCategory(), "hate");
    NOVA_CHECK_TRUE(all.results[1].isCategory("hate"));

    const Json sent = Json::parse(fake->lastBody());
    NOVA_CHECK_TRUE(sent["input"].isArray());
    NOVA_CHECK_EQ(sent["input"].size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(sent["input"][1].asString(), "dhamki");

    // isFlagged shortcut
    fake->replyJson(R"({"results":[{"flagged":true,"categories":{},"category_scores":{}}]})");
    NOVA_CHECK_TRUE(mod.isFlagged("kuch bura"));
    // khali text -> false, bina network ke
    const std::size_t before = fake->count();
    NOVA_CHECK_FALSE(mod.isFlagged(""));
    NOVA_CHECK_EQ(fake->count(), before);

    // scores/categories na ho to bhi chalta hai
    fake->replyJson(R"({"results":[{"flagged":false}]})");
    const ModerationResult bare = mod.moderate("sada text");
    NOVA_CHECK_FALSE(bare.flagged);
    NOVA_CHECK_STR_EQ(bare.topCategory(), "");
    NOVA_CHECK_NEAR(bare.topScore(), 0.0, 1e-9);
    NOVA_CHECK_EQ(bare.categoryScores.size(), static_cast<std::size_t>(0));

    // results ki ginti input se match na kare -> AiError
    fake->replyJson(R"({"results":[{"flagged":false,"categories":{},"category_scores":{}}]})");
    NOVA_CHECK_THROWS(mod.moderate(std::vector<std::string>{"a", "b"}));

    // khali input
    const std::size_t before2 = fake->count();
    NOVA_CHECK_THROWS(mod.moderate(std::vector<std::string>{}));
    NOVA_CHECK_THROWS(mod.moderate(""));
    NOVA_CHECK_EQ(fake->count(), before2);

    // 400 -> AiError
    fake->replyJson(R"({"error":{"message":"input bahut lamba"}})", 400);
    bool threw = false;
    try {
        mod.moderate("kuch");
    } catch (const AiError& e) {
        threw = true;
        NOVA_CHECK_EQ(e.status(), 400);
        NOVA_CHECK_FALSE(e.retryable());
        NOVA_CHECK_TRUE(std::string(e.what()).find("bahut lamba") != std::string::npos);
    }
    NOVA_CHECK_TRUE(threw);

    // 500 -> retry
    auto retryFake = std::make_shared<FakeTransport>();
    retryFake->replyJson(R"({"error":{"message":"server gadbad"}})", 500);
    retryFake->replyJson(R"({"results":[{"flagged":false,"categories":{},"category_scores":{}}]})");
    AiConfig retryConfig = testConfig();
    retryConfig.maxRetries = 1;
    retryConfig.retryBaseDelayMs = 0;
    ModerationClient retrying(retryConfig);
    retrying.setTransport(retryFake);
    NOVA_CHECK_FALSE(retrying.moderate("theek hai").flagged);
    NOVA_CHECK_EQ(retryFake->count(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(retrying.requestCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(retrying.retryCount(), static_cast<std::size_t>(1));
}

// ============================================================
// 13. Asli HTTP round trip — nova::Http::Server fake endpoint
//      (127.0.0.1:0, base URL settable hai)
// ============================================================
{
    std::mutex guard;
    std::string seenAuth;
    std::string seenPath;
    std::string seenContentType;
    std::string seenBody;

    Server server;
    server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(2);
    server.onRequest([&](const Http::Request& req, Http::Response& res) {
        {
            std::lock_guard<std::mutex> lock(guard);
            seenAuth = req.header("Authorization");
            seenPath = req.path();
            seenContentType = req.header("Content-Type");
            seenBody = req.body();
        }
        if (req.isPost() && req.path() == "/v1/embeddings") {
            res = Http::Response::json(Json::parse(R"({"object":"list",
                "model":"text-embedding-3-small",
                "data":[{"object":"embedding","index":1,"embedding":[0.0,1.0]},
                        {"object":"embedding","index":0,"embedding":[1.0,0.0]}],
                "usage":{"prompt_tokens":4,"total_tokens":4}})"));
            return;
        }
        res.setStatus(404);
    });

    if (!server.startAsync()) {
        NOVA_CHECK_MSG(false, "fake media server start nahi hua");
    } else {
        AiConfig config;
        config.apiKey = "sk-local";
        config.baseUrl = "http://127.0.0.1:" + std::to_string(server.boundPort()) + "/v1";
        config.timeoutSeconds = 5;
        config.maxRetries = 0;

        EmbeddingsClient emb(config);
        const EmbeddingResponse res = emb.embeddings(std::vector<std::string>{"a", "b"});

        NOVA_CHECK_EQ(res.vectors.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_NEAR(res.vectors[0][0], 1.0, 1e-9);     // index 0 pehle
        NOVA_CHECK_NEAR(res.vectors[1][1], 1.0, 1e-9);     // index 1 baad me
        NOVA_CHECK_EQ(res.usage.totalTokens, 4);

        {
            std::lock_guard<std::mutex> lock(guard);
            NOVA_CHECK_STR_EQ(seenAuth, "Bearer sk-local");
            NOVA_CHECK_STR_EQ(seenPath, "/v1/embeddings");
            NOVA_CHECK_EQ(seenContentType.rfind("application/json", 0), static_cast<std::size_t>(0));
            const Json sent = Json::parse(seenBody);
            NOVA_CHECK_STR_EQ(sent["model"].asString(), "text-embedding-3-small");
            NOVA_CHECK_EQ(sent["input"].size(), static_cast<std::size_t>(2));
        }

        server.stop();
    }
}

NOVA_TEST_END()
