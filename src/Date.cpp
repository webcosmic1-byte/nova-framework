#include <nova/Date.hpp>

#include <cstdio>
#include <cstring>
#include <limits>
#include <ostream>
#include <stdexcept>

namespace nova {
namespace {

// ---- civil date <-> days since 1970-01-01 (Howard Hinnant's algorithms) ----

std::int64_t daysFromCivil(int y, int m, int d)
{
    std::int64_t yy = static_cast<std::int64_t>(y) - ((m <= 2) ? 1 : 0);
    const std::int64_t era = (yy >= 0 ? yy : yy - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(yy - era * 400);                 // [0, 399]
    const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2u) / 5u
                         + static_cast<unsigned>(d) - 1u;                       // [0, 365]
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;              // [0, 146096]
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

void civilFromDays(std::int64_t z, int& y, int& m, int& d)
{
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);               // [0, 146096]
    const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;  // [0, 399]
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);            // [0, 365]
    const unsigned mp = (5u * doy + 2u) / 153u;                                 // [0, 11]
    d = static_cast<int>(doy - (153u * mp + 2u) / 5u + 1u);                     // [1, 31]
    m = static_cast<int>(mp + (mp < 10u ? 3u : static_cast<unsigned>(-9)));      // [1, 12]
    // int64 me calculate karo: extreme epoch par era*400 int me overflow ho jata tha
    std::int64_t year64 = static_cast<std::int64_t>(yoe) + era * 400;
    year64 += (m <= 2) ? 1 : 0;
    if (year64 > 2147483647LL) year64 = 2147483647LL;
    if (year64 < -2147483647LL) year64 = -2147483647LL;
    y = static_cast<int>(year64);
}

std::int64_t floorDiv(std::int64_t a, std::int64_t b)
{
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

std::int64_t floorMod(std::int64_t a, std::int64_t b)
{
    std::int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return r;
}

void splitSecs(std::int64_t secs, int& y, int& mo, int& d, int& h, int& mi, int& s)
{
    const std::int64_t days = floorDiv(secs, 86400);
    std::int64_t rem = secs % 86400;                      // safe remainder, no days*86400 overflow
    if (rem < 0) rem += 86400;                            // [0, 86399]
    civilFromDays(days, y, mo, d);
    h = static_cast<int>(rem / 3600);
    mi = static_cast<int>((rem % 3600) / 60);
    s = static_cast<int>(rem % 60);
}

// satAdd/satMul neeche define hain; joinSecs unhi se clamp karta hai
std::int64_t satAdd(std::int64_t a, std::int64_t b);
std::int64_t satMul(std::int64_t a, std::int64_t b);

std::int64_t joinSecs(int y, int mo, int d, int h, int mi, int s)
{
    // Pehle `days * 86400` seedha int64 me hota tha. int saal range
    // (-2147483647..2147483647) me to fit ho jata hai, par defensive
    // saturating arithmetic rakhi hai taaki koi bhi extreme input UB na kare.
    const std::int64_t days = daysFromCivil(y, mo, d);
    return satAdd(satAdd(satMul(days, 86400), h * 3600 + mi * 60 + s), 0);
}

// a + b with clamp: extreme epoch par int64 overflow UB se bachne ke liye
std::int64_t satAdd(std::int64_t a, std::int64_t b)
{
    if (b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) return std::numeric_limits<std::int64_t>::max();
    if (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b) return std::numeric_limits<std::int64_t>::min();
    return a + b;
}

std::int64_t satMul(std::int64_t a, std::int64_t b)
{
    if (a == 0 || b == 0) return 0;
    if (a > 0 && b > 0 && a > std::numeric_limits<std::int64_t>::max() / b) return std::numeric_limits<std::int64_t>::max();
    if (a < 0 && b < 0 && a < std::numeric_limits<std::int64_t>::max() / b) return std::numeric_limits<std::int64_t>::max();
    if (a > 0 && b < 0 && b < std::numeric_limits<std::int64_t>::min() / a) return std::numeric_limits<std::int64_t>::min();
    if (a < 0 && b > 0 && a < std::numeric_limits<std::int64_t>::min() / b) return std::numeric_limits<std::int64_t>::min();
    return a * b;
}

const char* const kMonthNames[12] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

const char* const kMonthShort[12] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

const char* const kWeekdayNames[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};

const char* const kWeekdayShort[7] = {
    "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
};

bool isDigitChar(char c) { return c >= '0' && c <= '9'; }

bool readNumber(const std::string& text, std::size_t& i, int digits, int& out)
{
    if (i + static_cast<std::size_t>(digits) > text.size()) return false;
    int value = 0;
    for (int k = 0; k < digits; ++k) {
        const char c = text[i + static_cast<std::size_t>(k)];
        if (!isDigitChar(c)) return false;
        value = value * 10 + (c - '0');
    }
    out = value;
    i += static_cast<std::size_t>(digits);
    return true;
}

} // namespace

// ============================================================
//  construction
// ============================================================

Date::Date() : secs_(0) {}

Date::Date(int year, int month, int day, int hour, int minute, int second)
{
    if (!isValid(year, month, day, hour, minute, second))
        throw std::invalid_argument("nova::Date: invalid date/time");
    secs_ = joinSecs(year, month, day, hour, minute, second);
}

Date Date::fromSecs(std::int64_t secs)
{
    Date d;
    d.secs_ = secs;
    return d;
}

Date Date::fromEpoch(std::int64_t seconds) { return fromSecs(seconds); }
Date Date::fromSeconds(std::int64_t seconds) { return fromSecs(seconds); }

Date Date::fromTimeT(std::time_t t)
{
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return Date(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
}

Date Date::now()
{
    return fromTimeT(std::time(nullptr));
}

Date Date::nowUtc()
{
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    return Date(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
}

Date Date::today()
{
    const Date n = now();
    return Date(n.year(), n.month(), n.day());
}

// ============================================================
//  components
// ============================================================

int Date::year() const
{
    int y, m, d, h, mi, s;
    splitSecs(secs_, y, m, d, h, mi, s);
    return y;
}

int Date::month() const
{
    int y, m, d, h, mi, s;
    splitSecs(secs_, y, m, d, h, mi, s);
    return m;
}

int Date::day() const
{
    int y, m, d, h, mi, s;
    splitSecs(secs_, y, m, d, h, mi, s);
    return d;
}

int Date::hour() const
{
    return static_cast<int>(floorMod(secs_, 86400) / 3600);
}

int Date::minute() const
{
    return static_cast<int>((floorMod(secs_, 3600)) / 60);
}

int Date::second() const
{
    return static_cast<int>(floorMod(secs_, 60));
}

int Date::weekday() const
{
    return weekdayOf(year(), month(), day());
}

int Date::dayOfYear() const
{
    const std::int64_t days = floorDiv(secs_, 86400);
    const std::int64_t jan1 = daysFromCivil(year(), 1, 1);
    return static_cast<int>(days - jan1) + 1;
}

int Date::weekOfYear() const
{
    // ISO-8601 week number: hafta Monday se shuru, week 1 wo jisme pehla
    // Thursday aata hai. Pehle (dayOfYear()-1)/7+1 tha, jo 1 Jan par counter
    // reset kar deta tha (2027-01-01 ko 1, jabki ISO me wo 2026-W53 hai).
    const int wd = weekday();                 // 0 = Sunday, 1 = Monday ... 6 = Saturday
    const int isoDow = (wd == 0) ? 7 : wd;    // 1 = Monday ... 7 = Sunday
    const std::int64_t days = floorDiv(secs_, 86400);
    const std::int64_t thursday = days + (4 - isoDow);   // is hafte ka Thursday

    int y = 1970, m = 1, d = 1;
    civilFromDays(thursday, y, m, d);
    const std::int64_t jan1 = daysFromCivil(y, 1, 1);
    return static_cast<int>((thursday - jan1) / 7) + 1;
}

int Date::quarter() const
{
    return (month() - 1) / 3 + 1;
}

bool Date::isLeapYear() const { return isLeapYear(year()); }
bool Date::isWeekend() const { const int w = weekday(); return w == 0 || w == 6; }
bool Date::isWeekday() const { return !isWeekend(); }

std::string Date::monthName() const { return kMonthNames[month() - 1]; }
std::string Date::weekdayName() const { return kWeekdayNames[weekday()]; }
std::string Date::monthShortName() const { return kMonthShort[month() - 1]; }
std::string Date::weekdayShortName() const { return kWeekdayShort[weekday()]; }

// ============================================================
//  conversion
// ============================================================

std::int64_t Date::toEpoch() const { return secs_; }

std::time_t Date::toTimeT() const
{
    std::tm tm{};
    tm.tm_year = year() - 1900;
    tm.tm_mon = month() - 1;
    tm.tm_mday = day();
    tm.tm_hour = hour();
    tm.tm_min = minute();
    tm.tm_sec = second();
    tm.tm_isdst = -1;
    return std::mktime(&tm);
}

std::string Date::toString() const
{
    return format("YYYY-MM-DD HH:mm:ss");
}

std::string Date::toDateString() const
{
    return format("YYYY-MM-DD");
}

std::string Date::toTimeString() const
{
    return format("HH:mm:ss");
}

std::string Date::toIsoString() const
{
    return format("YYYY-MM-DDTHH:mm:ss");
}

std::string Date::format(const std::string& pattern) const
{
    const int y = year(), mo = month(), d = day();
    const int h = hour(), mi = minute(), s = second();

    std::string out;
    out.reserve(pattern.size() + 16);

    std::size_t i = 0;
    while (i < pattern.size()) {
        auto match = [&](const char* token) {
            const std::size_t n = std::strlen(token);
            return pattern.compare(i, n, token) == 0 ? n : 0;
        };

        std::size_t n = 0;
        if ((n = match("YYYY")) > 0) {
            char buf[16];   // 8 byte me 7-digit year kat jata tha
            std::snprintf(buf, sizeof(buf), "%04d", y);
            out += buf;
        } else if ((n = match("MMMM")) > 0) {
            out += kMonthNames[mo - 1];
        } else if ((n = match("MMM")) > 0) {
            out += kMonthShort[mo - 1];
        } else if ((n = match("MM")) > 0) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%02d", mo);
            out += buf;
        } else if ((n = match("M")) > 0) {
            out += std::to_string(mo);
        } else if ((n = match("dddd")) > 0) {
            out += kWeekdayNames[weekday()];
        } else if ((n = match("ddd")) > 0) {
            out += kWeekdayShort[weekday()];
        } else if ((n = match("DD")) > 0) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%02d", d);
            out += buf;
        } else if ((n = match("D")) > 0) {
            out += std::to_string(d);
        } else if ((n = match("HH")) > 0) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%02d", h);
            out += buf;
        } else if ((n = match("H")) > 0) {
            out += std::to_string(h);
        } else if ((n = match("mm")) > 0) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%02d", mi);
            out += buf;
        } else if ((n = match("m")) > 0) {
            out += std::to_string(mi);
        } else if ((n = match("ss")) > 0) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%02d", s);
            out += buf;
        } else if ((n = match("s")) > 0) {
            out += std::to_string(s);
        } else if ((n = match("YY")) > 0) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%02d", ((y % 100) + 100) % 100);
            out += buf;
        } else {
            out += pattern[i];
            n = 1;
        }
        i += n;
    }
    return out;
}

