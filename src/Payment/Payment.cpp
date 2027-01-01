// ============================================================
//  nova::Payment — amount helpers (paise / minor units, koi float nahi)
// ============================================================

#include <nova/Payment/Payment.hpp>

#include <cctype>
#include <cmath>
#include <string>

namespace nova {
namespace Payment {

namespace {

std::string upperCurrency(const std::string& currency)
{
    std::string out;
    out.reserve(currency.size());
    for (char c : currency) {
        out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return out;
}

std::int64_t power10(int exponent)
{
    std::int64_t value = 1;
    for (int i = 0; i < exponent; ++i) value *= 10;
    return value;
}

} // namespace

int currencyExponent(const std::string& currency)
{
    const std::string code = upperCurrency(currency);
    // jin currencies me decimal nahi hota
    if (code == "JPY" || code == "KRW" || code == "VND" || code == "CLP" || code == "ISK") return 0;
    return 2;
}

std::int64_t amountToMinor(const std::string& amount, const std::string& currency)
{
    const int exponent = currencyExponent(currency);

    // aage-peeche ki space hata do
    std::string text;
    for (char c : amount) {
        if (std::isspace(static_cast<unsigned char>(c)) != 0) continue;
        text += c;
    }
    if (text.empty()) throw PaymentError("Payment: amount khaali hai");

    bool negative = false;
    std::size_t pos = 0;
    if (text[0] == '+' || text[0] == '-') {
        negative = text[0] == '-';
        pos = 1;
    }
    // rupee/dollar ka nishaan bhi chalega: "₹199.50", "$19.99"
    while (pos < text.size() && (text[pos] == ',' || text[pos] == '_')) ++pos;

    std::string whole;
    std::string fraction;
    bool seenDot = false;
    for (; pos < text.size(); ++pos) {
        const char c = text[pos];
        if (c == '.' && !seenDot) {
            seenDot = true;
            continue;
        }
        // "1,000.00" jaisa thousands separator
        if (c == ',' && !seenDot) continue;
        // currency symbol (₹, $ ke multi-byte bytes) — pehle hi hata dete hain
        if (static_cast<unsigned char>(c) >= 0x80 && whole.empty() && fraction.empty()) continue;
        if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
            throw PaymentError("Payment: amount me galat character: '" + std::string(1, c) + "'");
        }
        if (seenDot) fraction += c;
        else whole += c;
    }
    if (whole.empty() && fraction.empty()) throw PaymentError("Payment: amount me koi digit nahi");

    // fraction ko exponent tak hi rakhte hain; usse aage wala round karna hoga
    // (0.005 jaisa) — round half up.
    if (exponent == 0) {
        // koi decimal nahi: 199.6 JPY -> 200
        std::int64_t value = whole.empty() ? 0 : std::stoll(whole);
        if (!fraction.empty() && fraction[0] >= '5') value += 1;
        return negative ? -value : value;
    }

    std::string digits = fraction;
    bool roundUp = false;
    if (digits.size() > static_cast<std::size_t>(exponent)) {
        roundUp = digits[static_cast<std::size_t>(exponent)] >= '5';
        digits = digits.substr(0, static_cast<std::size_t>(exponent));
    }
    while (digits.size() < static_cast<std::size_t>(exponent)) digits += '0';

    std::int64_t value = (whole.empty() ? 0 : std::stoll(whole)) * power10(exponent);
    if (!digits.empty()) value += std::stoll(digits);
    if (roundUp) value += 1;
    return negative ? -value : value;
}

std::int64_t amountToMinor(double amount, const std::string& currency)
{
    if (std::isnan(amount) || std::isinf(amount)) {
        throw PaymentError("Payment: amount NaN/inf hai");
    }
    const double scaled = amount * static_cast<double>(power10(currencyExponent(currency)));
    return static_cast<std::int64_t>(std::llround(scaled));
}

std::string formatMinor(std::int64_t minor, const std::string& currency)
{
    const int exponent = currencyExponent(currency);
    const bool negative = minor < 0;
    // std::int64_t ka min negate na ho jaye
    const std::int64_t abs = negative ? -minor : minor;

    if (exponent == 0) return (negative ? "-" : "") + std::to_string(abs);

    const std::int64_t unit = power10(exponent);
    const std::string whole = std::to_string(abs / unit);
    std::string fraction = std::to_string(abs % unit);
    while (fraction.size() < static_cast<std::size_t>(exponent)) fraction.insert(fraction.begin(), '0');
    return (negative ? "-" : "") + whole + "." + fraction;
}

} // namespace Payment
} // namespace nova
