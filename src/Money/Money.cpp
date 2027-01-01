// ============================================================
//  nova::Money — implementation (paise me hisaab, float nahi)
// ============================================================

#include <nova/Money/Money.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <stdexcept>

namespace nova {

namespace {

// ---- text helpers ----
std::string trimCopy(std::string_view text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

bool startsWithNoCase(const std::string& text, std::size_t pos, std::string_view prefix)
{
    if (pos + prefix.size() > text.size()) {
        return false;
    }
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(text[pos + i]);
        const unsigned char b = static_cast<unsigned char>(prefix[i]);
        if (std::tolower(a) != std::tolower(b)) {
            return false;
        }
    }
    return true;
}

// "1,23,456" — aakhri 3 digit, uske baad 2-2 ke group
std::string groupIndian(const std::string& digits)
{
    if (digits.size() <= 3) {
        return digits;
    }
    std::string out = digits.substr(digits.size() - 3);
    std::size_t i = digits.size() - 3;
    while (i > 0) {
        const std::size_t take = (i >= 2) ? 2u : 1u;
        out = digits.substr(i - take, take) + "," + out;
        i -= take;
    }
    return out;
}

// half away from zero — 1.5 -> 2, -1.5 -> -2
std::int64_t roundHalfAway(long double value)
{
    if (value >= 0) {
        return static_cast<std::int64_t>(value + 0.5L);
    }
    return -static_cast<std::int64_t>(-value + 0.5L);
}

// ---- words (Indian numbering) ----
const char* const kOnes[] = {"zero",    "one",     "two",     "three",   "four",
                             "five",    "six",     "seven",   "eight",   "nine",
                             "ten",     "eleven",  "twelve",  "thirteen", "fourteen",
                             "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
const char* const kTens[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};

std::string wordsBelow100(int n)
{
    if (n < 20) {
        return kOnes[n];
    }
    std::string out = kTens[n / 10];
    if (n % 10 != 0) {
        out += "-";
        out += kOnes[n % 10];
    }
    return out;
}

std::string wordsBelow1000(int n)
{
    std::string out;
    const int hundred = n / 100;
    const int rest = n % 100;
    if (hundred != 0) {
        out += kOnes[hundred];
        out += " hundred";
    }
    if (rest != 0) {
        if (!out.empty()) {
            out += " ";
        }
        out += wordsBelow100(rest);
    }
    return out;
}

// n > 0 — lakh/crore system. Crore se bade par crore ka hissa recursion se.
std::string indianWords(std::int64_t n)
{
    std::string out;
    auto append = [&out](const std::string& word) {
        if (!out.empty()) {
            out += " ";
        }
        out += word;
    };

    const std::int64_t crore = n / 10000000;
    std::int64_t rest = n % 10000000;
    if (crore != 0) {
        append(indianWords(crore) + " crore");
    }
    const std::int64_t lakh = rest / 100000;
    rest %= 100000;
    if (lakh != 0) {
        append(wordsBelow100(static_cast<int>(lakh)) + " lakh");
    }
    const std::int64_t thousand = rest / 1000;
    rest %= 1000;
    if (thousand != 0) {
        append(wordsBelow100(static_cast<int>(thousand)) + " thousand");
    }
    if (rest != 0) {
        append(wordsBelow1000(static_cast<int>(rest)));
    }
    return out;
}

// "1234.56" ka number part -> paise. false = galat input.
bool parseNumberPart(const std::string& text, std::size_t pos, std::int64_t& paiseOut)
{
    std::string digits;
    std::size_t i = pos;
    for (; i < text.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        if (ch == ',') {
            continue;
        }
        if (ch >= '0' && ch <= '9') {
            digits.push_back(static_cast<char>(ch));
            continue;
        }
        break;
    }
    if (digits.empty()) {
        return false;
    }

    std::string frac;
    if (i < text.size() && text[i] == '.') {
        ++i;
        for (; i < text.size(); ++i) {
            const unsigned char ch = static_cast<unsigned char>(text[i]);
            if (ch >= '0' && ch <= '9') {
                frac.push_back(static_cast<char>(ch));
            } else {
                break;
            }
        }
        if (frac.empty()) {
            return false;   // "12." ke baad kuch nahi
        }
    }

    // baaki sirf spaces ho sakte hain
    for (; i < text.size(); ++i) {
        if (std::isspace(static_cast<unsigned char>(text[i])) == 0) {
            return false;
        }
    }

    if (digits.size() > 15) {
        return false;   // itna bada amount int64 paise me fit nahi hota
    }

    std::int64_t rupees = 0;
    for (const char ch : digits) {
        rupees = rupees * 10 + (ch - '0');
    }

    std::int64_t fraction = 0;
    if (!frac.empty()) {
        const int d1 = frac[0] - '0';
        const int d2 = frac.size() > 1 ? frac[1] - '0' : 0;
        fraction = d1 * 10 + d2;
        if (frac.size() > 2 && frac[2] >= '5') {
            ++fraction;   // teesra digit >= 5 -> round up
        }
    }

    paiseOut = rupees * 100 + fraction;
    return true;
}

} // namespace

// ---- banane ke tarike ----

Money Money::fromPaise(std::int64_t paise)
{
    Money money;
    money.paise_ = paise;
    return money;
}

Money Money::fromRupees(std::int64_t rupees, std::int64_t paise)
{
    // dono hisse ek hi sign ke maane jaate hain: fromRupees(-123, 45) -> -123.45
    std::int64_t total = (rupees < 0 ? -rupees : rupees) * 100 + (paise < 0 ? -paise : paise);
    if (rupees < 0 || paise < 0) {
        total = -total;
    }
    return fromPaise(total);
}

Money Money::zero()
{
    return Money();
}

Money Money::parse(std::string_view text)
{
    Money out;
    if (!tryParse(text, out)) {
        throw std::invalid_argument("nova::Money: galat amount '" + std::string(text) + "'");
    }
    return out;
}

bool Money::tryParse(std::string_view text, Money& out)
{
    const std::string s = trimCopy(text);
    if (s.empty()) {
        return false;
    }

    std::size_t pos = 0;
    int sign = 1;
    // aage se spaces / sign / currency symbol hata do (koi bhi order me)
    for (;;) {
        while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos])) != 0) {
            ++pos;
        }
        if (pos < s.size() && (s[pos] == '-' || s[pos] == '+')) {
            if (s[pos] == '-') {
                sign = -sign;
            }
            ++pos;
            continue;
        }
        if (startsWithNoCase(s, pos, "\xE2\x82\xB9")) {   // ₹ (UTF-8)
            pos += 3;
            continue;
        }
        if (startsWithNoCase(s, pos, "rs.")) {
            pos += 3;
            continue;
        }
        if (startsWithNoCase(s, pos, "rs")) {
            pos += 2;
            continue;
        }
        if (startsWithNoCase(s, pos, "inr")) {
            pos += 3;
            continue;
        }
        if (pos < s.size() && s[pos] == '$') {
            ++pos;
            continue;
        }
        break;
    }

    std::int64_t paise = 0;
    if (!parseNumberPart(s, pos, paise)) {
        return false;
    }
    out.paise_ = sign < 0 ? -paise : paise;
    return true;
}

