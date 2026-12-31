#pragma once

// ============================================================
//  nova::Ai::Moderation — OpenAI-compatible /moderations client
//
//  Usage:
//      nova::Ai::AiConfig config;
//      config.apiKey = "sk-...";
//      nova::Ai::ModerationClient mod(config);
//
//      nova::Ai::ModerationResult r = mod.moderate("tum bevakoof ho");
//      r.flagged;                      // true/false
//      r.categoryScores["harassment"]; // 0.0 .. 1.0
//      r.topCategory();                // "harassment" (sabse zyada score wala)
//      r.topScore();                   // 0.87
//
//      // batch — ek call me kai text
//      nova::Ai::ModerationResponse all = mod.moderate({"hello", "dhamki"});
//      all.results[0].flagged;
//
//  Request body:
//      {"model":"omni-moderation-latest","input":"text"}
//      {"model":"omni-moderation-latest","input":["a","b"]}
//
//  Default model "omni-moderation-latest" hai (AiConfig.model chat model ke
//  liye hota hai). Base URL / api key / retry / timeout AiConfig se aate hain.
//
//  Transport pluggable hai (setTransport) -> tests bina internet ke chalte hain.
// ============================================================

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Ai/Client.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Types.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  ModerationResult — ek text ka faisla
// ============================================================
struct ModerationResult {
    bool flagged = false;
    std::map<std::string, double> categoryScores;   // category -> score (0..1)
    std::vector<std::string> categories;            // jo categories true aayi
    std::string model;
    Json raw;                                       // provider ka poora JSON

    // sabse zyada score wali category; scores khali -> ""
    std::string topCategory() const;
    double topScore() const;

    // ek category ka score (na ho to 0.0)
    double score(const std::string& category) const;

    // kya ye category flagged hai?
    bool isCategory(const std::string& category) const;
};

// ============================================================
//  ModerationResponse — batch ka jawab
// ============================================================
struct ModerationResponse {
    std::vector<ModerationResult> results;   // input ke order me
    Json raw;

    std::size_t size() const { return results.size(); }
    bool empty() const { return results.empty(); }
};

// ============================================================
//  ModerationClient
// ============================================================
class ModerationClient {
public:
    explicit ModerationClient(AiConfig config = AiConfig());

    // ---- config (AiClient wala hi AiConfig) ----
    const AiConfig& config() const { return config_; }
    AiConfig& config() { return config_; }

    ModerationClient& setBaseUrl(const std::string& url);
    ModerationClient& setApiKey(const std::string& key);
    ModerationClient& setModel(const std::string& model);      // default "omni-moderation-latest"
    ModerationClient& setTimeoutSeconds(int seconds);
    ModerationClient& setRetries(int count, int baseDelayMs = -1);

    // ---- transport (tests/mock ke liye) ----
    ModerationClient& setTransport(std::shared_ptr<Transport> transport);
    std::shared_ptr<Transport> transport() const { return transport_; }

    // ---- calls ----
    ModerationResult moderate(const std::string& text);
    ModerationResponse moderate(const std::vector<std::string>& texts);

    // shortcut: flagged? (text khali -> false, bina network ke)
    bool isFlagged(const std::string& text);

    std::size_t requestCount() const { return requestCount_; }
    std::size_t retryCount() const { return retryCount_; }

private:
    ModerationResponse send(const std::vector<std::string>& inputs);

    AiConfig config_;
    std::shared_ptr<Transport> transport_;
    std::string model_ = "omni-moderation-latest";

    std::size_t requestCount_ = 0;
    std::size_t retryCount_ = 0;
};

} // namespace Ai
} // namespace nova
