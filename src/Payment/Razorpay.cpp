// ============================================================
//  nova::Payment::Razorpay — implementation
//  Orders API nova::Http::Client par, signatures nova::Hmac par
// ============================================================

#include <nova/Payment/Razorpay.hpp>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Http/Client.hpp>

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
            const std::string description = jsonStr(err["description"]);
            if (!description.empty()) return description;
            const std::string message = jsonStr(err["message"]);
            if (!message.empty()) return message;
        }
    }
    const std::string& body = res.body();
    if (!body.empty() && body.size() <= 200) return body;
    return "HTTP " + std::to_string(res.status());
}

} // namespace

Razorpay::Razorpay(const RazorpayConfig& config) : config_(config) {}

// ---- createOrder ----

RazorpayOrder Razorpay::createOrder(const RazorpayOrderRequest& request)
{
    RazorpayOrder order;
    lastError_.clear();

    if (config_.keyId.empty() || config_.keySecret.empty()) {
        order.error = "Razorpay: keyId/keySecret khaali hai";
        lastError_ = order.error;
        return order;
    }
    if (request.amount <= 0) {
        order.error = "Razorpay: amount paise me > 0 hona chahiye";
        lastError_ = order.error;
        return order;
    }

    Json body = Json::object();
    body["amount"] = static_cast<long long>(request.amount);
    body["currency"] = request.currency.empty() ? "INR" : request.currency;
    if (!request.receipt.empty()) body["receipt"] = request.receipt;
    if (!request.notes.empty()) {
        Json notes = Json::object();
        for (const auto& note : request.notes) notes[note.first] = note.second;
        body["notes"] = notes;
    }
    if (request.partialPayment > 0) {
        body["payment_capture"] = static_cast<long long>(request.partialPayment);
    }

    Http::Client client(config_.baseUrl);
    client.withBasicAuth(config_.keyId, config_.keySecret)
        .timeout(config_.timeoutSeconds)
        .withHeader("Accept", "application/json");

    const Http::ClientResponse res = client.post("/v1/orders", body);
    order.statusCode = res.status();

    if (!res.ok()) {
        order.error = httpErrorText(res);
        lastError_ = order.error;
        return order;
    }

    Json parsed;
    if (!res.tryJson(parsed) || !parsed.isObject()) {
        order.error = "Razorpay: response JSON samajh nahi aaya";
        lastError_ = order.error;
        return order;
    }

    order.id = jsonStr(parsed["id"]);
    order.receipt = jsonStr(parsed["receipt"]);
    order.amount = jsonInt(parsed["amount"]);
    order.currency = jsonStr(parsed["currency"]);
    order.status = jsonStr(parsed["status"]);
    order.raw = parsed;
    order.ok = !order.id.empty();
    if (!order.ok) {
        order.error = "Razorpay: response me order id nahi mila";
        lastError_ = order.error;
    }
    return order;
}

// ---- fetchPayment ----

RazorpayPayment Razorpay::fetchPayment(const std::string& paymentId)
{
    RazorpayPayment payment;
    lastError_.clear();

    if (config_.keyId.empty() || config_.keySecret.empty()) {
        payment.error = "Razorpay: keyId/keySecret khaali hai";
        lastError_ = payment.error;
        return payment;
    }
    if (paymentId.empty()) {
        payment.error = "Razorpay: paymentId khaali hai";
        lastError_ = payment.error;
        return payment;
    }

    Http::Client client(config_.baseUrl);
    client.withBasicAuth(config_.keyId, config_.keySecret)
        .timeout(config_.timeoutSeconds)
        .withHeader("Accept", "application/json");

    const Http::ClientResponse res = client.get("/v1/payments/" + paymentId);
    payment.statusCode = res.status();

    if (!res.ok()) {
        payment.error = httpErrorText(res);
        lastError_ = payment.error;
        return payment;
    }

    Json parsed;
    if (!res.tryJson(parsed) || !parsed.isObject()) {
        payment.error = "Razorpay: response JSON samajh nahi aaya";
        lastError_ = payment.error;
        return payment;
    }

    payment.id = jsonStr(parsed["id"]);
    payment.orderId = jsonStr(parsed["order_id"]);
    payment.amount = jsonInt(parsed["amount"]);
    payment.amountRefunded = jsonInt(parsed["amount_refunded"]);
    payment.currency = jsonStr(parsed["currency"]);
    payment.status = jsonStr(parsed["status"]);
    payment.method = jsonStr(parsed["method"]);
    payment.email = jsonStr(parsed["email"]);
    payment.contact = jsonStr(parsed["contact"]);
    payment.raw = parsed;
    payment.ok = !payment.id.empty();
    if (!payment.ok) {
        payment.error = "Razorpay: response me payment id nahi mila";
        lastError_ = payment.error;
    }
    return payment;
}

// ---- signatures ----

std::string Razorpay::paymentSignature(const std::string& orderId, const std::string& paymentId,
                                       const std::string& keySecret)
{
    return Hmac::sha256Hex(keySecret, orderId + "|" + paymentId);
}

bool Razorpay::verifyPaymentSignature(const std::string& orderId, const std::string& paymentId,
                                      const std::string& signature) const
{
    if (config_.keySecret.empty() || orderId.empty() || paymentId.empty() || signature.empty()) {
        return false;
    }
    const std::string expected = paymentSignature(orderId, paymentId, config_.keySecret);
    return Hmac::equals(expected, signature);      // constant-time
}

std::string Razorpay::webhookSignature(const std::string& body, const std::string& webhookSecret)
{
    return Hmac::sha256Hex(webhookSecret, body);
}

bool Razorpay::verifyWebhook(const std::string& body, const std::string& signature) const
{
    if (config_.webhookSecret.empty() || signature.empty()) return false;
    const std::string expected = webhookSignature(body, config_.webhookSecret);
    return Hmac::equals(expected, signature);
}

} // namespace Payment
} // namespace nova
