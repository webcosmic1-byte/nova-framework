// ============================================================
//  nova::Payment::Stripe — implementation
//  PaymentIntents (form-encoded) nova::Http::Client par, webhook
//  signature nova::Hmac par (constant-time compare + tolerance)
// ============================================================

#include <nova/Payment/Stripe.hpp>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Encoding/Url.hpp>
#include <nova/Http/Client.hpp>

#include <cstdlib>
#include <vector>

namespace nova {
namespace Payment {

namespace {

std::string jsonStr(const Json& value)
{
    return value.isString() ? value.asString() : std::string();
}

std::int64_t jsonInt(const Json& value)
{
    if (value.isNumberInteger()) return static_cast<std::int64_t>(value.toLong());
    if (value.isNumber()) return static_cast<std::int64_t>(value.toDouble());
    return 0;
}

std::string httpErrorText(const Http::ClientResponse& res)
{
    if (res.hasError()) return res.error().empty() ? "transport error" : res.error();
    Json parsed;
    if (res.tryJson(parsed) && parsed.isObject()) {
        const Json err = parsed["error"];
        if (err.isObject()) {
            const std::string message = jsonStr(err["message"]);
            if (!message.empty()) return message;
        }
    }
    const std::string& body = res.body();
    if (!body.empty() && body.size() <= 200) return body;
    return "HTTP " + std::to_string(res.status());
}

// "t=123,v1=abc,v1=def" -> t + saare v1
struct SignatureHeader {
    bool hasTimestamp = false;
    std::int64_t timestamp = 0;
    std::vector<std::string> signatures;
};

SignatureHeader parseSignatureHeader(const std::string& header)
{
    SignatureHeader out;
    std::size_t pos = 0;
    while (pos <= header.size()) {
        std::size_t comma = header.find(',', pos);
        if (comma == std::string::npos) comma = header.size();
        std::string part = header.substr(pos, comma - pos);

        // aage-peeche ki space
        std::size_t begin = 0;
        while (begin < part.size() && (part[begin] == ' ' || part[begin] == '\t')) ++begin;
        const std::size_t eq = part.find('=', begin);
        if (eq != std::string::npos) {
            const std::string key = part.substr(begin, eq - begin);
            const std::string value = part.substr(eq + 1);
            if (key == "t") {
                out.timestamp = std::strtoll(value.c_str(), nullptr, 10);
                out.hasTimestamp = !value.empty();
            } else if (key == "v1") {
                out.signatures.push_back(value);
            }
        }
        if (comma == header.size()) break;
        pos = comma + 1;
    }
    return out;
}

} // namespace

Stripe::Stripe(const StripeConfig& config) : config_(config) {}

// ---- PaymentIntent ----

StripePaymentIntent Stripe::createPaymentIntent(std::int64_t amountMinor,
                                                const std::string& currency,
                                                const std::map<std::string, std::string>& metadata,
                                                const std::string& description,
                                                const std::string& receiptEmail)
{
    StripePaymentIntent intent;
    lastError_.clear();

    if (config_.secretKey.empty()) {
        intent.error = "Stripe: secretKey khaali hai";
        lastError_ = intent.error;
        return intent;
    }
    if (amountMinor <= 0) {
        intent.error = "Stripe: amount (minor units) > 0 hona chahiye";
        lastError_ = intent.error;
        return intent;
    }

    // form-encoded body
    std::string form = "amount=" + std::to_string(amountMinor);
    form += "&currency=" + Url::encodeForm(currency.empty() ? "inr" : currency);
    if (!description.empty()) form += "&description=" + Url::encodeForm(description);
    if (!receiptEmail.empty()) form += "&receipt_email=" + Url::encodeForm(receiptEmail);
    for (const auto& item : metadata) {
        form += "&metadata%5B" + Url::encodeForm(item.first) + "%5D=" + Url::encodeForm(item.second);
    }

    Http::Client client(config_.baseUrl);
    client.withToken(config_.secretKey)
        .timeout(config_.timeoutSeconds)
        .withHeader("Accept", "application/json");
    if (!config_.apiVersion.empty()) client.withHeader("Stripe-Version", config_.apiVersion);

    const Http::ClientResponse res =
        client.request("POST", "/v1/payment_intents", form, "application/x-www-form-urlencoded");
    intent.statusCode = res.status();

    if (!res.ok()) {
        intent.error = httpErrorText(res);
        lastError_ = intent.error;
        return intent;
    }

    Json parsed;
    if (!res.tryJson(parsed) || !parsed.isObject()) {
        intent.error = "Stripe: response JSON samajh nahi aaya";
        lastError_ = intent.error;
        return intent;
    }

    intent.id = jsonStr(parsed["id"]);
    intent.clientSecret = jsonStr(parsed["client_secret"]);
    intent.amount = jsonInt(parsed["amount"]);
    intent.currency = jsonStr(parsed["currency"]);
    intent.status = jsonStr(parsed["status"]);
    intent.raw = parsed;
    intent.ok = !intent.id.empty();
    if (!intent.ok) {
        intent.error = "Stripe: response me payment intent id nahi mila";
        lastError_ = intent.error;
    }
    return intent;
}

StripePaymentIntent Stripe::retrievePaymentIntent(const std::string& id)
{
    StripePaymentIntent intent;
    lastError_.clear();

    if (config_.secretKey.empty()) {
        intent.error = "Stripe: secretKey khaali hai";
        lastError_ = intent.error;
        return intent;
    }
    if (id.empty()) {
        intent.error = "Stripe: payment intent id khaali hai";
        lastError_ = intent.error;
        return intent;
    }

    Http::Client client(config_.baseUrl);
    client.withToken(config_.secretKey)
        .timeout(config_.timeoutSeconds)
        .withHeader("Accept", "application/json");
    if (!config_.apiVersion.empty()) client.withHeader("Stripe-Version", config_.apiVersion);

    const Http::ClientResponse res = client.get("/v1/payment_intents/" + id);
    intent.statusCode = res.status();

    if (!res.ok()) {
        intent.error = httpErrorText(res);
        lastError_ = intent.error;
        return intent;
    }

    Json parsed;
    if (!res.tryJson(parsed) || !parsed.isObject()) {
        intent.error = "Stripe: response JSON samajh nahi aaya";
        lastError_ = intent.error;
        return intent;
    }

    intent.id = jsonStr(parsed["id"]);
    intent.clientSecret = jsonStr(parsed["client_secret"]);
    intent.amount = jsonInt(parsed["amount"]);
    intent.currency = jsonStr(parsed["currency"]);
    intent.status = jsonStr(parsed["status"]);
    intent.raw = parsed;
    intent.ok = !intent.id.empty();
    if (!intent.ok) {
        intent.error = "Stripe: response me payment intent id nahi mila";
        lastError_ = intent.error;
    }
    return intent;
}

// ---- webhook ----

std::string Stripe::webhookSignature(const std::string& payload, const std::string& secret,
                                     std::int64_t timestamp)
{
    const std::string signedPayload = std::to_string(timestamp) + "." + payload;
    return Hmac::sha256Hex(secret, signedPayload);
}

bool Stripe::verifyWebhook(const std::string& payload, const std::string& signatureHeader,
                           std::int64_t now, int toleranceSeconds) const
{
    if (config_.webhookSecret.empty() || signatureHeader.empty()) return false;

    const SignatureHeader parsed = parseSignatureHeader(signatureHeader);
    if (!parsed.hasTimestamp || parsed.signatures.empty()) return false;

    // replay window: purana ya bahut aage ka timestamp reject
    const std::int64_t diff = now >= parsed.timestamp ? now - parsed.timestamp
                                                      : parsed.timestamp - now;
    if (toleranceSeconds > 0 && diff > static_cast<std::int64_t>(toleranceSeconds)) return false;

    const std::string expected = webhookSignature(payload, config_.webhookSecret, parsed.timestamp);
    for (const std::string& candidate : parsed.signatures) {
        if (Hmac::equals(expected, candidate)) return true;      // constant-time
    }
    return false;
}

} // namespace Payment
} // namespace nova
