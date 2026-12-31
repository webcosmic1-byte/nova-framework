// ============================================================
//  src/Ai/Embeddings.cpp — /embeddings client
//
//  Kaam: text (ya texts ka batch) ko vector me badalna. Request body
//  OpenAI-compatible shape ka hota hai, jawab ke "data" array ko index
//  ke hisaab se sort karke input ke order me vectors dete hain.
// ============================================================

#include <nova/Ai/Embeddings.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "MediaCommon.hpp"

namespace nova {
namespace Ai {

namespace {

const char* const kEmbeddingsPath = "/embeddings";

// data[] ka ek item -> vector<double>
std::vector<double> readVector(const Json& item)
{
    std::vector<double> out;
    const Json embedding = item.value("embedding", Json::array());
    if (!embedding.isArray()) return out;
    out.reserve(embedding.size());
    for (const Json& value : embedding) out.push_back(value.isNumber() ? value.toDouble() : 0.0);
    return out;
}

} // namespace

// ============================================================
//  construction / config
// ============================================================

EmbeddingsClient::EmbeddingsClient(AiConfig config) : config_(std::move(config))
{
    transport_ = std::make_shared<HttpTransport>();
}

EmbeddingsClient& EmbeddingsClient::setBaseUrl(const std::string& url)
{
    config_.baseUrl = url;
    return *this;
}

EmbeddingsClient& EmbeddingsClient::setApiKey(const std::string& key)
{
    config_.apiKey = key;
    return *this;
}

EmbeddingsClient& EmbeddingsClient::setModel(const std::string& model)
{
    if (!model.empty()) model_ = model;
    return *this;
}

EmbeddingsClient& EmbeddingsClient::setDimensions(int dimensions)
{
    dimensions_ = dimensions < 0 ? 0 : dimensions;
    return *this;
}

EmbeddingsClient& EmbeddingsClient::setTimeoutSeconds(int seconds)
{
    config_.timeoutSeconds = seconds;
    return *this;
}

EmbeddingsClient& EmbeddingsClient::setRetries(int count, int baseDelayMs)
{
    config_.maxRetries = count < 0 ? 0 : count;
    if (baseDelayMs >= 0) config_.retryBaseDelayMs = baseDelayMs;
    return *this;
}

EmbeddingsClient& EmbeddingsClient::setTransport(std::shared_ptr<Transport> transport)
{
    if (transport) transport_ = std::move(transport);
    return *this;
}

// ============================================================
//  request body
// ============================================================

namespace {

Json buildBody(const std::vector<std::string>& inputs, const std::string& model,
               int dimensions, const std::string& encodingFormat, const std::string& user,
               const Json& extraBody)
{
    Json body = Json::object();
    body["model"] = model;

    if (inputs.size() == 1) {
        // ek input -> seedha string (OpenAI isko string ya array dono leta hai)
        body["input"] = inputs[0];
    } else {
        Json array = Json::array();
        for (const std::string& text : inputs) array.pushBack(Json(text));
        body["input"] = array;
    }

    if (dimensions > 0) body["dimensions"] = dimensions;
    if (!encodingFormat.empty()) body["encoding_format"] = encodingFormat;
    if (!user.empty()) body["user"] = user;
    if (extraBody.isObject()) body.update(extraBody);
    return body;
}

} // namespace

// ============================================================
//  jawab ka parsing
// ============================================================

namespace {

EmbeddingResponse parseResponse(const Json& json, std::size_t expected)
{
    EmbeddingResponse out;
    out.raw = json;
    out.model = detail::mediaStr(json, "model");
    out.usage = detail::mediaUsage(json);

    const Json data = json.value("data", Json::array());
    if (!data.isArray()) throw AiError("embeddings ka jawab me 'data' array nahi tha");

    // data index ke hisaab se sort karo -> vectors input ke order me rahenge
    std::vector<std::pair<long long, std::vector<double>>> items;
    items.reserve(data.size());
    long long autoIndex = 0;
    for (const Json& item : data) {
        long long index = autoIndex;
        if (item.isObject()) {
            const Json indexValue = item.value("index", Json());
            if (indexValue.isNumber()) index = static_cast<long long>(indexValue.toLong());
        }
        items.emplace_back(index, readVector(item));
        ++autoIndex;
    }
    std::stable_sort(items.begin(), items.end(),
                     [](const auto& left, const auto& right) { return left.first < right.first; });

    out.vectors.reserve(items.size());
    for (auto& item : items) out.vectors.push_back(std::move(item.second));

    if (expected > 0 && out.vectors.size() != expected) {
        throw AiError("embeddings: " + std::to_string(expected) + " input bheje the par "
                      + std::to_string(out.vectors.size()) + " vector mile");
    }
    return out;
}

} // namespace

// ============================================================
//  calls
// ============================================================

EmbeddingResponse EmbeddingsClient::send(const std::vector<std::string>& inputs,
                                         const EmbeddingRequest& options)
{
    if (inputs.empty()) throw AiError("embeddings: koi input text nahi diya gaya");
    for (const std::string& text : inputs) {
        if (text.empty()) throw AiError("embeddings: khali text ka embedding nahi banta");
    }

    const std::string model = options.model.empty() ? model_ : options.model;
    const int dimensions = options.dimensions > 0 ? options.dimensions : dimensions_;

    const Json body = buildBody(inputs, model, dimensions, options.encodingFormat, options.user,
                                options.extraBody);
    const TransportRequest http = detail::mediaJsonRequest(config_, kEmbeddingsPath, body);

    const TransportResponse response =
        detail::mediaSend(config_, *transport_, http, &requestCount_, &retryCount_);
    detail::mediaEnsureOk(response, true);

    EmbeddingResponse out = parseResponse(detail::mediaJson(response), inputs.size());
    if (out.model.empty()) out.model = model;
    return out;
}

EmbeddingResponse EmbeddingsClient::embeddings(const std::string& text)
{
    return embeddings(text, EmbeddingRequest());
}

EmbeddingResponse EmbeddingsClient::embeddings(const std::string& text, const EmbeddingRequest& options)
{
    return send({text}, options);
}

EmbeddingResponse EmbeddingsClient::embeddings(const std::vector<std::string>& texts)
{
    return embeddings(texts, EmbeddingRequest());
}

EmbeddingResponse EmbeddingsClient::embeddings(const std::vector<std::string>& texts,
                                               const EmbeddingRequest& options)
{
    return send(texts, options);
}

std::vector<double> EmbeddingsClient::embed(const std::string& text)
{
    const EmbeddingResponse response = embeddings(text);
    return response.vectors.empty() ? std::vector<double>() : response.vectors.front();
}

std::vector<std::vector<double>> EmbeddingsClient::embedBatch(const std::vector<std::string>& texts)
{
    return embeddings(texts).vectors;
}

// ============================================================
//  cosine similarity
// ============================================================

double EmbeddingsClient::cosine(const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.size() != b.size()) {
        throw AiError("cosine: dono vectors ki lambai barabar honi chahiye ("
                      + std::to_string(a.size()) + " vs " + std::to_string(b.size()) + ")");
    }
    if (a.empty()) throw AiError("cosine: khali vector");

    double dot = 0.0;
    double normA = 0.0;
    double normB = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        dot += a[i] * b[i];
        normA += a[i] * a[i];
        normB += b[i] * b[i];
    }
    if (normA <= 0.0 || normB <= 0.0) return 0.0;      // zero vector -> similarity 0
    return dot / (std::sqrt(normA) * std::sqrt(normB));
}

} // namespace Ai
} // namespace nova