// ============================================================
//  arithmetic
// ============================================================

Date Date::addSeconds(std::int64_t n) const { return fromSecs(satAdd(secs_, n)); }
Date Date::addMinutes(std::int64_t n) const { return fromSecs(satAdd(secs_, satMul(n, 60))); }
Date Date::addHours(std::int64_t n) const { return fromSecs(satAdd(secs_, satMul(n, 3600))); }
Date Date::addDays(std::int64_t n) const { return fromSecs(satAdd(secs_, satMul(n, 86400))); }
Date Date::addWeeks(std::int64_t n) const { return addDays(satMul(n, 7)); }

Date Date::addMonths(std::int64_t n) const
{
    int y, mo, d, h, mi, s;
    splitSecs(secs_, y, mo, d, h, mi, s);

    const std::int64_t base = static_cast<std::int64_t>(y) * 12 + (mo - 1);
    const std::int64_t total = satAdd(base, n);   // LLONG_MAX par overflow (UB) nahi
    // Huge n par floorDiv(total,12) int range se bahar -> cast implementation-defined
    // tha. Cast se pehle clamp karo.
    const std::int64_t year64 = floorDiv(total, 12);
    if (year64 > 2147483647LL) y = 2147483647;
    else if (year64 < -2147483647LL) y = -2147483647;
    else y = static_cast<int>(year64);
    mo = static_cast<int>(floorMod(total, 12)) + 1;

    const int last = daysInMonth(y, mo);
    if (d > last) d = last;

    return Date(y, mo, d, h, mi, s);
}

