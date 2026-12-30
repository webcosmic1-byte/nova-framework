// ============================================================
//  nova::Api — webhooks: sign / verify / deliver + retry (implementation)
// ============================================================

#include <nova/Api/Webhook.hpp>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Http/Client.hpp>

#include <chrono>
#include <thread>
#include <vector>

namespace nova {
namespace Api {

namespace {

long long nowUnix()
{
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

std::string trim(const std::string& text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) ++begin;
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) --end;
    return text.substr(begin, end - begin);
}

bool parseTimestamp(const std::string& text, long long& out)
{
    if (text.empty() || text.size() > 18) return false;
    long long value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
    }
    out = value;
    return true;
}

} // namespace

const char* webhookHeaderName()
{
    return "X-Nova-Signature";
}

std::string webhookSignature(const std::string& payload, const std::string& secret,
                             long long timestamp)
{
    return Hmac::sha256Hex(secret, std::to_string(timestamp) + "." + payload);
}

std::string signWebhook(const std::string& payload, const std::string& secret, long long timestamp)
{
    const long long ts = timestamp > 0 ? timestamp : nowUnix();
    return "t=" + std::to_string(ts) + ",v1=" + webhookSignature(payload, secret, ts);
}

bool verifyWebhook(const std::string& payload, const std::string& signatureHeader,
                   const std::string& secret, long long toleranceSeconds, long long now,
                   std::string* reason)
{
    auto fail = [reason](const std::string& why) {
        if (reason) *reason = why;
        return false;
    };
    if (reason) reason->clear();
    if (secret.empty()) return fail("empty secret");
    if (signatureHeader.empty()) return fail("missing signature header");

    bool haveTimestamp = false;
    long long timestamp = 0;
    std::vector<std::string> signatures;

    std::size_t start = 0;
    while (start <= signatureHeader.size()) {
        const std::size_t comma = signatureHeader.find(',', start);
        const std::string part = (comma == std::string::npos)
                                     ? signatureHeader.substr(start)
                                     : signatureHeader.substr(start, comma - start);
        const std::string item = trim(part);
        if (!item.empty()) {
            const std::size_t eq = item.find('=');
            if (eq != std::string::npos) {
                const std::string key = trim(item.substr(0, eq));
                const std::string value = trim(item.substr(eq + 1));
                if (key == "t") {
                    if (!parseTimestamp(value, timestamp)) return fail("invalid timestamp");
                    haveTimestamp = true;
                } else if (key == "v1" && !value.empty()) {
                    signatures.push_back(value);
                }
            }
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }

    if (!haveTimestamp) return fail("missing timestamp");
    if (signatures.empty()) return fail("missing v1 signature");

    const long long current = now > 0 ? now : nowUnix();
    long long diff = current - timestamp;
    if (diff < 0) diff = -diff;
    if (toleranceSeconds > 0 && diff > toleranceSeconds) return fail("timestamp outside tolerance");

    const std::string expected = webhookSignature(payload, secret, timestamp);
    for (const std::string& signature : signatures) {
        if (Hmac::equals(signature, expected)) return true;
    }
    return fail("signature mismatch");
}

WebhookDelivery deliverWebhookRaw(const std::string& url, const std::string& payloadText,
                                  const std::string& secret, int maxAttempts, int timeoutSeconds,
                                  int backoffMs)
{
    WebhookDelivery out;
    const int attempts = maxAttempts < 1 ? 1 : maxAttempts;

    for (int attempt = 1; attempt <= attempts; ++attempt) {
        out.attempts = attempt;

        Http::Client client(url);
        client.timeout(timeoutSeconds);
        client.withHeader(webhookHeaderName(), signWebhook(payloadText, secret));
        client.withHeader("Content-Type", "application/json");

        const Http::ClientResponse response =
            client.request("POST", "", payloadText, "application/json");

        out.status = response.status();
        out.body = response.body();
        out.error = response.error();

        if (out.status >= 200 && out.status < 300) {
            out.delivered = true;
            out.error.clear();
            return out;
        }
        if (out.status >= 400 && out.status < 500) {
            // permanent failure: dobara try karne ka fayda nahi
            out.error = "HTTP " + std::to_string(out.status);
            return out;
        }
        if (out.status > 0 && out.error.empty()) out.error = "HTTP " + std::to_string(out.status);
        if (out.status == 0 && out.error.empty()) out.error = "transport error";

        if (attempt < attempts && backoffMs > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs * attempt));
        }
    }

    out.delivered = false;
    return out;
}

WebhookDelivery deliverWebhook(const std::string& url, const Json& payload, const std::string& secret,
                               int maxAttempts, int timeoutSeconds, int backoffMs)
{
    return deliverWebhookRaw(url, payload.dump(), secret, maxAttempts, timeoutSeconds, backoffMs);
}

} // namespace Api
} // namespace nova
