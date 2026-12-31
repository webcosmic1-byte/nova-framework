#pragma once

// ============================================================
//  nova::Ai::Client — AI provider ko call karne ka client
//
//  Usage:
//      nova::Ai::AiConfig config;
//      config.apiKey = "sk-...";
//      config.model = "gpt-4o-mini";
//      nova::Ai::AiClient ai(config);
//
//      nova::Ai::ChatRequest req;
//      req.withSystem("tum Hindi me jawab do").withUser("2+2?");
//      nova::Ai::ChatResponse res = ai.chat(req);
//      std::cout << res.text;                       // "4"
//      res.usage.totalTokens;                       // is request ke tokens
//      ai.totalUsage().totalTokens;                 // client ke sab requests ka jod
//
//  Streaming:
//      ai.chatStream(req, [](const std::string& delta) { std::cout << delta; });
//      std::string poora = ai.chatStreamText("hello", nullptr);   // ek hi string
//
//  Tool calling:
//      nova::Ai::ToolDef weather("get_weather", "mausam batao");
//      weather.param("city", "string", "shehar");
//      req.withTool(weather);
//      ai.chatWithTools(req, [](const nova::Ai::ToolCall& call) -> nova::Json {
//          return nova::Json{{"temp", 31}};
//      });
//
//  Base URL settable hai -> tests local fake server (127.0.0.1) par point
//  karte hain. Transport bhi badla ja sakta hai (setTransport) -> bina
//  network ke bhi poora client test hota hai.
// ============================================================

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Ai/Provider.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Types.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  AiConfig — client ki setting
// ============================================================
struct AiConfig {
    Provider provider = Provider::OpenAI;
    std::string baseUrl;                       // khali -> defaultBaseUrl(provider)
    std::string apiKey;
    std::string organization;                  // OpenAI ka OpenAI-Organization header
    std::string model = "gpt-4o-mini";
    std::string anthropicVersion = "2023-06-01";

    double temperature = -1.0;                 // <0 = bhejo hi nahi
    int maxTokens = 0;                         // 0 = bhejo hi nahi
    Json extraBody = Json::object();           // har request me jodne wale extra fields

    int timeoutSeconds = 60;
    int maxRetries = 2;                        // 429 / 5xx / network par kitni baar aur
    int retryBaseDelayMs = 200;                // exponential backoff ka base (200, 400, 800...)
    int retryMaxDelayMs = 5000;

    double requestsPerSecond = 0.0;            // 0 = rate limit off
    int rateBurst = 0;                         // 0 = jitna rps ho utna burst
};

// tool loop me user ka function: tool call lo, Json result do
using ToolHandler = std::function<Json(const ToolCall& call)>;

// streaming ka delta callback
using DeltaHandler = std::function<void(const std::string& delta)>;

// ============================================================
//  AiClient
// ============================================================
class AiClient {
public:
    explicit AiClient(AiConfig config = AiConfig());
    AiClient(Provider provider, const std::string& apiKey, const std::string& model = "");

    // ---- config ----
    const AiConfig& config() const { return config_; }
    AiConfig& config() { return config_; }

    AiClient& setProvider(Provider provider);
    AiClient& setBaseUrl(const std::string& url);
    AiClient& setApiKey(const std::string& key);
    AiClient& setOrganization(const std::string& organization);
    AiClient& setModel(const std::string& model);
    AiClient& setTemperature(double value);
    AiClient& setMaxTokens(int value);
    AiClient& setTimeoutSeconds(int seconds);
    AiClient& setRetries(int count, int baseDelayMs = -1);
    AiClient& setRateLimit(double requestsPerSecond, int burst = 0);
    AiClient& setExtraBody(const Json& extra);

    // ---- transport (tests/mock ke liye) ----
    AiClient& setTransport(std::shared_ptr<Transport> transport);
    std::shared_ptr<Transport> transport() const { return transport_; }

    // ---- calls ----
    ChatResponse chat(const ChatRequest& request);
    ChatResponse chat(const std::vector<Message>& messages, const std::string& model = "");
    ChatResponse chat(const std::string& userText);
    ChatResponse complete(const std::string& prompt, const std::string& model = "");  // legacy
    std::vector<std::string> models();

    // streaming: har delta par callback, return me poora jawab (text + usage)
    ChatResponse chatStream(const ChatRequest& request, const DeltaHandler& onDelta);
    // shortcut: ek user message bhejo, poora text wapas lo
    std::string chatStreamText(const std::string& userText, const DeltaHandler& onDelta = nullptr,
                               const std::string& model = "");

    // tool loop: model tool maange to handler chalega aur result wapas jayega
    ChatResponse chatWithTools(const ChatRequest& request, const ToolHandler& handler,
                               int maxRounds = 8);

    // ---- accounting ----
    Usage totalUsage() const;                  // sab requests ka jod (thread-safe read)
    Usage lastUsage() const { return lastUsage_; }
    void resetUsage();
    std::size_t requestCount() const;          // kitni HTTP calls gayi (retry ke saath)
    std::size_t retryCount() const;            // unme se kitni retry thi

private:
    TransportRequest buildRequest(const std::string& path, const Json& body, bool stream);
    TransportResponse sendWithRetry(const TransportRequest& request);
    TransportResponse sendStreamWithRetry(const TransportRequest& request,
                                          const Transport::ChunkSink& sink);
    void accountUsage(const Usage& usage);
    void waitForRateSlot();
    void ensureOk(const TransportResponse& response, bool expectJson = true);
    std::string urlFor(const std::string& path) const;

    AiConfig config_;
    std::shared_ptr<Transport> transport_;

    // accounting
    Usage totalUsage_;
    Usage lastUsage_;
    std::size_t requestCount_ = 0;
    std::size_t retryCount_ = 0;

    // rate limiter (token bucket)
    double rateTokens_ = 0.0;
    double rateCapacity_ = 0.0;
    long long rateLastNs_ = 0;
};

} // namespace Ai
} // namespace nova
