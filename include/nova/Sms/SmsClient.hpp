#pragma once

#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <nova/Http/Client.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Sms {

// ============================================================
//  nova::Sms — SMS bhejne ka chhota layer (provider pluggable)
//
//  Usage:
//      nova::Sms::TwilioConfig tw;
//      tw.accountSid = "ACxxxx"; tw.authToken = "xxxx";
//      tw.from = "+15005550006";
//
//      nova::Sms::SmsClient sms(std::make_shared<nova::Sms::TwilioSmsProvider>(tw));
//      sms.templateText("Hi {{name}}, aapka code {{code}} hai");
//      nova::Sms::SmsResult r = sms.sendTemplate("+919812345678",
//                                                {{"name", "Ravi"}, {"code", "123456"}});
//      if (!r.ok) { /* r.error dekho */ }
//
//  Providers:
//      TwilioSmsProvider  — POST {baseUrl}/Messages.json, form-encoded (To/From/Body),
//                           basic auth AccountSid:AuthToken
//      HttpSmsProvider    — koi bhi generic JSON POST endpoint (field names config se)
//      FakeSmsProvider    — kuch bhejta nahi, yaad rakhta hai (tests / dry-run)
//
//  Sab kuch nova::Http::Client ke upar hai — TLS/retry/timeout wahi handle karta hai.
// ============================================================

// galat use (provider set nahi hai, khaali message...)
class SmsError : public std::runtime_error {
public:
    explicit SmsError(const std::string& what) : std::runtime_error(what) {}
};

struct SmsMessage {
    std::string to;                                  // E.164: "+919812345678"
    std::string from;                                // khaali -> client ka default from
    std::string body;                                // final text
    std::map<std::string, std::string> data;         // template ke variables
};

struct SmsResult {
    bool ok = false;
    int status = 0;                                  // HTTP status (0 = transport error)
    std::string id;                                  // provider ka message id (sid / id)
    std::string error;                               // fail ka reason
    std::string body;                                // raw response body (debug ke liye)
};

// ---- provider interface ----
class SmsProvider {
public:
    virtual ~SmsProvider() = default;
    virtual std::string name() const = 0;
    virtual SmsResult send(const SmsMessage& message) = 0;
};

// ---- Twilio-jaisa provider (form-encoded) ----
struct TwilioConfig {
    std::string accountSid;                          // basic auth user
    std::string authToken;                           // basic auth password
    std::string baseUrl = "https://api.twilio.com";
    std::string from;                                // default sender number
    int timeoutSeconds = 15;
};

class TwilioSmsProvider : public SmsProvider {
public:
    explicit TwilioSmsProvider(const TwilioConfig& config) : config_(config) {}

    std::string name() const override { return "twilio"; }
    SmsResult send(const SmsMessage& message) override;

    const TwilioConfig& config() const { return config_; }

private:
    TwilioConfig config_;
};

// ---- generic HTTP provider (JSON POST) ----
struct HttpProviderConfig {
    std::string url;                                 // poora endpoint: "https://sms.example.com/send"
    std::string bearerToken;                         // Authorization: Bearer <token> (optional)
    std::string basicUser;                           // basic auth (optional)
    std::string basicPassword;
    std::string authHeader;                          // e.g. "X-Api-Key" (optional)
    std::string authValue;
    std::map<std::string, std::string> headers;      // extra headers
    // body me keys ke naam badalne ke liye: "to" -> "mobile", "body" -> "message"
    std::map<std::string, std::string> fieldMap;
    std::string idField = "id";                      // response me message id kahan hai
    int timeoutSeconds = 15;
};

class HttpSmsProvider : public SmsProvider {
public:
    explicit HttpSmsProvider(const HttpProviderConfig& config) : config_(config) {}

    std::string name() const override { return "http"; }
    SmsResult send(const SmsMessage& message) override;

    // provider ko kya bhejne wala tha (tests/debug ke liye)
    Json buildPayload(const SmsMessage& message) const;

    const HttpProviderConfig& config() const { return config_; }

private:
    HttpProviderConfig config_;
};

// ---- fake provider (tests / dry-run) ----
class FakeSmsProvider : public SmsProvider {
public:
    std::string name() const override { return "fake"; }
    SmsResult send(const SmsMessage& message) override;

    // agla send fail karwa do (error text ke saath)
    void failNext(const std::string& error = "fake provider failure");
    const std::vector<SmsMessage>& messages() const { return messages_; }
    const SmsMessage& last() const;
    std::size_t count() const { return messages_.size(); }
    void clear();

private:
    std::vector<SmsMessage> messages_;
    std::string nextError_;
    int nextStatus_ = 500;
};

// ---- client ----
class SmsClient {
public:
    explicit SmsClient(std::shared_ptr<SmsProvider> provider = nullptr);

    SmsClient& provider(std::shared_ptr<SmsProvider> newProvider);
    std::shared_ptr<SmsProvider> provider() const { return provider_; }
    SmsClient& from(const std::string& address);              // default sender
    SmsClient& templateText(const std::string& text);         // "Hi {{name}}, code {{code}}"
    SmsClient& retry(int count, int backoffMs = 100);         // HTTP retry (5xx / connection)

    // seedha bhejo (body pehle se ready hai)
    SmsResult send(const SmsMessage& message);
    SmsResult send(const std::string& to, const std::string& body);

    // template + variables se body banao aur bhejo
    SmsResult sendTemplate(const std::string& to,
                           const std::map<std::string, std::string>& variables);

    const std::string& templateText() const { return templateText_; }
    const std::string& from() const { return from_; }

    // "Hi {{name}}, your code is {{code}}" + {"name":"Ravi","code":"123456"}
    //   -> "Hi Ravi, your code is 123456"
    // Anjaan placeholder waise hi rehta hai (chupchap khaali nahi karta).
    static std::string render(const std::string& text,
                              const std::map<std::string, std::string>& variables);

private:
    std::shared_ptr<SmsProvider> provider_;
    std::string from_;
    std::string templateText_;
    int retryCount_ = 0;
    int retryBackoffMs_ = 100;
};

} // namespace Sms
} // namespace nova
