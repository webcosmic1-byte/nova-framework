// ============================================================
//  nova::Sms — implementation
//  Twilio (form-encoded) + generic JSON HTTP provider, dono nova::Http::Client par
// ============================================================

#include <nova/Sms/SmsClient.hpp>

#include <nova/Encoding/Url.hpp>

#include <cctype>
#include <chrono>
#include <thread>

namespace nova {
namespace Sms {

namespace {

// "  name  " -> "name"
std::string trimmed(const std::string& text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) --end;
    return text.substr(begin, end - begin);
}

// Json se safe read (galat type par throw nahi)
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

} // namespace

// ---- render ----

std::string SmsClient::render(const std::string& text,
                              const std::map<std::string, std::string>& variables)
{
    std::string out;
    out.reserve(text.size() + 16);

    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t open = text.find("{{", pos);
        if (open == std::string::npos) {
            out.append(text, pos, text.size() - pos);
            break;
        }
        const std::size_t close = text.find("}}", open + 2);
        if (close == std::string::npos) {          // band nahi hua -> baaki jaisa hai waisa
            out.append(text, pos, text.size() - pos);
            break;
        }
        out.append(text, pos, open - pos);
        const std::string name = trimmed(text.substr(open + 2, close - open - 2));
        const auto it = variables.find(name);
        if (it != variables.end()) {
            out += it->second;
        } else {
            out.append(text, open, close + 2 - open);   // anjaan placeholder waisa hi
        }
        pos = close + 2;
    }
    return out;
}

// ---- Twilio ----

SmsResult TwilioSmsProvider::send(const SmsMessage& message)
{
    SmsResult result;
    const std::string from = message.from.empty() ? config_.from : message.from;
    if (message.to.empty()) {
        result.error = "Twilio: 'to' khaali hai";
        return result;
    }
    if (from.empty()) {
        result.error = "Twilio: 'from' number nahi mila (config ya message me do)";
        return result;
    }

    // form-encoded body: To=...&From=...&Body=...
    const std::string form = "To=" + Url::encodeForm(message.to) + "&From=" + Url::encodeForm(from) +
                             "&Body=" + Url::encodeForm(message.body);

    Http::Client client(config_.baseUrl);
    client.withBasicAuth(config_.accountSid, config_.authToken)
        .timeout(config_.timeoutSeconds)
        .withHeader("Accept", "application/json");

    const Http::ClientResponse res =
        client.request("POST", "/Messages.json", form, "application/x-www-form-urlencoded");
    result.status = res.status();
    result.body = res.body();

    if (!res.ok()) {
        result.error = httpErrorText(res);
        return result;
    }

    Json parsed;
    if (res.tryJson(parsed) && parsed.isObject()) {
        result.id = jsonStr(parsed["sid"]);
        if (result.id.empty()) result.id = jsonStr(parsed["id"]);
        const std::string status = jsonStr(parsed["status"]);
        if (status == "failed" || status == "undelivered") {
            result.error = jsonStr(parsed["error_message"]);
            if (result.error.empty()) result.error = "Twilio: message " + status;
            return result;
        }
    }
    result.ok = true;
    return result;
}

// ---- generic HTTP ----

Json HttpSmsProvider::buildPayload(const SmsMessage& message) const
{
    const auto nameFor = [this](const std::string& logical, const std::string& fallback) {
        const auto it = config_.fieldMap.find(logical);
        return it == config_.fieldMap.end() || it->second.empty() ? fallback : it->second;
    };

    Json payload = Json::object();
    payload[nameFor("to", "to")] = message.to;
    payload[nameFor("from", "from")] = message.from;
    payload[nameFor("body", "body")] = message.body;
    if (!message.data.empty()) {
        Json data = Json::object();
        for (const auto& item : message.data) data[item.first] = item.second;
        payload[nameFor("data", "data")] = data;
    }
    return payload;
}

