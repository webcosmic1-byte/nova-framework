// ============================================================
//  nova::Push — implementation
//  FCM HTTP v1 (JSON + bearer) / generic webhook / fake
// ============================================================

#include <nova/Push/Push.hpp>

namespace nova {
namespace Push {

namespace {

std::string jsonStr(const Json& value)
{
    return value.isString() ? value.asString() : std::string();
}

std::string httpErrorText(const Http::ClientResponse& res)
{
    if (res.hasError()) return res.error().empty() ? "transport error" : res.error();
    const std::string& body = res.body();
    if (!body.empty() && body.size() <= 200) return body;
    return "HTTP " + std::to_string(res.status());
}

Json dataObject(const std::map<std::string, std::string>& data)
{
    Json out = Json::object();
    for (const auto& item : data) out[item.first] = item.second;
    return out;
}

} // namespace

// ---- FCM ----

std::string FcmPushProvider::endpoint() const
{
    return config_.baseUrl + "/v1/projects/" + config_.projectId + "/messages:send";
}

Json FcmPushProvider::buildPayload(const PushMessage& message) const
{
    Json msg = Json::object();
    if (!message.token.empty()) msg["token"] = message.token;
    else if (!message.topic.empty()) msg["topic"] = message.topic;

    Json notification = Json::object();
    if (!message.title.empty()) notification["title"] = message.title;
    if (!message.body.empty()) notification["body"] = message.body;
    if (!message.imageUrl.empty()) notification["image"] = message.imageUrl;
    if (!notification.empty()) msg["notification"] = notification;

    if (!message.data.empty()) msg["data"] = dataObject(message.data);
    if (!message.clickAction.empty()) {
        Json android = Json::object();
        Json click = Json::object();
        click["click_action"] = message.clickAction;
        android["notification"] = click;
        msg["android"] = android;
    }

    Json root = Json::object();
    root["message"] = msg;
    return root;
}

PushResult FcmPushProvider::send(const PushMessage& message)
{
    PushResult result;
    if (config_.projectId.empty()) {
        result.error = "FCM: projectId khaali hai";
        return result;
    }
    if (!message.hasTarget()) {
        result.error = "FCM: token ya topic me se ek chahiye";
        return result;
    }

    Http::Client client;
    client.timeout(config_.timeoutSeconds).withHeader("Accept", "application/json");
    if (!config_.bearerToken.empty()) client.withToken(config_.bearerToken);

    const Http::ClientResponse res = client.post(endpoint(), buildPayload(message));
    result.status = res.status();
    result.body = res.body();

    if (!res.ok()) {
        result.error = httpErrorText(res);
        return result;
    }

    Json parsed;
    if (res.tryJson(parsed) && parsed.isObject()) {
        result.id = jsonStr(parsed["name"]);       // FCM: "projects/<p>/messages/<id>"
    }
    result.ok = true;
    return result;
}

// ---- webhook ----

Json WebhookPushProvider::buildPayload(const PushMessage& message) const
{
    Json payload = Json::object();
    payload["token"] = message.token;
    payload["topic"] = message.topic;
    payload["title"] = message.title;
    payload["body"] = message.body;
    if (!message.imageUrl.empty()) payload["image"] = message.imageUrl;
    if (!message.clickAction.empty()) payload["click_action"] = message.clickAction;
    payload["data"] = dataObject(message.data);
    return payload;
}

PushResult WebhookPushProvider::send(const PushMessage& message)
{
    PushResult result;
    if (config_.url.empty()) {
        result.error = "WebhookPushProvider: url khaali hai";
        return result;
    }
    if (!message.hasTarget()) {
        result.error = "WebhookPushProvider: token ya topic me se ek chahiye";
        return result;
    }

    Http::Client client;
    client.timeout(config_.timeoutSeconds).withHeader("Accept", "application/json");
    if (!config_.bearerToken.empty()) client.withToken(config_.bearerToken);
    for (const auto& header : config_.headers) client.withHeader(header.first, header.second);

    const Http::ClientResponse res = client.post(config_.url, buildPayload(message));
    result.status = res.status();
    result.body = res.body();

    if (!res.ok()) {
        result.error = httpErrorText(res);
        return result;
    }
    Json parsed;
    if (res.tryJson(parsed) && parsed.isObject()) result.id = jsonStr(parsed["id"]);
    result.ok = true;
    return result;
}

// ---- fake ----

PushResult FakePushProvider::send(const PushMessage& message)
{
    messages_.push_back(message);

    PushResult result;
    result.status = 200;
    result.id = "fake-push-" + std::to_string(messages_.size());

    if (!message.hasTarget()) {
        result.ok = false;
        result.status = 400;
        result.error = "fake provider: token ya topic me se ek chahiye";
        result.id.clear();
        return result;
    }

    const auto tokenFail = failedTokens_.find(message.token);
    if (tokenFail != failedTokens_.end()) {
        result.ok = false;
        result.status = 404;
        result.error = tokenFail->second;
        result.id.clear();
        return result;
    }
    if (!nextError_.empty()) {
        result.ok = false;
        result.status = nextStatus_;
        result.error = nextError_;
        result.id.clear();
        nextError_.clear();
        return result;
    }
    result.ok = true;
    return result;
}

void FakePushProvider::failNext(const std::string& error, int status)
{
    nextError_ = error.empty() ? "fake push failure" : error;
    nextStatus_ = status;
}

void FakePushProvider::failToken(const std::string& token, const std::string& error)
{
    failedTokens_[token] = error.empty() ? "unregistered token" : error;
}

const PushMessage& FakePushProvider::last() const
{
    if (messages_.empty()) throw PushError("FakePushProvider: abhi koi push nahi bheji gayi");
    return messages_.back();
}

void FakePushProvider::clear()
{
    messages_.clear();
    nextError_.clear();
    failedTokens_.clear();
}

// ---- batch ----

std::size_t BatchResult::successCount() const
{
    std::size_t count = 0;
    for (const PushResult& r : results) {
        if (r.ok) ++count;
    }
    return count;
}

std::size_t BatchResult::failureCount() const { return results.size() - successCount(); }

// ---- client ----

PushClient::PushClient(std::shared_ptr<PushProvider> provider) : provider_(std::move(provider)) {}

PushClient& PushClient::provider(std::shared_ptr<PushProvider> newProvider)
{
    provider_ = std::move(newProvider);
    return *this;
}

PushResult PushClient::send(const PushMessage& message)
{
    if (!provider_) {
        PushResult result;
        result.error = "PushClient: koi provider set nahi hai";
        return result;
    }
    return provider_->send(message);
}

BatchResult PushClient::sendBatch(const std::vector<PushMessage>& messages)
{
    BatchResult batch;
    batch.results.reserve(messages.size());
    for (std::size_t i = 0; i < messages.size(); ++i) {
        PushResult result = send(messages[i]);
        result.index = i;
        batch.results.push_back(result);
    }
    return batch;
}

BatchResult PushClient::sendToTokens(const std::vector<std::string>& tokens,
                                     const std::string& title, const std::string& body,
                                     const std::map<std::string, std::string>& data)
{
    std::vector<PushMessage> messages;
    messages.reserve(tokens.size());
    for (const std::string& token : tokens) {
        PushMessage message;
        message.token = token;
        message.title = title;
        message.body = body;
        message.data = data;
        messages.push_back(message);
    }
    return sendBatch(messages);
}

} // namespace Push
} // namespace nova
