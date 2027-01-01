#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Money — paisa (int64 paise me), koi float nahi
//
//  Usage:
//      nova::Money m = nova::Money::fromRupees(123456, 78);   // 123456.78
//      m.toString();                    // "₹1,23,456.78"   (Indian grouping)
//      m.format("Rs. ");                // "Rs. 1,23,456.78"
//      m.formatPlain();                 // "1,23,456.78"    (symbol ke bina)
//      m.formatWestern();               // "123,456.78"     (international)
//      m.paise();                       // 12345678
//      m.rupees();                      // 123456
//      m.toWords();                     // "one lakh twenty-three thousand ... rupees and seventy-eight paise only"
//
//      nova::Money::parse("₹1,234.56"); // 123456 paise
//      nova::Money::parse("1,234.5");   // 123450 paise
//
//      (a + b) - c;  a * 3;  a / 4;  a.percent(18.0);
//
//      // GST: base + gst = total
//      auto b = nova::Money::gstBreakup(nova::Money::fromRupees(1180), 18.0);
//      b.base;  b.gst;  b.total;
//
//  Value hamesha paise me hi rehta hai — isliye 0.1 + 0.2 jaisa float
//  rounding ka koi jhanjhat nahi. Rate (jaise 18.0% GST) double me aata hai,
//  par result paise me round hokar hi store hota hai.
//
//  Rounding: "half away from zero" (1.5 -> 2, -1.5 -> -2).
//  Galat input par parse() std::invalid_argument throw karta hai;
//  tryParse() kabhi throw nahi karta.
// ============================================================
class Money {
private:
    std::int64_t paise_ = 0;

public:
    // GST ka teen hisse — base + gst = total hamesha exact (paise tak).
    // (poori definition class ke neeche hai — Money incomplete type ke saath
    //  member rakhna nahi chalta)
    struct GstBreakup;

    Money() = default;

    // ---- banane ke tarike ----
    static Money fromPaise(std::int64_t paise);
    // dono hisse ek hi sign ke hone chahiye: fromRupees(-123, 45) -> -123.45
    static Money fromRupees(std::int64_t rupees, std::int64_t paise = 0);
    static Money zero();

    // "₹1,234.56" / "Rs. 1234.50" / "INR 1,234" / "1,234.56" / "1234.5" / "-12.50"
    static Money parse(std::string_view text);                       // galat -> std::invalid_argument
    static bool tryParse(std::string_view text, Money& out);         // kabhi throw nahi

    // ---- components ----
    std::int64_t paise() const;      // kul paise (e.g. -123456)
    std::int64_t rupees() const;     // pure rupaye, zero ki taraf truncate
    int paisePart() const;           // 0..99 (absolute value ka)
    bool isZero() const;
    bool isNegative() const;
    Money abs() const;

    // ---- formatting ----
    static const std::string& defaultSymbol();          // "₹"
    std::string format(std::string_view symbol) const;  // "₹1,23,456.78"
    std::string toString() const;                       // format(defaultSymbol())
    std::string formatPlain() const;                    // "1,23,456.78"
    std::string formatWestern() const;                  // "123,456.78"
    std::string toWords() const;                        // INR words, cheque style

    // ---- arithmetic ----
    Money operator+(const Money& other) const;
    Money operator-(const Money& other) const;
    Money operator-() const;
    Money operator*(std::int64_t factor) const;
    Money operator/(std::int64_t divisor) const;        // 0 -> std::invalid_argument
    Money& operator+=(const Money& other);
    Money& operator-=(const Money& other);

    Money& operator*=(std::int64_t factor);
    friend Money operator*(std::int64_t factor, const Money& money);

    bool operator==(const Money& other) const { return paise_ == other.paise_; }
    bool operator!=(const Money& other) const { return paise_ != other.paise_; }
    bool operator<(const Money& other) const { return paise_ < other.paise_; }
    bool operator<=(const Money& other) const { return paise_ <= other.paise_; }
    bool operator>(const Money& other) const { return paise_ > other.paise_; }
    bool operator>=(const Money& other) const { return paise_ >= other.paise_; }

    // ---- percentage / GST ----
    Money percent(double percent) const;                          // is amount ka x%
    static Money gstFromBase(const Money& base, double ratePercent);
    static Money totalWithGst(const Money& base, double ratePercent);
    static Money baseFromTotal(const Money& total, double ratePercent);
    static GstBreakup gstBreakup(const Money& total, double ratePercent);

    // ---- rounding ----
    Money roundTo(std::int64_t unitPaise) const;   // nearest multiple (half away from zero)
    Money roundToRupee() const;                    // nearest rupee
    Money floorToRupee() const;                    // niche wala rupee (-1.50 -> -2)
    Money ceilToRupee() const;                     // upar wala rupee (-1.50 -> -1)
};

// GST breakup ka poora struct
struct Money::GstBreakup {
    Money base;
    Money gst;
    Money total;
};

} // namespace nova