SmsResult HttpSmsProvider::send(const SmsMessage& message)
{
    SmsResult result;
    if (config_.url.empty()) {
        result.error = "HttpSmsProvider: url khaali hai";
        return result;
    }
    if (message.to.empty()) {
        result.error = "HttpSmsProvider: 'to' khaali hai";
        return result;
    }

    Http::Client client;      // poora URL path me hi jaata hai
    client.timeout(config_.timeoutSeconds);
    if (!config_.bearerToken.empty()) client.withToken(config_.bearerToken);
    if (!config_.basicUser.empty()) client.withBasicAuth(config_.basicUser, config_.basicPassword);
    if (!config_.authHeader.empty()) client.withHeader(config_.authHeader, config_.authValue);
    for (const auto& header : config_.headers) client.withHeader(header.first, header.second);

    const Http::ClientResponse res = client.post(config_.url, buildPayload(message));
    result.status = res.status();
    result.body = res.body();

    if (!res.ok()) {
        result.error = httpErrorText(res);
        return result;
    }

    Json parsed;
    if (res.tryJson(parsed) && parsed.isObject() && !config_.idField.empty()) {
        result.id = jsonStr(parsed[config_.idField]);
    }
    result.ok = true;
    return result;
}

// ---- fake ----

SmsResult FakeSmsProvider::send(const SmsMessage& message)
{
    messages_.push_back(message);

    SmsResult result;
    result.status = 200;
    if (!nextError_.empty()) {
        result.error = nextError_;
        result.status = nextStatus_;
        nextError_.clear();
        return result;
    }
    result.ok = true;
    result.id = "fake-" + std::to_string(messages_.size());
    return result;
}

void FakeSmsProvider::failNext(const std::string& error)
{
    nextError_ = error.empty() ? "fake provider failure" : error;
}

const SmsMessage& FakeSmsProvider::last() const
{
    if (messages_.empty()) throw SmsError("FakeSmsProvider: abhi koi SMS nahi bheja gaya");
    return messages_.back();
}

void FakeSmsProvider::clear()
{
    messages_.clear();
    nextError_.clear();
}

// ---- client ----

SmsClient::SmsClient(std::shared_ptr<SmsProvider> provider) : provider_(std::move(provider)) {}

SmsClient& SmsClient::provider(std::shared_ptr<SmsProvider> newProvider)
{
    provider_ = std::move(newProvider);
    return *this;
}

SmsClient& SmsClient::from(const std::string& address)
{
    from_ = address;
    return *this;
}

SmsClient& SmsClient::templateText(const std::string& text)
{
    templateText_ = text;
    return *this;
}

SmsClient& SmsClient::retry(int count, int backoffMs)
{
    retryCount_ = count;
    retryBackoffMs_ = backoffMs;
    return *this;
}

SmsResult SmsClient::send(const SmsMessage& message)
{
    if (!provider_) {
        SmsResult result;
        result.error = "SmsClient: koi provider set nahi hai";
        return result;
    }

    SmsMessage prepared = message;
    if (prepared.from.empty()) prepared.from = from_;
    if (prepared.body.empty() && !templateText_.empty()) {
        prepared.body = render(templateText_, prepared.data);
    }
    if (prepared.to.empty()) {
        SmsResult result;
        result.error = "SmsClient: 'to' khaali hai";
        return result;
    }

    // fail par retry (5xx / network jaisa). backoff linear hai.
    SmsResult result = provider_->send(prepared);
    for (int attempt = 1; attempt <= retryCount_ && !result.ok; ++attempt) {
        if (retryBackoffMs_ > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(retryBackoffMs_ * attempt));
        }
        result = provider_->send(prepared);
    }
    return result;
}

SmsResult SmsClient::send(const std::string& to, const std::string& body)
{
    SmsMessage message;
    message.to = to;
    message.body = body;
    return send(message);
}

SmsResult SmsClient::sendTemplate(const std::string& to,
                                  const std::map<std::string, std::string>& variables)
{
    SmsMessage message;
    message.to = to;
    message.data = variables;
    if (!templateText_.empty()) {
        message.body = render(templateText_, variables);
    }
    return send(message);
}

} // namespace Sms
} // namespace nova
