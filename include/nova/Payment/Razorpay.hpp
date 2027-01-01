#pragma once

#include <cstdint>
#include <map>
#include <string>

#include <nova/Json/Json.hpp>
#include <nova/Payment/Payment.hpp>

namespace nova {
namespace Payment {

// ============================================================
//  nova::Payment::Razorpay — Razorpay Orders API + signature verify
//
//  Usage:
//      nova::Payment::RazorpayConfig cfg;
//      cfg.keyId     = "rzp_test_xxxx";     // .env: RAZORPAY_KEY_ID
//      cfg.keySecret = "xxxxxxxx";          // .env: RAZORPAY_KEY_SECRET
//      cfg.webhookSecret = "whsec_xxxx";    // .env: RAZORPAY_WEBHOOK_SECRET
//      nova::Payment::Razorpay rzp(cfg);
//
//      nova::Payment::RazorpayOrderRequest req;
//      req.amount = 50000;                  // 500.00 INR = 50000 paise
//      req.currency = "INR";
//      req.receipt = "rcpt_42";
//      nova::Payment::RazorpayOrder order = rzp.createOrder(req);
//      if (!order.ok) { rzp.lastError(); }
//
//      // checkout ke baad (frontend se aaye 3 values):
//      if (!rzp.verifyPaymentSignature(orderId, paymentId, signature)) { /* reject */ }
//
//      // webhook route me:
//      if (!rzp.verifyWebhook(req.body(), req.header("X-Razorpay-Signature"))) { /* 400 */ }
//
//  Signatures:
//      checkout -> HMAC-SHA256(key_secret, order_id + "|" + payment_id) ka hex
//      webhook  -> HMAC-SHA256(webhook_secret, raw body) ka hex
//  Dono constant-time compare hote hain.
// ============================================================

struct RazorpayConfig {
    std::string keyId;
    std::string keySecret;
    std::string webhookSecret;                       // webhook verify ke liye
    std::string baseUrl = "https://api.razorpay.com";
    int timeoutSeconds = 15;
};

struct RazorpayOrderRequest {
    std::int64_t amount = 0;                         // paise me (INR 500 -> 50000)
    std::string currency = "INR";
    std::string receipt;                             // aapka internal reference (max 40 char)
    std::map<std::string, std::string> notes;
    std::int64_t partialPayment = 0;                 // 0/1 (Razorpay: payment_capture)
};

struct RazorpayOrder {
    bool ok = false;
    std::string id;                                  // "order_XXXXXXXX"
    std::string receipt;
    std::int64_t amount = 0;                         // paise
    std::string currency;
    std::string status;                              // "created" / "attempted" / "paid"
    int statusCode = 0;                              // HTTP status (0 = transport error)
    std::string error;
    Json raw;
};

struct RazorpayPayment {
    bool ok = false;
    std::string id;                                  // "pay_XXXXXXXX"
    std::string orderId;
    std::int64_t amount = 0;                         // paise
    std::int64_t amountRefunded = 0;
    std::string currency;
    std::string status;                              // "captured" / "authorized" / "failed"
    std::string method;                              // "upi" / "card" / "netbanking" ...
    std::string email;
    std::string contact;
    int statusCode = 0;
    std::string error;
    Json raw;
};

class Razorpay {
public:
    explicit Razorpay(const RazorpayConfig& config);

    const RazorpayConfig& config() const { return config_; }
    const std::string& lastError() const { return lastError_; }

    // POST /v1/orders  (basic auth: keyId:keySecret)
    RazorpayOrder createOrder(const RazorpayOrderRequest& request);

    // GET /v1/payments/<paymentId>
    RazorpayPayment fetchPayment(const std::string& paymentId);

    // ---- signatures (offline, koi network nahi) ----
    // order_id|payment_id ka HMAC-SHA256 (key_secret) hex
    static std::string paymentSignature(const std::string& orderId, const std::string& paymentId,
                                        const std::string& keySecret);
    bool verifyPaymentSignature(const std::string& orderId, const std::string& paymentId,
                                const std::string& signature) const;

    // webhook: X-Razorpay-Signature = HMAC-SHA256(raw body, webhook_secret) hex
    static std::string webhookSignature(const std::string& body, const std::string& webhookSecret);
    bool verifyWebhook(const std::string& body, const std::string& signature) const;

private:
    RazorpayConfig config_;
    std::string lastError_;
};

} // namespace Payment
} // namespace nova
