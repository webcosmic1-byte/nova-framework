#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::Cron — 5-field cron expression parser + matcher,
//               aur business-day helpers
//
//  Usage:
//      nova::Cron c = nova::Cron::parse("*/15 9-18 * * 1-5");
//      c.matches(1767254400);            // us second par chalna chahiye?
//      c.next(1767254400);               // agla match (epoch seconds, UTC)
//
//      nova::Cron::parse("@daily");      // 0 0 * * *
//      nova::Cron::tryParse(text, out);  // galat -> false, kabhi throw nahi
//
//      // business days (UTC, Mon-Fri; optional holiday list)
//      nova::Cron::isBusinessDay(1767254400);
//      nova::Cron::addBusinessDays(1767254400, 5);
//      nova::Cron::businessDaysBetween(a, b);
//
//  Fields: minute(0-59) hour(0-23) day-of-month(1-31) month(1-12) weekday(0-6, 0=Sunday, 7=Sunday bhi)
//  Support: "*", "a", "a,b", "a-b", "*/n", "a-b/n", "a/n", month names
//           (jan..dec), weekday names (sun..sat), aur @daily/@hourly/@weekly/
//           @monthly/@yearly/@annually/@midnight macros.
//
//  Time hamesha UTC maana jaata hai — machine ke local timezone par depend
//  nahi karta (isliye tests deterministic rehte hain).
//
//  Day-of-month aur weekday dono restrict hain to cron ki standard rule:
//  DONO me se koi EK match ho to din match maana jaata hai.
//
//  Galat expression par parse() std::invalid_argument throw karta hai.
// ============================================================
class Cron {
private:
    std::string expression_;
    std::vector<bool> minutes_;   // 60
    std::vector<bool> hours_;     // 24
    std::vector<bool> days_;      // 32 (1..31)
    std::vector<bool> months_;    // 13 (1..12)
    std::vector<bool> weekdays_;  // 7  (0=Sunday)
    bool domRestricted_ = false;
    bool dowRestricted_ = false;

public:
    Cron() = default;

    // ---- parsing ----
    static Cron parse(std::string_view expression);            // galat -> std::invalid_argument
    static bool tryParse(std::string_view expression, Cron& out);

    // ---- matching ----
    bool matches(std::int64_t epochSeconds) const;
    // sabse chhota match jo afterEpoch se STRICTLY bada ho; -1 = 5 saal me koi nahi
    std::int64_t next(std::int64_t afterEpoch) const;
    // next() ka same kaam, par "kabhi nahi chalega" par bhi -1
    bool isValid() const { return !expression_.empty(); }
    const std::string& expression() const { return expression_; }

    // ---- UTC civil time helpers (platform-independent) ----
    static int weekdayOf(std::int64_t epochSeconds);            // 0 = Sunday
    static std::int64_t dayStart(std::int64_t epochSeconds);    // us din ka 00:00:00 UTC

    // ---- business days (Mon-Fri, UTC) ----
    static bool isBusinessDay(std::int64_t epochSeconds);
    static bool isBusinessDay(std::int64_t epochSeconds, const std::vector<std::int64_t>& holidays);
    static std::int64_t addBusinessDays(std::int64_t epochSeconds, int days);
    static std::int64_t addBusinessDays(std::int64_t epochSeconds, int days,
                                        const std::vector<std::int64_t>& holidays);
    static std::int64_t nextBusinessDay(std::int64_t epochSeconds);
    // from ke baad ka, to tak ka (dono included nahi — (from, to]) ginti; to < from -> negative
    static int businessDaysBetween(std::int64_t fromEpoch, std::int64_t toEpoch);
};

} // namespace nova
