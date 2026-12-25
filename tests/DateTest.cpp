// ============================================================
//  nova::Date self-check
// ============================================================

#include <nova/Date.hpp>

#include <cstdio>
#include <string>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

template <typename Fn>
void checkThrows(const char* name, Fn fn)
{
    ++gNum;
    bool threw = false;
    try {
        fn();
    } catch (const std::exception&) {
        threw = true;
    }
    if (threw) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s threw\n", gNum, name);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s did not throw\n", gNum, name);
    }
}

} // namespace

int main()
{
    std::printf("nova::Date self-check\n");
    std::printf("=====================\n\n");

    // ---- construction / components ----
    {
        const Date d(2026, 12, 25, 10, 30, 45);
        checkInt("year", d.year(), 2026);
        checkInt("month", d.month(), 12);
        checkInt("day", d.day(), 25);
        checkInt("hour", d.hour(), 10);
        checkInt("minute", d.minute(), 30);
        checkInt("second", d.second(), 45);
        checkInt("weekday", d.weekday(), 5);        // 2026-12-25 is a Friday
        checkInt("dayOfYear", d.dayOfYear(), 359);
        checkInt("quarter", d.quarter(), 4);
        checkStr("monthName", d.monthName(), "December");
        checkStr("weekdayName", d.weekdayName(), "Friday");
        checkStr("monthShortName", d.monthShortName(), "Dec");
        checkStr("weekdayShortName", d.weekdayShortName(), "Fri");
        checkBool("isLeapYear 2026", d.isLeapYear(), false);
        checkBool("isWeekend Friday", d.isWeekend(), false);
        checkBool("isWeekday Friday", d.isWeekday(), true);
    }

    // ---- known dates ----
    checkInt("weekday 1970-01-01", Date(1970, 1, 1).weekday(), 4);   // Thursday
    checkInt("weekday 2000-01-01", Date(2000, 1, 1).weekday(), 6);   // Saturday
    checkInt("weekday 2024-02-29", Date(2024, 2, 29).weekday(), 4);  // Thursday
    checkBool("leap 2000", Date::isLeapYear(2000), true);
    checkBool("leap 1900", Date::isLeapYear(1900), false);
    checkBool("leap 2024", Date::isLeapYear(2024), true);
    checkInt("daysInMonth feb 2024", Date::daysInMonth(2024, 2), 29);
    checkInt("daysInMonth feb 2025", Date::daysInMonth(2025, 2), 28);
    checkInt("daysInMonth dec", Date::daysInMonth(2026, 12), 31);
    checkInt("daysInYear 2024", Date::daysInYear(2024), 366);
    checkInt("daysInYear 2025", Date::daysInYear(2025), 365);
    checkBool("isValid ok", Date::isValid(2024, 2, 29), true);
    checkBool("isValid bad day", Date::isValid(2025, 2, 29), false);
    checkBool("isValid bad month", Date::isValid(2025, 13, 1), false);
    checkThrows("ctor invalid", [] { Date d(2025, 2, 30); });

    // ---- epoch round-trip ----
    {
        const Date d(2026, 12, 25, 10, 30, 45);
        const Date back = Date::fromEpoch(d.toEpoch());
        checkBool("epoch roundtrip", back == d, true);
        checkInt("epoch 1970-01-01", Date(1970, 1, 1).toEpoch(), 0);
        checkInt("epoch 1970-01-02", Date(1970, 1, 2).toEpoch(), 86400);
        checkInt("epoch 1969-12-31", Date(1969, 12, 31).toEpoch(), -86400);
    }
    {
        // before 1970: components must still be right
        const Date d(1969, 12, 31, 23, 59, 59);
        checkInt("pre-1970 hour", d.hour(), 23);
        checkInt("pre-1970 minute", d.minute(), 59);
        checkInt("pre-1970 second", d.second(), 59);
        checkInt("pre-1970 day", d.day(), 31);
    }

    // ---- formatting ----
    {
        const Date d(2026, 12, 25, 10, 30, 45);
        checkStr("toString", d.toString(), "2026-12-25 10:30:45");
        checkStr("toDateString", d.toDateString(), "2026-12-25");
        checkStr("toTimeString", d.toTimeString(), "10:30:45");
        checkStr("toIsoString", d.toIsoString(), "2026-12-25T10:30:45");
        checkStr("format/custom", d.format("DD/MM/YYYY"), "25/12/2026");
        checkStr("format/month names", d.format("MMMM D, YYYY"), "December 25, 2026");
        checkStr("format/weekday", d.format("ddd dddd"), "Fri Friday");
        checkStr("format/short month", d.format("MMM"), "Dec");
        checkStr("format/H:m:s", d.format("H:m:s"), "10:30:45");
        checkStr("format/YY", d.format("YY"), "26");
        checkStr("format/literal", d.format("Year: YYYY"), "Year: 2026");
    }

    // ---- parsing ----
    {
        checkStr("parse date", Date::parse("2026-12-25").toDateString(), "2026-12-25");
        checkStr("parse date+time", Date::parse("2026-12-25 10:30:45").toString(), "2026-12-25 10:30:45");
        checkStr("parse T", Date::parse("2026-12-25T10:30:45").toString(), "2026-12-25 10:30:45");
        checkStr("parse HH:MM", Date::parse("2026-12-25 10:30").toString(), "2026-12-25 10:30:00");
        checkStr("parse slash", Date::parse("2026/12/25").toDateString(), "2026-12-25");
        checkStr("parse Z suffix", Date::parse("2026-12-25T10:30:45Z").toString(), "2026-12-25 10:30:45");
        checkStr("parse format", Date::parse("25/12/2026", "DD/MM/YYYY").toDateString(), "2026-12-25");
        checkStr("parse format time", Date::parse("2026-12-25 10:30:45", "YYYY-MM-DD HH:mm:ss").toString(),
                 "2026-12-25 10:30:45");
        Date out;
        checkBool("tryParse ok", Date::tryParse("2026-12-25", out), true);
        checkBool("tryParse bad", Date::tryParse("2026-13-40", out), false);
        checkBool("tryParse junk", Date::tryParse("hello", out), false);
        checkBool("tryParse trailing", Date::tryParse("2026-12-25xyz", out), false);
        checkThrows("parse throws", [] { Date::parse("not a date"); });
    }

    // ---- arithmetic ----
    {
        const Date d(2026, 1, 31, 12, 0, 0);
        checkStr("addDays +1", d.addDays(1).toDateString(), "2026-02-01");
        checkStr("addDays -1", d.addDays(-1).toDateString(), "2026-01-30");
        checkStr("addWeeks", d.addWeeks(2).toDateString(), "2026-02-14");
        checkStr("addMonths clamp", d.addMonths(1).toDateString(), "2026-02-28");
        checkStr("addMonths -1", d.addMonths(-1).toDateString(), "2025-12-31");
        checkStr("addMonths 12", d.addMonths(12).toDateString(), "2027-01-31");
        checkStr("addYears leap", Date(2024, 2, 29).addYears(1).toDateString(), "2025-02-28");
        checkStr("addHours", d.addHours(13).toString(), "2026-02-01 01:00:00");
        checkStr("addMinutes", d.addMinutes(30).toString(), "2026-01-31 12:30:00");
        checkStr("addSeconds", d.addSeconds(3600).toString(), "2026-01-31 13:00:00");
    }

    // ---- start/end ----
    {
        const Date d(2026, 12, 25, 10, 30, 45);
        checkStr("startOfDay", d.startOfDay().toString(), "2026-12-25 00:00:00");
        checkStr("endOfDay", d.endOfDay().toString(), "2026-12-25 23:59:59");
        checkStr("startOfMonth", d.startOfMonth().toString(), "2026-12-01 00:00:00");
        checkStr("endOfMonth", d.endOfMonth().toString(), "2026-12-31 23:59:59");
        checkStr("startOfYear", d.startOfYear().toString(), "2026-01-01 00:00:00");
        checkStr("endOfYear", d.endOfYear().toString(), "2026-12-31 23:59:59");
        // 2026-12-25 is Friday -> Monday of that week is 2026-12-21
        checkStr("startOfWeek", d.startOfWeek().toDateString(), "2026-12-21");
        checkStr("startOfWeek sunday", Date(2026, 12, 27).startOfWeek().toDateString(), "2026-12-21");
    }

    // ---- differences ----
    {
        const Date a(2026, 12, 25, 12, 0, 0);
        const Date b(2026, 12, 24, 12, 0, 0);
        checkInt("diffSeconds", a.diffSeconds(b), 86400);
        checkInt("diffMinutes", a.diffMinutes(b), 1440);
        checkInt("diffHours", a.diffHours(b), 24);
        checkBool("diffDays", a.diffDays(b) > 0.99 && a.diffDays(b) < 1.01, true);
        checkInt("diffSeconds neg", b.diffSeconds(a), -86400);
    }

    // ---- comparison ----
    {
        const Date a(2026, 1, 1), b(2026, 1, 2);
        checkBool("== same", Date(2026, 1, 1) == a, true);
        checkBool("!= ", a != b, true);
        checkBool("< ", a < b, true);
        checkBool("<= ", a <= a, true);
        checkBool("> ", b > a, true);
        checkBool(">= ", b >= a, true);
    }

    // ---- now / today ----
    {
        const Date n = Date::now();
        checkBool("now year >= 2024", n.year() >= 2024, true);
        const Date t = Date::today();
        checkInt("today hour", t.hour(), 0);
        checkInt("today minute", t.minute(), 0);
        checkInt("today second", t.second(), 0);
        checkBool("nowUtc year >= 2024", Date::nowUtc().year() >= 2024, true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
