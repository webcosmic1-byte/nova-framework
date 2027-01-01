#pragma once

// ============================================================
//  <nova/Payment.hpp> — payment gateways ek include me
//
//      #include <nova/Payment.hpp>
//
//      nova::Payment::RazorpayConfig cfg;
//      cfg.keyId = "rzp_test_xxx"; cfg.keySecret = "xxx";
//      nova::Payment::Razorpay rzp(cfg);
//
//      nova::Payment::RazorpayOrderRequest req;
//      req.amount = nova::Payment::amountToMinor("499.00");   // 49900 paise
//      nova::Payment::RazorpayOrder order = rzp.createOrder(req);
//
//  Amounts hamesha minor units (paise/cents, int64) me — float kabhi nahi.
//
//  Detail docs: docs/payment.md
// ============================================================

#include <nova/Payment/Payment.hpp>
#include <nova/Payment/Razorpay.hpp>
#include <nova/Payment/Stripe.hpp>
