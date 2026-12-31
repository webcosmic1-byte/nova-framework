#pragma once

// ============================================================
//  src/Ai/MediaCommon.hpp — media/data clients ka chhota internal helper
//
//  Embeddings / Speech / ImageGen / Moderation chaaron wahi kaam karte hain
//  jo AiClient karta hai: URL banao, provider ke headers lagao, 429/5xx par
//  retry karo, galat jawab par AiError throw karo. Wo logic yahan ek jagah
//  rakha hai taaki chaaron .cpp me copy-paste na ho.
//
//  Ye header public nahi hai (include/nova me nahi jaata) — bahar se sirf
//  Embeddings.hpp / Speech.hpp / ImageGen.hpp / Moderation.hpp dikhte hain.
// ============================================================

#include <nova/Ai/Client.hpp>
#include <nova/Ai/Provider.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Types.hpp>

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>

namespace nova {
namespace Ai {
namespace detail {

// 429 / 5xx / network error -> retry karne ka fayda hai (AiClient jaisa hi)
inline bool mediaRetryableStatus(int status)
{
    return status == 0 || status == 429 || status >= 500;
}

// "Retry-After: 2" jaisa header seconds me hota hai
inline int mediaRetryAfterMs(const TransportResponse& response)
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

// base URL + path (AiClient::urlFor jaisa hi)
inline std::string mediaUrlFor(const AiConfig& config, const std::string& path)
{
    std::string base = config.baseUrl.empty() ? defaultBaseUrl(config.provider) : config.baseUrl;
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    if (path.empty()) return base;
    if (path.front() == '/') return base + path;
    return base + "/" + path;
}

// ek POST request: provider ke headers (auth + version) + body
inline TransportRequest mediaRequest(const AiConfig& config, const std::string& path,
                                     const std::string& body, const std::string& contentType)
{
    TransportRequest request;
    request.method = "POST";
    request.url = mediaUrlFor(config, path);
    request.headers = ProviderMapper::headers(config.provider, config.apiKey, config.organization,
                                              config.anthropicVersion);
    if (!contentType.empty()) request.headers["Content-Type"] = contentType;
    request.body = body;
    request.timeoutSeconds = config.timeoutSeconds;
    return request;
}

// JSON body wala POST
inline TransportRequest mediaJsonRequest(const AiConfig& config, const std::string& path,
                                         const Json& body)
{
    return mediaRequest(config, path, body.dump(), "application/json");
}

// retry + exponential backoff (AiClient::sendWithRetry jaisa hi)
inline TransportResponse mediaSend(const AiConfig& config, Transport& transport,
                                   const TransportRequest& request,
                                   std::size_t* requestCount = nullptr,
                                   std::size_t* retryCount = nullptr)
{
    int attempt = 0;
    while (true) {
        TransportResponse response = transport.send(request);
        if (requestCount) ++(*requestCount);

        if (!mediaRetryableStatus(response.status) || attempt >= config.maxRetries) return response;

        int delay = config.retryBaseDelayMs;
        for (int i = 0; i < attempt; ++i) {
            delay *= 2;
            if (delay >= config.retryMaxDelayMs) break;
        }
        const int serverSays = mediaRetryAfterMs(response);
        if (serverSays >= 0) delay = std::min(serverSays, config.retryMaxDelayMs);
        delay = std::min(delay, config.retryMaxDelayMs);
        if (delay < 0) delay = 0;

        ++attempt;
        if (retryCount) ++(*retryCount);
        if (delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    }
}

// galat status / galat JSON -> AiError (status + retryable ke saath)
inline void mediaEnsureOk(const TransportResponse& response, bool expectJson = true)
{
    Json body;
    const bool parsed = Json::tryParse(response.body, body);

    if (!response.ok()) {
        const std::string fallback = response.error.empty() ? response.body : response.error;
        throw AiError(ProviderMapper::errorMessage(parsed ? body : Json(), fallback),
                      response.status, mediaRetryableStatus(response.status));
    }
    if (expectJson && !parsed) {
        throw AiError("AI provider ka jawab JSON nahi tha: "
                          + response.body.substr(0, std::min<std::size_t>(response.body.size(), 200)),
                      response.status, false);
    }
}

// jawab ka JSON (ok response par hi bulao)
inline Json mediaJson(const TransportResponse& response)
{
    Json json;
    if (!Json::tryParse(response.body, json)) {
        throw AiError("AI provider ka jawab JSON nahi tha: "
                          + response.body.substr(0, std::min<std::size_t>(response.body.size(), 200)),
                      response.status, false);
    }
    return json;
}

// chhota safe string getter
inline std::string mediaStr(const Json& node, const char* key, const std::string& fallback = "")
{
    if (!node.isObject()) return fallback;
    const Json value = node.value(key, Json());
    return value.isString() ? value.asString() : fallback;
}

// chhota safe number getter
inline double mediaNum(const Json& node, const char* key, double fallback = 0.0)
{
    if (!node.isObject()) return fallback;
    const Json value = node.value(key, Json());
    return value.isNumber() ? value.toDouble() : fallback;
}

// provider ke jawab me "usage" ho to wahi nikaal lo (na ho to khali)
inline Usage mediaUsage(const Json& body)
{
    if (!body.isObject() || !body.contains("usage")) return Usage();
    return Usage::fromJson(body.value("usage", Json::object()));
}

} // namespace detail
} // namespace Ai
} // namespace nova
