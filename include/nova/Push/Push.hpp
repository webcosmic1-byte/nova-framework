#pragma once

#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <nova/Http/Client.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Push {

// ============================================================
//  nova::Push — mobile/web push notification helper
//
//  Usage:
//      nova::Push::FcmConfig fcm;
//      fcm.projectId = "my-app";            // endpoint: {baseUrl}/v1/projects/<id>/messages:send
//      fcm.bearerToken = "ya29.xxxx";       // OAuth2 access token
//
//      nova::Push::PushClient push(std::make_shared<nova::Push::FcmPushProvider>(fcm));
//
//      nova::Push::PushMessage msg;
//      msg.token = "device-token-abc";
//      msg.title = "Order shipped";
//      msg.body  = "Aapka parcel kal pahunchega";
//      msg.data["order_id"] = "42";
//
//      nova::Push::PushResult r = push.send(msg);
//      // ya ek saath kai:
//      nova::Push::BatchResult batch = push.sendBatch({msg1, msg2, msg3});
//      batch.successCount(); batch.allOk(); batch.results[0].ok;
//
//  Providers:
//      FcmPushProvider      — FCM HTTP v1: POST {baseUrl}/v1/projects/<projectId>/messages:send
//                             body: {"message":{"token":..,"notification":{..},"data":{..}}}
//      WebhookPushProvider  — koi bhi apna endpoint (JSON POST {"token","title","body","data"})
//      FakePushProvider     — kuch bhejta nahi, yaad rakhta hai (tests)
//
//  Batch send ek-ek karke chalta hai (provider ki marzi), aur har message ka
//  apna result hota hai — ek fail hone se baaki nahi rukte.
// ============================================================

// galat use (provider set nahi, khaali token...)
class PushError : public std::runtime_error {
public:
    explicit PushError(const std::string& what) : std::runtime_error(what) {}
};

struct PushMessage {
    std::string token;                              // device token (FCM registration token)
    std::string topic;                              // token ke bajaye topic par bhejna ho
    std::string title;
    std::string body;
    std::string imageUrl;                           // optional (FCM notification.image)
    std::string clickAction;                        // optional deep-link / route
    std::map<std::string, std::string> data;        // extra key-value (sab string)

    bool hasTarget() const { return !token.empty() || !topic.empty(); }
};

struct PushResult {
    bool ok = false;
    int status = 0;                                 // HTTP status (0 = transport error)
    std::string id;                                 // provider message id
    std::string error;
    std::string body;                               // raw response (debug)
    std::size_t index = 0;                          // batch me kaun sa message tha
};

// ---- provider interface ----
class PushProvider {
public:
    virtual ~PushProvider() = default;
    virtual std::string name() const = 0;
    virtual PushResult send(const PushMessage& message) = 0;
};

// ---- FCM HTTP v1 ----
struct FcmConfig {
    std::string projectId;                          // khaali -> projectId ke bina URL? nahi, zaroori
    std::string bearerToken;                        // OAuth2 access token
    std::string baseUrl = "https://fcm.googleapis.com";
    int timeoutSeconds = 15;
};

class FcmPushProvider : public PushProvider {
public:
    explicit FcmPushProvider(const FcmConfig& config) : config_(config) {}

    std::string name() const override { return "fcm"; }
    PushResult send(const PushMessage& message) override;

    // jo JSON jaayega (tests/debug ke liye)
    Json buildPayload(const PushMessage& message) const;
    // poori URL: {baseUrl}/v1/projects/{projectId}/messages:send
    std::string endpoint() const;

    const FcmConfig& config() const { return config_; }

private:
    FcmConfig config_;
};

// ---- generic webhook ----
struct WebhookConfig {
    std::string url;                                // poora endpoint
    std::string bearerToken;                        // optional
    std::map<std::string, std::string> headers;     // extra headers
    int timeoutSeconds = 15;
};

class WebhookPushProvider : public PushProvider {
public:
    explicit WebhookPushProvider(const WebhookConfig& config) : config_(config) {}

    std::string name() const override { return "webhook"; }
    PushResult send(const PushMessage& message) override;

    Json buildPayload(const PushMessage& message) const;
    const WebhookConfig& config() const { return config_; }

private:
    WebhookConfig config_;
};

// ---- fake (tests / dry-run) ----
class FakePushProvider : public PushProvider {
public:
    std::string name() const override { return "fake"; }
    PushResult send(const PushMessage& message) override;

    // agle send fail (error text ke saath)
    void failNext(const std::string& error = "fake push failure", int status = 500);
    // sirf us token wala send fail (batch me ek fail karwane ke liye)
    void failToken(const std::string& token, const std::string& error = "unregistered token");

    const std::vector<PushMessage>& messages() const { return messages_; }
    const PushMessage& last() const;
    std::size_t count() const { return messages_.size(); }
    void clear();

private:
    std::vector<PushMessage> messages_;
    std::string nextError_;
    int nextStatus_ = 500;
    std::map<std::string, std::string> failedTokens_;
};

struct BatchResult {
    std::vector<PushResult> results;

    std::size_t successCount() const;
    std::size_t failureCount() const;
    bool allOk() const { return !results.empty() && failureCount() == 0; }
    std::size_t size() const { return results.size(); }
};

class PushClient {
public:
    explicit PushClient(std::shared_ptr<PushProvider> provider = nullptr);

    PushClient& provider(std::shared_ptr<PushProvider> newProvider);
    std::shared_ptr<PushProvider> provider() const { return provider_; }

    PushResult send(const PushMessage& message);
    // ek saath kai — har message ka apna result, ek fail se baaki nahi rukte
    BatchResult sendBatch(const std::vector<PushMessage>& messages);
    // ek hi message, kai tokens par (title/body/data same)
    BatchResult sendToTokens(const std::vector<std::string>& tokens, const std::string& title,
                             const std::string& body,
                             const std::map<std::string, std::string>& data = {});

private:
    std::shared_ptr<PushProvider> provider_;
};

} // namespace Push
} // namespace nova