Date Date::addYears(std::int64_t n) const
{
    // n * 12 unchecked tha -> LLONG_MAX par signed overflow (UB).
    // Baaki Date arithmetic satMul/satAdd use karta hai.
    return addMonths(satMul(n, 12));
}

Date Date::startOfDay() const
{
    return Date(year(), month(), day(), 0, 0, 0);
}

Date Date::endOfDay() const
{
    return Date(year(), month(), day(), 23, 59, 59);
}

Date Date::startOfWeek() const
{
    // Monday is the first day of the week (ISO)
    const int w = weekday();                         // 0 = Sunday .. 6 = Saturday
    const int back = (w == 0) ? 6 : w - 1;           // days since Monday
    return startOfDay().addDays(-back);
}

Date Date::startOfMonth() const
{
    return Date(year(), month(), 1, 0, 0, 0);
}

Date Date::endOfMonth() const
{
    const int y = year(), mo = month();
    return Date(y, mo, daysInMonth(y, mo), 23, 59, 59);
}

Date Date::startOfYear() const
{
    return Date(year(), 1, 1, 0, 0, 0);
}

Date Date::endOfYear() const
{
    return Date(year(), 12, 31, 23, 59, 59);
}

// ============================================================
//  differences
// ============================================================

std::int64_t Date::diffSeconds(const Date& other) const { return secs_ - other.secs_; }
std::int64_t Date::diffMinutes(const Date& other) const { return diffSeconds(other) / 60; }
std::int64_t Date::diffHours(const Date& other) const { return diffSeconds(other) / 3600; }
double Date::diffDays(const Date& other) const
{
    return static_cast<double>(diffSeconds(other)) / 86400.0;
}