// ---- components ----

std::int64_t Money::paise() const
{
    return paise_;
}

std::int64_t Money::rupees() const
{
    return paise_ / 100;
}

int Money::paisePart() const
{
    const std::int64_t a = paise_ < 0 ? -paise_ : paise_;
    return static_cast<int>(a % 100);
}

bool Money::isZero() const
{
    return paise_ == 0;
}

bool Money::isNegative() const
{
    return paise_ < 0;
}

Money Money::abs() const
{
    return fromPaise(paise_ < 0 ? -paise_ : paise_);
}

// ---- formatting ----

const std::string& Money::defaultSymbol()
{
    static const std::string symbol = "\xE2\x82\xB9";   // ₹
    return symbol;
}

std::string Money::format(std::string_view symbol) const
{
    const bool negative = paise_ < 0;
    const std::int64_t a = negative ? -paise_ : paise_;
    const std::string rupeesText = std::to_string(a / 100);
    char fraction[4];
    std::snprintf(fraction, sizeof fraction, "%02d", static_cast<int>(a % 100));

    std::string out;
    if (negative) {
        out += "-";
    }
    out += std::string(symbol);
    out += groupIndian(rupeesText);
    out += ".";
    out += fraction;
    return out;
}

std::string Money::toString() const
{
    return format(defaultSymbol());
}

std::string Money::formatPlain() const
{
    const bool negative = paise_ < 0;
    const std::int64_t a = negative ? -paise_ : paise_;
    char fraction[4];
    std::snprintf(fraction, sizeof fraction, "%02d", static_cast<int>(a % 100));
    std::string out = (negative ? "-" : "") + groupIndian(std::to_string(a / 100)) + "." + fraction;
    return out;
}

std::string Money::formatWestern() const
{
    const bool negative = paise_ < 0;
    const std::int64_t a = negative ? -paise_ : paise_;
    std::string digits = std::to_string(a / 100);
    std::string grouped;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) {
            grouped += ",";
        }
        grouped += digits[i];
    }
    char fraction[4];
    std::snprintf(fraction, sizeof fraction, "%02d", static_cast<int>(a % 100));
    return (negative ? "-" : "") + grouped + "." + fraction;
}

