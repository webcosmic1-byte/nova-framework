#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Payment {

// ============================================================
//  nova::Payment — payment gateway ke common hisse
//
//  Paisa hamesha "minor units" me chalta hai (int64), float kabhi nahi:
//      INR -> paise   (100 paise = 1 rupee)
//      USD -> cents   (100 cents = 1 dollar)
//      JPY -> yen     (0 decimal)
//
//  Usage:
//      nova::Payment::amountToMinor("199.50");        // 19950 (string se, bina float)
//      nova::Payment::amountToMinor(199.50, "INR");   // 19950 (double se, round-off ke saath)
//      nova::Payment::formatMinor(19950);             // "199.50"
//
//  Gateway wrappers:
//      nova::Payment::Razorpay  -> include/nova/Payment/Razorpay.hpp
//      nova::Payment::Stripe    -> include/nova/Payment/Stripe.hpp
//
//  (Poora module ek saath: #include <nova/Payment.hpp>)
// ============================================================

// gateway / signature / amount ki galti
class PaymentError : public std::runtime_error {
public:
    explicit PaymentError(const std::string& what) : std::runtime_error(what) {}
};

// currency me kitne decimal hote hain (INR = 2, JPY = 0)
int currencyExponent(const std::string& currency);

// "199.50" -> 19950. Galat text -> PaymentError. Float use nahi hota.
std::int64_t amountToMinor(const std::string& amount, const std::string& currency = "INR");

// 199.50 -> 19950 (round-half-up; sirf display/helper ke liye)
std::int64_t amountToMinor(double amount, const std::string& currency = "INR");

// 19950 -> "199.50" (JPY: "199")
std::string formatMinor(std::int64_t minor, const std::string& currency = "INR");

} // namespace Payment
} // namespace nova
