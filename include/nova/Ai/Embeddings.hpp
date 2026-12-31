#pragma once

// ============================================================
//  nova::Ai::Embeddings — OpenAI-compatible /embeddings client
//
//  Usage:
//      nova::Ai::AiConfig config;
//      config.apiKey = "sk-...";
//      nova::Ai::EmbeddingsClient emb(config);
//
//      // ek text
//      nova::Ai::EmbeddingResponse res = emb.embeddings("namaste duniya");
//      res.vectors[0];                    // vector<double>
//      res.usage.totalTokens;             // is request ke tokens
//
//      // batch — jawab hamesha input ke order me
//      auto res2 = emb.embeddings({"pehla", "doosra", "teesra"});
//      res2.vectors.size();               // 3
//
//      // chhote shortcuts
//      std::vector<double> v = emb.embed("hello");
//      double sim = nova::Ai::EmbeddingsClient::cosine(res.vectors[0], res.vectors[1]);
//
//  Request body:
//      {"model":"text-embedding-3-small","input":"text"}            // single
//      {"model":"text-embedding-3-small","input":["a","b"]}         // batch
//      {"model":"...","input":["a","b"],"dimensions":256}           // dimensions diya to
//
//  Endpoint /embeddings OpenAI-compatible providers (OpenAI, Ollama,
//  LM Studio, vLLM...) par same hai. Base URL, api key, retry, timeout sab
//  wahi AiConfig se aate hain jo AiClient use karta hai.
//
//  Transport pluggable hai (setTransport) -> tests bina internet ke chalte hain.
// ============================================================

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <nova/Ai/Client.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Types.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  EmbeddingRequest — per-call override (sab optional)
// ============================================================
struct EmbeddingRequest {
    std::string model;                  // khali -> client ka model
    int dimensions = 0;                 // 0 = bhejo hi nahi
    std::string encodingFormat;         // "float" / "base64"; khali = provider default
    std::string user;                   // OpenAI ka optional "user" field
    Json extraBody = Json::object();    // har request me jodne wale extra fields
};

// ============================================================
//  EmbeddingResponse — vectors input ke order me + usage
// ============================================================
struct EmbeddingResponse {
    std::vector<std::vector<double>> vectors;   // index ke hisaab se sorted
    Usage usage;
    std::string model;
    Json raw;                                   // provider ka poora JSON

    std::size_t size() const { return vectors.size(); }
    bool empty() const { return vectors.empty(); }
};

// ============================================================
//  EmbeddingsClient
// ============================================================
class EmbeddingsClient {
public:
    explicit EmbeddingsClient(AiConfig config = AiConfig());

    // ---- config (AiClient wala hi AiConfig) ----
    const AiConfig& config() const { return config_; }
    AiConfig& config() { return config_; }

    EmbeddingsClient& setBaseUrl(const std::string& url);
    EmbeddingsClient& setApiKey(const std::string& key);
    EmbeddingsClient& setModel(const std::string& model);
    EmbeddingsClient& setDimensions(int dimensions);
    EmbeddingsClient& setTimeoutSeconds(int seconds);
    EmbeddingsClient& setRetries(int count, int baseDelayMs = -1);

    // ---- transport (tests/mock ke liye) ----
    EmbeddingsClient& setTransport(std::shared_ptr<Transport> transport);
    std::shared_ptr<Transport> transport() const { return transport_; }

    // ---- calls ----
    // ek text -> ek vector
    EmbeddingResponse embeddings(const std::string& text);
    EmbeddingResponse embeddings(const std::string& text, const EmbeddingRequest& options);

    // batch -> utne hi vectors, input ke order me
    EmbeddingResponse embeddings(const std::vector<std::string>& texts);
    EmbeddingResponse embeddings(const std::vector<std::string>& texts, const EmbeddingRequest& options);

    // shortcuts
    std::vector<double> embed(const std::string& text);
    std::vector<std::vector<double>> embedBatch(const std::vector<std::string>& texts);

    // ---- helpers ----
    // cosine similarity; lambai alag ya khali vector -> AiError
    static double cosine(const std::vector<double>& a, const std::vector<double>& b);

    // kitni HTTP calls gayi / unme se kitni retry thi
    std::size_t requestCount() const { return requestCount_; }
    std::size_t retryCount() const { return retryCount_; }

private:
    EmbeddingResponse send(const std::vector<std::string>& inputs, const EmbeddingRequest& options);

    AiConfig config_;
    std::shared_ptr<Transport> transport_;
    std::string model_ = "text-embedding-3-small";
    int dimensions_ = 0;                // 0 = bhejo hi nahi

    std::size_t requestCount_ = 0;
    std::size_t retryCount_ = 0;
};

} // namespace Ai
} // namespace nova
