#pragma once

#include <cstdint>
#include <map>
#include <string>

#include <nova/Json/Json.hpp>
#include <nova/Payment/Payment.hpp>

namespace nova {
namespace Payment {

// ============================================================
//  nova::Payment::Stripe — PaymentIntents + webhook signature
//
//  Usage:
//      nova::Payment::StripeConfig cfg;
//      cfg.secretKey     = "sk_test_xxxx";    // .env: STRIPE_SECRET_KEY
//      cfg.webhookSecret = "whsec_xxxx";      // .env: STRIPE_WEBHOOK_SECRET
//      nova::Payment::Stripe stripe(cfg);
//
//      nova::Payment::StripePaymentIntent pi =
//          stripe.createPaymentIntent(50000, "inr", {{"order_id", "42"}}, "Order #42");
//      if (!pi.ok) { stripe.lastError(); }
//      // frontend ko pi.clientSecret do
//
//      // webhook route me:
//      if (!stripe.verifyWebhook(req.body(), req.header("Stripe-Signature"), now)) { /* 400 */ }
//
//  Webhook header: "t=1700000000,v1=<hex>,v1=<hex>"
//      signed payload = timestamp + "." + raw body
//      HMAC-SHA256(webhookSecret, signed payload) ka hex, kisi bhi v1 se match
//      Tolerance: |now - t| <= toleranceSeconds (default 300s) — replay rokta hai
// ============================================================

struct StripeConfig {
    std::string secretKey;                           // sk_test_... / sk_live_...
    std::string webhookSecret;                       // whsec_...
    std::string baseUrl = "https://api.stripe.com";
    std::string apiVersion;                          // khaali -> Stripe-Version header nahi bhejenge
    int timeoutSeconds = 15;
};

struct StripePaymentIntent {
    bool ok = false;
    std::string id;                                  // "pi_XXXXXXXX"
    std::string clientSecret;                        // frontend isi se confirm karta hai
    std::int64_t amount = 0;                         // minor units (paise/cents)
    std::string currency;
    std::string status;                              // "requires_payment_method" / "succeeded" ...
    int statusCode = 0;                              // HTTP status (0 = transport error)
    std::string error;
    Json raw;
};

class Stripe {
public:
    explicit Stripe(const StripeConfig& config);

    const StripeConfig& config() const { return config_; }
    const std::string& lastError() const { return lastError_; }

    // POST /v1/payment_intents (form-encoded, bearer secret key)
    StripePaymentIntent createPaymentIntent(std::int64_t amountMinor,
                                            const std::string& currency = "inr",
                                            const std::map<std::string, std::string>& metadata = {},
                                            const std::string& description = "",
                                            const std::string& receiptEmail = "");

    // GET /v1/payment_intents/<id>
    StripePaymentIntent retrievePaymentIntent(const std::string& id);

    // ---- webhook signature (offline) ----
    // timestamp + "." + payload ka HMAC-SHA256 (webhookSecret) hex
    static std::string webhookSignature(const std::string& payload, const std::string& secret,
                                        std::int64_t timestamp);
    // signatureHeader = "t=...,v1=...,v1=..."
    bool verifyWebhook(const std::string& payload, const std::string& signatureHeader,
                       std::int64_t now, int toleranceSeconds = 300) const;

private:
    StripeConfig config_;
    std::string lastError_;
};

} // namespace Payment
} // namespace nova
