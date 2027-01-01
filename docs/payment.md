# Payment — Razorpay + Stripe (Section K)

Do gateway wrappers, dono `nova::Http::Client` ke upar, aur signature
verification jo **offline** chalta hai (koi network nahi).

**Paisa hamesha minor units me** — `int64`, kabhi float nahi:
INR -> paise (`500.00` = `50000`), USD -> cents, JPY -> yen (0 decimal).

```cpp
#include <nova/Payment.hpp>

std::int64_t paise = nova::Payment::amountToMinor("499.00");   // 49900
nova::Payment::formatMinor(49900);                             // "499.00"
```

## Amount helpers

| Function | Kaam |
|---|---|
| `amountToMinor("199.50", currency = "INR")` | string se paise (`"1,000.00"`, `"₹199.50"`, `"-50.25"` bhi chalte hain). Galat text -> `PaymentError` |
| `amountToMinor(double, currency)` | double se, `llround` ke saath (sirf helper) |
| `formatMinor(minor, currency)` | `19950` -> `"199.50"` |
| `currencyExponent(currency)` | `2` (INR/USD) ya `0` (JPY/KRW/VND/CLP/ISK) |

Rounding half-up hai: `"199.505"` -> `19951`.

## Razorpay

```cpp
nova::Payment::RazorpayConfig cfg;
cfg.keyId         = "rzp_test_xxxx";     // .env: RAZORPAY_KEY_ID
cfg.keySecret     = "xxxxxxxx";          // .env: RAZORPAY_KEY_SECRET
cfg.webhookSecret = "whsec_xxxx";        // .env: RAZORPAY_WEBHOOK_SECRET
nova::Payment::Razorpay rzp(cfg);

nova::Payment::RazorpayOrderRequest req;
req.amount  = nova::Payment::amountToMinor("500.00");   // 50000 paise
req.currency = "INR";
req.receipt  = "rcpt_42";
req.notes["order_id"] = "42";

nova::Payment::RazorpayOrder order = rzp.createOrder(req);
if (!order.ok) { rzp.lastError(); }

nova::Payment::RazorpayPayment payment = rzp.fetchPayment("pay_XYZ789");

// checkout ke baad frontend se aaye 3 values:
rzp.verifyPaymentSignature(orderId, paymentId, signature);

// webhook route me:
rzp.verifyWebhook(req.body(), req.header("X-Razorpay-Signature"));
```

| Method | HTTP | Kaam |
|---|---|---|
| `createOrder(RazorpayOrderRequest)` | `POST /v1/orders` (basic auth `keyId:keySecret`) | order banao; `amount` paise me > 0 |
| `fetchPayment(id)` | `GET /v1/payments/<id>` | payment ka status/amount/method |
| `verifyPaymentSignature(orderId, paymentId, signature)` | — | `HMAC-SHA256(keySecret, order_id + "|" + payment_id)` hex se constant-time compare |
| `verifyWebhook(body, signature)` | — | `HMAC-SHA256(webhookSecret, raw body)` hex se compare (`X-Razorpay-Signature`) |
| `paymentSignature(...)` / `webhookSignature(...)` (static) | — | signature khud banane ke liye (tests/debug) |
| `lastError()` | — | aakhri fail ka reason |

`RazorpayOrder`: `ok, id, receipt, amount, currency, status, statusCode, error, raw`.
`RazorpayPayment`: `ok, id, orderId, amount, amountRefunded, currency, status, method, email, contact, statusCode, error, raw`.

`RazorpayOrderRequest`: `amount`, `currency` (`"INR"`), `receipt`, `notes` (map), `partialPayment` (`payment_capture`).

## Stripe

```cpp
nova::Payment::StripeConfig cfg;
cfg.secretKey     = "sk_test_xxxx";      // .env: STRIPE_SECRET_KEY
cfg.webhookSecret = "whsec_xxxx";        // .env: STRIPE_WEBHOOK_SECRET
nova::Payment::Stripe stripe(cfg);

nova::Payment::StripePaymentIntent pi =
    stripe.createPaymentIntent(50000, "inr", {{"order_id", "42"}}, "Order #42",
                               "ravi@example.com");
if (!pi.ok) { stripe.lastError(); }
// frontend ko pi.clientSecret do

// webhook route me (Stripe-Signature header):
stripe.verifyWebhook(req.body(), req.header("Stripe-Signature"), now);   // tolerance 300s
```

| Method | HTTP | Kaam |
|---|---|---|
| `createPaymentIntent(amountMinor, currency = "inr", metadata = {}, description = "", receiptEmail = "")` | `POST /v1/payment_intents` (form-encoded, `Authorization: Bearer sk_...`) | PaymentIntent banao |
| `retrievePaymentIntent(id)` | `GET /v1/payment_intents/<id>` | status padho |
| `verifyWebhook(payload, signatureHeader, now, toleranceSeconds = 300)` | — | `t=...,v1=...` header parse; `HMAC-SHA256(webhookSecret, "t.payload")` hex, kisi bhi `v1` se constant-time compare; `|now - t| <= tolerance` warna reject |
| `webhookSignature(payload, secret, timestamp)` (static) | — | hex signature |
| `lastError()` | — | aakhri fail ka reason |

`StripePaymentIntent`: `ok, id, clientSecret, amount, currency, status, statusCode, error, raw`.

Webhook header me kai `v1` ho sakte hain (key rotation) — koi ek match hua to pass.
`toleranceSeconds = 0` se window check band ho jaata hai (tests ke liye).

## Kya configure karna padega

- Razorpay: `keyId`, `keySecret`, `webhookSecret` (Razorpay dashboard me webhook
  banate waqt jo secret set karte hain). `baseUrl` default `https://api.razorpay.com`.
- Stripe: `secretKey` (server-side only, `sk_...`), `webhookSecret` (`whsec_...`),
  optional `apiVersion` (`Stripe-Version` header), `baseUrl` default `https://api.stripe.com`.
- Sab keys `.env` me — code me hardcode na karo.
- Webhook route ka **raw body** verify karna zaroori hai (framework ka parsed JSON
  nahi) — signature usi bytes par banta hai.

## Dhyan rakhne wali baatein

- Signature verification network use nahi karti — tests known vectors (python se
  compute kiye hue HMAC) par chalte hain.
- Amount hamesha paise me bhejo: `499` bhejne ka matlab `₹4.99` hai, `₹499` nahi.
- `verifyPaymentSignature` ko apne order id se call karo (frontend ka diya hua
  order id maan kar mat chalo — apne DB se lo).
- Refund/customer/subscription jaise baaki endpoints abhi wrapper me nahi hain;
  `nova::Http::Client` se seedha call kar sakte ho.