std::string Money::toWords() const
{
    if (paise_ == 0) {
        return "zero rupees only";
    }

    const bool negative = paise_ < 0;
    const std::int64_t a = negative ? -paise_ : paise_;
    const std::int64_t rupeesValue = a / 100;
    const int paiseValue = static_cast<int>(a % 100);

    std::string out;
    if (negative) {
        out += "minus ";
    }
    if (rupeesValue > 0) {
        out += indianWords(rupeesValue);
        out += (rupeesValue == 1) ? " rupee" : " rupees";
    }
    if (paiseValue > 0) {
        if (!out.empty()) {
            out += " and ";
        }
        out += wordsBelow100(paiseValue);
        out += " paise";
    }
    out += " only";
    return out;
}

// ---- arithmetic ----

Money Money::operator+(const Money& other) const
{
    return fromPaise(paise_ + other.paise_);
}

Money Money::operator-(const Money& other) const
{
    return fromPaise(paise_ - other.paise_);
}

Money Money::operator-() const
{
    return fromPaise(-paise_);
}

Money Money::operator*(std::int64_t factor) const
{
    return fromPaise(paise_ * factor);
}

Money Money::operator/(std::int64_t divisor) const
{
    if (divisor == 0) {
        throw std::invalid_argument("nova::Money: zero se divide nahi hota");
    }
    // paise me hi divide (pure integer), half away from zero round
    const bool negative = (paise_ < 0) != (divisor < 0);
    const std::int64_t a = paise_ < 0 ? -paise_ : paise_;
    const std::int64_t d = divisor < 0 ? -divisor : divisor;
    std::int64_t quotient = a / d;
    if ((a % d) * 2 >= d) {
        ++quotient;
    }
    return fromPaise(negative ? -quotient : quotient);
}

Money& Money::operator+=(const Money& other)
{
    paise_ += other.paise_;
    return *this;
}

Money& Money::operator-=(const Money& other)
{
    paise_ -= other.paise_;
    return *this;
}

Money& Money::operator*=(std::int64_t factor)
{
    paise_ *= factor;
    return *this;
}

Money operator*(std::int64_t factor, const Money& money)
{
    return money * factor;
}

// ---- percentage / GST ----

Money Money::percent(double percent) const
{
    const long double value = static_cast<long double>(paise_) * static_cast<long double>(percent) / 100.0L;
    return fromPaise(roundHalfAway(value));
}

Money Money::gstFromBase(const Money& base, double ratePercent)
{
    return base.percent(ratePercent);
}

Money Money::totalWithGst(const Money& base, double ratePercent)
{
    return base + gstFromBase(base, ratePercent);
}

Money Money::baseFromTotal(const Money& total, double ratePercent)
{
    if (ratePercent <= -100.0) {
        throw std::invalid_argument("nova::Money: GST rate -100% se kam nahi ho sakta");
    }
    const long double value = static_cast<long double>(total.paise()) * 100.0L /
                              (100.0L + static_cast<long double>(ratePercent));
    return fromPaise(roundHalfAway(value));
}

Money::GstBreakup Money::gstBreakup(const Money& total, double ratePercent)
{
    GstBreakup breakup;
    breakup.total = total;
    breakup.base = baseFromTotal(total, ratePercent);
    breakup.gst = total - breakup.base;   // base + gst == total, paise tak exact
    return breakup;
}

// ---- rounding ----

Money Money::roundTo(std::int64_t unitPaise) const
{
    if (unitPaise <= 0) {
        throw std::invalid_argument("nova::Money: roundTo ka unit 0 se bada chahiye");
    }
    const bool negative = paise_ < 0;
    const std::int64_t a = negative ? -paise_ : paise_;
    std::int64_t units = a / unitPaise;
    const std::int64_t remainder = a % unitPaise;
    if (remainder * 2 >= unitPaise) {
        ++units;
    }
    const std::int64_t result = units * unitPaise;
    return fromPaise(negative ? -result : result);
}

Money Money::roundToRupee() const
{
    return roundTo(100);
}

Money Money::floorToRupee() const
{
    std::int64_t units = paise_ / 100;
    if (paise_ < 0 && paise_ % 100 != 0) {
        --units;
    }
    return fromPaise(units * 100);
}

Money Money::ceilToRupee() const
{
    std::int64_t units = paise_ / 100;
    if (paise_ > 0 && paise_ % 100 != 0) {
        ++units;
    }
    return fromPaise(units * 100);
}

} // namespace nova