// ============================================================
//  static helpers
// ============================================================

bool Date::isLeapYear(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int Date::daysInMonth(int year, int month)
{
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 0;
    if (month == 2 && isLeapYear(year)) return 29;
    return days[month - 1];
}

int Date::daysInYear(int year)
{
    return isLeapYear(year) ? 366 : 365;
}

int Date::weekdayOf(int year, int month, int day)
{
    const std::int64_t days = daysFromCivil(year, month, day);
    return static_cast<int>(floorMod(days + 4, 7));   // 1970-01-01 was a Thursday
}

bool Date::isValid(int year, int month, int day, int hour, int minute, int second)
{
    // NOTE: saal par 0000..9999 ka bound JAAN-BOOJH kar nahi lagaya gaya —
    // AuditRegressionTest "Date: year > 9999" kehta hai ki Date(2147483647, 8, 1)
    // valid hai. Extreme saal ka asli khatra joinSecs ka overflow tha, wo ab
    // saturating arithmetic se handle hota hai (upar joinSecs dekho).
    if (month < 1 || month > 12) return false;
    if (day < 1 || day > daysInMonth(year, month)) return false;
    if (hour < 0 || hour > 23) return false;
    if (minute < 0 || minute > 59) return false;
    if (second < 0 || second > 59) return false;
    return true;
}

// ============================================================
//  parsing
// ============================================================

Date Date::parse(const std::string& text)
{
    Date out;
    if (!tryParse(text, out)) throw std::invalid_argument("nova::Date::parse: bad date: " + text);
    return out;
}

bool Date::tryParse(const std::string& text, Date& out)
{
    // ISO 8601: YYYY-MM-DD  or  YYYY-MM-DD HH:MM  or  YYYY-MM-DDTHH:MM:SS
    std::size_t i = 0;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;

    if (!readNumber(text, i, 4, y)) return false;
    if (i >= text.size() || (text[i] != '-' && text[i] != '/')) return false;
    const char sep = text[i++];
    if (!readNumber(text, i, 2, mo)) return false;
    if (i >= text.size() || text[i] != sep) return false;
    ++i;
    if (!readNumber(text, i, 2, d)) return false;

    if (i < text.size()) {
        if (text[i] != ' ' && text[i] != 'T' && text[i] != 't') return false;
        ++i;
        if (!readNumber(text, i, 2, h)) return false;
        if (i >= text.size() || text[i] != ':') return false;
        ++i;
        if (!readNumber(text, i, 2, mi)) return false;
        if (i < text.size()) {
            if (text[i] != ':') return false;
            ++i;
            if (!readNumber(text, i, 2, s)) return false;
        }
    }

    // ISO 8601 allows a trailing "Z" (we keep the fields as they are)
    if (i < text.size() && (text[i] == 'Z' || text[i] == 'z')) ++i;

    if (i != text.size()) return false;
    if (!isValid(y, mo, d, h, mi, s)) return false;

    out = Date(y, mo, d, h, mi, s);
    return true;
}

bool Date::tryParse(const std::string& text, const std::string& format, Date& out)
{
    int y = 1970, mo = 1, d = 1, h = 0, mi = 0, s = 0;
    std::size_t ti = 0, fi = 0;

    while (fi < format.size()) {
        const std::size_t n = format.compare(fi, 4, "YYYY") == 0 ? 4
                            : format.compare(fi, 2, "YY") == 0 ? 2
                            : format.compare(fi, 2, "MM") == 0 ? 2
                            : format.compare(fi, 2, "DD") == 0 ? 2
                            : format.compare(fi, 2, "HH") == 0 ? 2
                            : format.compare(fi, 2, "mm") == 0 ? 2
                            : format.compare(fi, 2, "ss") == 0 ? 2
                            : 0;

        if (n == 0) {
            if (ti >= text.size() || text[ti] != format[fi]) return false;
            ++ti;
            ++fi;
            continue;
        }

        const std::string token = format.substr(fi, n);
        int value = 0;
        if (!readNumber(text, ti, static_cast<int>(n), value)) return false;

        if (token == "YYYY") y = value;
        else if (token == "YY") y = (value < 70) ? 2000 + value : 1900 + value;
        else if (token == "MM") mo = value;
        else if (token == "DD") d = value;
        else if (token == "HH") h = value;
        else if (token == "mm") mi = value;
        else if (token == "ss") s = value;
        fi += n;
    }

    if (ti != text.size()) return false;
    if (!isValid(y, mo, d, h, mi, s)) return false;

    out = Date(y, mo, d, h, mi, s);
    return true;
}

Date Date::parse(const std::string& text, const std::string& format)
{
    Date out;
    if (!tryParse(text, format, out)) throw std::invalid_argument("nova::Date::parse: bad date: " + text);
    return out;
}

std::ostream& operator<<(std::ostream& os, const Date& date)
{
    return os << date.toString();
}

} // namespace nova
