#pragma once

#include <string>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Api {

// ============================================================
//  nova::Api — webhooks (sign / verify / deliver + retry)
//
//  Header: X-Nova-Signature: t=1712345678,v1=<hex>
//  hex = HMAC-SHA256(secret, "<timestamp>.<payload>")
//
//  Usage:
//      // bhejte waqt
//      std::string sig = nova::Api::signWebhook(payloadJson.dump(), secret);
//      client.withHeader("X-Nova-Signature", sig).post("/hook", payloadJson);
//
//      // aate waqt (middleware / handler me)
//      std::string reason;
//      if (!nova::Api::verifyWebhook(req.body(), req.header("X-Nova-Signature"),
//                                    secret, 300, 0, &reason)) {
//          res = nova::Api::error("Invalid signature: " + reason, 401);
//          return;
//      }
//
//      // retry ke saath delivery (5xx / connection error par dobara)
//      nova::Api::WebhookDelivery d = nova::Api::deliverWebhook(url, payload, secret, 3, 5, 100);
//      if (!d.delivered) log(d.error);
// ============================================================

// "t=<unix>,v1=<hex>". timestamp = 0 -> abhi ka time.
std::string signWebhook(const std::string& payload, const std::string& secret,
                        long long timestamp = 0);
// sirf signature hex (timestamp ke bina) — khud ka header banana ho to
std::string webhookSignature(const std::string& payload, const std::string& secret,
                             long long timestamp);

// timestamp tolerance (seconds) + constant-time compare
bool verifyWebhook(const std::string& payload, const std::string& signatureHeader,
                   const std::string& secret, long long toleranceSeconds = 300,
                   long long now = 0, std::string* reason = nullptr);

// header ka naam
const char* webhookHeaderName();

struct WebhookDelivery {
    bool delivered = false;      // 2xx mila
    int attempts = 0;            // kitni baar try kiya
    int status = 0;              // aakhri HTTP status (0 = transport error)
    std::string error;           // aakhri error text (khali = koi nahi)
    std::string body;            // aakhri response body
};

// POST + retry: connection error ya 5xx par maxAttempts tak dobara (backoffMs * attempt).
// 4xx par retry nahi (permanent failure). Har attempt par fresh signature (naya timestamp).
WebhookDelivery deliverWebhook(const std::string& url, const Json& payload,
                               const std::string& secret, int maxAttempts = 3,
                               int timeoutSeconds = 5, int backoffMs = 100);

// same, pehle se bane payload text par (signed bytes == bheje gaye bytes)
WebhookDelivery deliverWebhookRaw(const std::string& url, const std::string& payloadText,
                                  const std::string& secret, int maxAttempts = 3,
                                  int timeoutSeconds = 5, int backoffMs = 100);

} // namespace Api
} // namespace nova
