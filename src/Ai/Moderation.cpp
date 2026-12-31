// ============================================================
//  src/Ai/Moderation.cpp — /moderations client
//
//  Text bhejo, jawab me flagged + har category ka score aata hai.
//  Kaam sirf itna: body banao, jawab parse karo, sabse zyada score wali
//  category nikaal do (topCategory).
// ============================================================

#include <nova/Ai/Moderation.hpp>

#include <map>
#include <string>
#include <vector>

#include "MediaCommon.hpp"

namespace nova {
namespace Ai {

namespace {

const char* const kModerationsPath = "/moderations";

Json buildBody(const std::vector<std::string>& inputs, const std::string& model)
{
    Json body = Json::object();
    body["model"] = model;
    if (inputs.size() == 1) {
        body["input"] = inputs[0];
    } else {
        Json array = Json::array();
        for (const std::string& text : inputs) array.pushBack(Json(text));
        body["input"] = array;
    }
    return body;
}

ModerationResult parseResult(const Json& item)
{
    ModerationResult out;
    out.raw = item;

    const Json flagged = item.value("flagged", Json(false));
    out.flagged = flagged.isBoolean() ? flagged.toBool() : false;

    // category_scores: { "harassment": 0.02, ... }
    const Json scores = item.value("category_scores", Json::object());
    if (scores.isObject()) {
        for (const auto& entry : scores.getObject()) {
            out.categoryScores[entry.first] =
                entry.second.isNumber() ? entry.second.toDouble() : 0.0;
        }
    }

    // categories: { "harassment": false, "hate": true, ... } -> sirf true wale
    const Json categories = item.value("categories", Json::object());
    if (categories.isObject()) {
        for (const auto& entry : categories.getObject()) {
            if (entry.second.isBoolean() && entry.second.toBool()) out.categories.push_back(entry.first);
        }
    }
    return out;
}

} // namespace

// ============================================================
//  ModerationResult ke helpers
// ============================================================

std::string ModerationResult::topCategory() const
{
    std::string best;
    double bestScore = -1.0;
    for (const auto& entry : categoryScores) {
        // barabar score par pehla (map ka alphabetical order) hi rehta hai
        if (entry.second > bestScore) {
            bestScore = entry.second;
            best = entry.first;
        }
    }
    return best;
}

double ModerationResult::topScore() const
{
    double best = 0.0;
    for (const auto& entry : categoryScores) {
        if (entry.second > best) best = entry.second;
    }
    return best;
}

double ModerationResult::score(const std::string& category) const
{
    const auto it = categoryScores.find(category);
    return it == categoryScores.end() ? 0.0 : it->second;
}

bool ModerationResult::isCategory(const std::string& category) const
{
    for (const std::string& name : categories) {
        if (name == category) return true;
    }
    return false;
}

// ============================================================
//  construction / config
// ============================================================

ModerationClient::ModerationClient(AiConfig config) : config_(std::move(config))
{
    transport_ = std::make_shared<HttpTransport>();
}

ModerationClient& ModerationClient::setBaseUrl(const std::string& url)
{
    config_.baseUrl = url;
    return *this;
}

ModerationClient& ModerationClient::setApiKey(const std::string& key)
{
    config_.apiKey = key;
    return *this;
}

ModerationClient& ModerationClient::setModel(const std::string& model)
{
    if (!model.empty()) model_ = model;
    return *this;
}

ModerationClient& ModerationClient::setTimeoutSeconds(int seconds)
{
    config_.timeoutSeconds = seconds;
    return *this;
}

ModerationClient& ModerationClient::setRetries(int count, int baseDelayMs)
{
    config_.maxRetries = count < 0 ? 0 : count;
    if (baseDelayMs >= 0) config_.retryBaseDelayMs = baseDelayMs;
    return *this;
}

ModerationClient& ModerationClient::setTransport(std::shared_ptr<Transport> transport)
{
    if (transport) transport_ = std::move(transport);
    return *this;
}

// ============================================================
//  calls
// ============================================================

ModerationResponse ModerationClient::send(const std::vector<std::string>& inputs)
{
    if (inputs.empty()) throw AiError("moderation: koi input text nahi diya gaya");

    const Json body = buildBody(inputs, model_);
    const TransportRequest http = detail::mediaJsonRequest(config_, kModerationsPath, body);

    const TransportResponse response =
        detail::mediaSend(config_, *transport_, http, &requestCount_, &retryCount_);
    detail::mediaEnsureOk(response, true);

    const Json json = detail::mediaJson(response);
    const Json results = json.value("results", Json::array());
    if (!results.isArray()) throw AiError("moderation: jawab me 'results' array nahi tha");

    ModerationResponse out;
    out.raw = json;
    const std::string model = detail::mediaStr(json, "model", model_);
    for (const Json& item : results) {
        if (!item.isObject()) continue;
        ModerationResult result = parseResult(item);
        result.model = model;
        out.results.push_back(std::move(result));
    }

    if (out.results.size() != inputs.size()) {
        throw AiError("moderation: " + std::to_string(inputs.size()) + " input bheje the par "
                      + std::to_string(out.results.size()) + " result mile");
    }
    return out;
}

ModerationResult ModerationClient::moderate(const std::string& text)
{
    if (text.empty()) throw AiError("moderation: khali text bheja nahi jaata");
    return send({text}).results.front();
}

ModerationResponse ModerationClient::moderate(const std::vector<std::string>& texts)
{
    return send(texts);
}

bool ModerationClient::isFlagged(const std::string& text)
{
    if (text.empty()) return false;          // khali text par network ki zaroorat nahi
    return moderate(text).flagged;
}

} // namespace Ai
} // namespace nova
