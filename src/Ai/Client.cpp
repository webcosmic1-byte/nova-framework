// ============================================================
//  src/Ai/Client.cpp — AI client ka dimaag
//
//  Yahan hota hai: request banana, retry + backoff, rate limit,
//  token usage ka hisaab, streaming ka SSE loop, aur tool loop.
//  Provider ka mapping Provider.cpp me, network Transport.cpp me.
// ============================================================

#include <nova/Ai/Client.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <thread>

#include <nova/Ai/Sse.hpp>
#include <nova/Ai/Stream.hpp>

namespace nova {
namespace Ai {

namespace {

using Clock = std::chrono::steady_clock;

// 429 / 5xx / network error -> retry karne ka fayda hai
bool isRetryableStatus(int status)
{
    return status == 0 || status == 429 || status >= 500;
}

// "Retry-After: 2" jaisa header seconds me hota hai
int retryAfterMs(const TransportResponse& response)
{
    const std::string value = response.header("retry-after");
    if (value.empty()) return -1;
    try {
        const double seconds = std::stod(value);
        if (seconds < 0) return -1;
        return static_cast<int>(seconds * 1000.0);
    } catch (...) {
        return -1;      // HTTP-date wala format -> ignore, apna backoff chalega
    }
}

// client-level extraBody ko request ke extraBody me merge karo.
// Request ki apni value jeetti hai; config ke fields sab paths par jaate hain
// (chat, chatStream, complete) — pehle sirf chat() me merge hota tha.
Json mergeExtraBody(const Json& configExtra, const Json& requestExtra)
{
    if (!configExtra.isObject()) return requestExtra;
    Json merged = configExtra;
    if (requestExtra.isObject()) merged.update(requestExtra);
    return merged;
}

} // namespace

// ============================================================
//  construction / config
// ============================================================

AiClient::AiClient(AiConfig config) : config_(std::move(config))
{
    transport_ = std::make_shared<HttpTransport>();
}

AiClient::AiClient(Provider provider, const std::string& apiKey, const std::string& model)
{
    config_.provider = provider;
    config_.apiKey = apiKey;
    if (!model.empty()) config_.model = model;
    transport_ = std::make_shared<HttpTransport>();
}

AiClient& AiClient::setProvider(Provider provider)
{
    config_.provider = provider;
    return *this;
}

AiClient& AiClient::setBaseUrl(const std::string& url)
{
    config_.baseUrl = url;
    return *this;
}

AiClient& AiClient::setApiKey(const std::string& key)
{
    config_.apiKey = key;
    return *this;
}

AiClient& AiClient::setOrganization(const std::string& organization)
{
    config_.organization = organization;
    return *this;
}

AiClient& AiClient::setModel(const std::string& model)
{
    config_.model = model;
    return *this;
}

AiClient& AiClient::setTemperature(double value)
{
    config_.temperature = value;
    return *this;
}

AiClient& AiClient::setMaxTokens(int value)
{
    config_.maxTokens = value;
    return *this;
}

AiClient& AiClient::setTimeoutSeconds(int seconds)
{
    config_.timeoutSeconds = seconds;
    return *this;
}

AiClient& AiClient::setRetries(int count, int baseDelayMs)
{
    config_.maxRetries = count < 0 ? 0 : count;
    if (baseDelayMs >= 0) config_.retryBaseDelayMs = baseDelayMs;
    return *this;
}

AiClient& AiClient::setRateLimit(double requestsPerSecond, int burst)
{
    config_.requestsPerSecond = requestsPerSecond;
    config_.rateBurst = burst;
    return *this;
}

AiClient& AiClient::setExtraBody(const Json& extra)
{
    config_.extraBody = extra;
    return *this;
}

AiClient& AiClient::setTransport(std::shared_ptr<Transport> transport)
{
    if (transport) transport_ = std::move(transport);
    return *this;
}

// ============================================================
//  request banane ke helpers
// ============================================================

std::string AiClient::urlFor(const std::string& path) const
{
    std::string base = config_.baseUrl.empty() ? defaultBaseUrl(config_.provider) : config_.baseUrl;
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    if (path.empty()) return base;
    if (path.front() == '/') return base + path;
    return base + "/" + path;
}

TransportRequest AiClient::buildRequest(const std::string& path, const Json& body, bool stream)
{
    TransportRequest request;
    request.method = "POST";
    request.url = urlFor(path);
    request.headers = ProviderMapper::headers(config_.provider, config_.apiKey, config_.organization,
                                              config_.anthropicVersion);
    if (stream) request.headers["Accept"] = "text/event-stream";
    request.body = body.dump();
    request.timeoutSeconds = config_.timeoutSeconds;
    return request;
}

// ============================================================
//  rate limit — chhota token bucket
// ============================================================

void AiClient::waitForRateSlot()
{
    if (config_.requestsPerSecond <= 0.0) return;

    const double rps = config_.requestsPerSecond;
    const double capacity =
        config_.rateBurst > 0 ? static_cast<double>(config_.rateBurst)
                              : std::max(1.0, std::ceil(rps));

    const long long nowNs =
        std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();

    if (rateCapacity_ != capacity || rateLastNs_ == 0) {
        rateCapacity_ = capacity;
        rateTokens_ = capacity;
        rateLastNs_ = nowNs;
    }

    const double elapsedSeconds = static_cast<double>(nowNs - rateLastNs_) / 1e9;
    if (elapsedSeconds > 0.0) {
        rateTokens_ = std::min(capacity, rateTokens_ + elapsedSeconds * rps);
        rateLastNs_ = nowNs;
    }

    if (rateTokens_ >= 1.0) {
        rateTokens_ -= 1.0;
        return;
    }

    // token nahi hai -> jitni der lagegi utni der so lo
    const double waitSeconds = (1.0 - rateTokens_) / rps;
    std::this_thread::sleep_for(std::chrono::duration<double>(waitSeconds));
    rateTokens_ = 0.0;
    rateLastNs_ =
        std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
}

// ============================================================
//  retry + backoff
// ============================================================

TransportResponse AiClient::sendWithRetry(const TransportRequest& request)
{
    int attempt = 0;
    while (true) {
        waitForRateSlot();
        TransportResponse response = transport_->send(request);
        ++requestCount_;

        if (!isRetryableStatus(response.status) || attempt >= config_.maxRetries) return response;

        int delay = config_.retryBaseDelayMs;
        for (int i = 0; i < attempt; ++i) {
            delay *= 2;
            if (delay >= config_.retryMaxDelayMs) break;
        }
        const int serverSays = retryAfterMs(response);
        if (serverSays >= 0) delay = std::min(serverSays, config_.retryMaxDelayMs);
        delay = std::min(delay, config_.retryMaxDelayMs);
        if (delay < 0) delay = 0;

        ++attempt;
        ++retryCount_;
        if (delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    }
}

TransportResponse AiClient::sendStreamWithRetry(const TransportRequest& request,
                                                const Transport::ChunkSink& sink)
{
    int attempt = 0;
    while (true) {
        bool delivered = false;
        waitForRateSlot();
        TransportResponse response = transport_->sendStream(
            request, [&](const char* data, std::size_t length) {
                delivered = true;
                return sink(data, length);
            });
        ++requestCount_;

        // data pehle hi aa chuka hai to beech me retry karna ulta-pulta kar dega
        const bool retryable = isRetryableStatus(response.status) && !delivered;
        if (!retryable || attempt >= config_.maxRetries) return response;

        int delay = config_.retryBaseDelayMs;
        for (int i = 0; i < attempt; ++i) {
            delay *= 2;
            if (delay >= config_.retryMaxDelayMs) break;
        }
        delay = std::min(delay, config_.retryMaxDelayMs);
        if (delay < 0) delay = 0;

        ++attempt;
        ++retryCount_;
        if (delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    }
}

// ============================================================
//  accounting
// ============================================================

void AiClient::accountUsage(const Usage& usage)
{
    totalUsage_.add(usage);
    lastUsage_ = usage;
}

Usage AiClient::totalUsage() const
{
    return totalUsage_;
}

void AiClient::resetUsage()
{
    totalUsage_ = Usage();
    lastUsage_ = Usage();
    requestCount_ = 0;
    retryCount_ = 0;
}

std::size_t AiClient::requestCount() const
{
    return requestCount_;
}

std::size_t AiClient::retryCount() const
{
    return retryCount_;
}

// ============================================================
//  jawab ko JSON me badalna + error uthana
// ============================================================

void AiClient::ensureOk(const TransportResponse& response, bool expectJson)
{
    Json body;
    const bool parsed = Json::tryParse(response.body, body);

    if (!response.ok()) {
        const std::string fallback = response.error.empty() ? response.body : response.error;
        throw AiError(ProviderMapper::errorMessage(parsed ? body : Json(), fallback),
                      response.status, isRetryableStatus(response.status));
    }
    if (expectJson && !parsed) {
        throw AiError("AI provider ka jawab JSON nahi tha: "
                          + response.body.substr(0, std::min<std::size_t>(response.body.size(), 200)),
                      response.status, false);
    }
}

// ============================================================
//  chat
// ============================================================

ChatResponse AiClient::chat(const ChatRequest& request)
{
    ChatRequest req = request;
    const std::string model = req.model.empty() ? config_.model : req.model;

    // config-level default tab jab request me diya hi na ho
    if (req.temperature < 0.0 && config_.temperature >= 0.0) req.temperature = config_.temperature;
    if (req.maxTokens <= 0 && config_.maxTokens > 0) req.maxTokens = config_.maxTokens;
    req.extraBody = mergeExtraBody(config_.extraBody, req.extraBody);

    const Json body = ProviderMapper::buildChatBody(config_.provider, req, model);
    const TransportRequest http =
        buildRequest(ProviderMapper::chatPath(config_.provider, model), body, false);

    const TransportResponse response = sendWithRetry(http);
    ensureOk(response);                         // galat status / galat JSON par yahi throw karta hai

    Json json;
    Json::tryParse(response.body, json);
    ChatResponse out = ProviderMapper::parseChatResponse(config_.provider, json);
    if (out.model.empty()) out.model = model;

    accountUsage(out.usage);
    return out;
}

ChatResponse AiClient::chat(const std::vector<Message>& messages, const std::string& model)
{
    ChatRequest req;
    req.model = model;
    req.withMessages(messages);
    return chat(req);
}

ChatResponse AiClient::chat(const std::string& userText)
{
    ChatRequest req;
    req.withUser(userText);
    return chat(req);
}

ChatResponse AiClient::complete(const std::string& prompt, const std::string& model)
{
    const std::string useModel = model.empty() ? config_.model : model;

    Json body = ProviderMapper::buildCompletionBody(
        config_.provider, useModel, prompt, config_.maxTokens, config_.temperature);
    // legacy /completions par bhi client-level extraBody lage (chat/chatStream jaisa)
    if (config_.extraBody.isObject()) body.update(config_.extraBody);
    const TransportRequest http =
        buildRequest(ProviderMapper::completionsPath(config_.provider), body, false);

    const TransportResponse response = sendWithRetry(http);
    ensureOk(response);

    Json json;
    Json::tryParse(response.body, json);

    ChatResponse out;
    out.raw = json;
    out.model = useModel;
    out.text = ProviderMapper::parseCompletionText(config_.provider, json);
    out.usage = Usage::fromJson(json.value("usage", Json::object()));

    accountUsage(out.usage);
    return out;
}

std::vector<std::string> AiClient::models()
{
    TransportRequest http;
    http.method = "GET";
    http.url = urlFor(ProviderMapper::modelsPath(config_.provider));
    http.headers = ProviderMapper::headers(config_.provider, config_.apiKey, config_.organization,
                                           config_.anthropicVersion);
    http.timeoutSeconds = config_.timeoutSeconds;

    const TransportResponse response = sendWithRetry(http);
    ensureOk(response);

    Json json;
    Json::tryParse(response.body, json);
    return ProviderMapper::parseModels(config_.provider, json);
}

// ============================================================
//  streaming
// ============================================================

ChatResponse AiClient::chatStream(const ChatRequest& request, const DeltaHandler& onDelta)
{
    ChatRequest req = request;
    const std::string model = req.model.empty() ? config_.model : req.model;

    if (req.temperature < 0.0 && config_.temperature >= 0.0) req.temperature = config_.temperature;
    if (req.maxTokens <= 0 && config_.maxTokens > 0) req.maxTokens = config_.maxTokens;
    // streaming path par bhi config_.extraBody jaana chahiye (seed, reasoning_effort,
    // response_format waghairah) — pehle yahan silently drop ho jata tha.
    req.extraBody = mergeExtraBody(config_.extraBody, req.extraBody);
    req.stream = true;

    const Json body = ProviderMapper::buildChatBody(config_.provider, req, model);
    const TransportRequest http =
        buildRequest(ProviderMapper::streamChatPath(config_.provider, model), body, true);

    SseParser parser;
    StreamAssembler assembler(config_.provider);

    parser.setOnEvent([&](const SseEvent& event) {
        if (event.isDone()) {
            StreamDelta done;
            done.done = true;
            assembler.add(done);
            return;
        }
        Json chunk;
        if (!Json::tryParse(event.data, chunk)) return;     // kachra chunk -> chhod do
        const StreamDelta delta = ProviderMapper::parseStreamDelta(config_.provider, chunk);
        assembler.add(delta);
        if (!delta.text.empty() && onDelta) onDelta(delta.text);
    });

    const TransportResponse response = sendStreamWithRetry(
        http, [&](const char* data, std::size_t length) {
            parser.feed(data, length);
            return !parser.done();       // [DONE] aa gaya -> aur nahi chahiye
        });
    parser.finish();

    ensureOk(response, false);          // SSE body JSON nahi hota — sirf status dekho

    ChatResponse out = assembler.result();
    if (out.model.empty()) out.model = model;
    accountUsage(out.usage);
    return out;
}

std::string AiClient::chatStreamText(const std::string& userText, const DeltaHandler& onDelta,
                                     const std::string& model)
{
    ChatRequest req;
    req.model = model;
    req.withUser(userText);
    return chatStream(req, onDelta).text;
}

// ============================================================
//  tool loop
// ============================================================

ChatResponse AiClient::chatWithTools(const ChatRequest& request, const ToolHandler& handler,
                                     int maxRounds)
{
    ChatRequest req = request;
    if (maxRounds < 1) maxRounds = 1;

    ChatResponse last;
    for (int round = 0; round < maxRounds; ++round) {
        last = chat(req);
        if (!last.hasToolCalls()) return last;

        if (!handler) {
            throw AiError("model ne tool maanga par tool handler nahi diya gaya");
        }

        // assistant ka tool maangne wala message + har call ka result
        req.addMessage(Message::assistantCalls(last.toolCalls, last.text));
        for (const ToolCall& call : last.toolCalls) {
            Json result = handler(call);
            const std::string text = result.isString() ? result.asString() : result.dump();
            req.addMessage(Message::tool(call.id, text, call.name));
        }
    }
    return last;        // maxRounds ke baad bhi tool maang raha hai to wahi wapas
}

} // namespace Ai
} // namespace nova
