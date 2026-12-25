#pragma once

#include <cstdint>
#include <ctime>
#include <iosfwd>
#include <string>

namespace nova {

// ============================================================
//  nova::Date — a date + time (year, month, day, hour, minute, second)
//
//  Usage:
//      nova::Date d(2026, 12, 25, 10, 30, 0);
//      d.year();  d.month();  d.day();  d.hour();  ...
//      d.format("YYYY-MM-DD HH:mm:ss");     // "2026-12-25 10:30:00"
//      d.addDays(7).addHours(2);
//      nova::Date::now();                    // current local time
//      nova::Date::parse("2026-12-25");      // ISO 8601
//
//  The value is a "civil" date: no timezone is attached to it.
//  Date::now() takes the local clock; everything else is plain
//  arithmetic on the fields.
//
//  Weekday: 0 = Sunday, 1 = Monday, ... 6 = Saturday.
// ============================================================
class Date {
private:
    std::int64_t secs_ = 0;      // seconds since 1970-01-01 00:00:00 (fields as given)

    static Date fromSecs(std::int64_t secs);

public:
    Date();                                                    // 1970-01-01 00:00:00
    Date(int year, int month, int day, int hour = 0, int minute = 0, int second = 0);

    // ---- factories ----
    static Date now();                                         // current local date + time
    static Date nowUtc();                                      // current UTC date + time
    static Date today();                                       // today, 00:00:00 (local)
    static Date fromEpoch(std::int64_t seconds);               // seconds since 1970-01-01
    static Date fromTimeT(std::time_t t);                      // local time from time_t
    static Date fromSeconds(std::int64_t seconds);             // same as fromEpoch
    static Date parse(const std::string& text);                // ISO 8601: YYYY-MM-DD[ HH:MM[:SS]][Z]
    static Date parse(const std::string& text, const std::string& format);
    static bool tryParse(const std::string& text, Date& out);
    static bool tryParse(const std::string& text, const std::string& format, Date& out);

    // ---- components ----
    int year() const;
    int month() const;         // 1 .. 12
    int day() const;           // 1 .. 31
    int hour() const;          // 0 .. 23
    int minute() const;        // 0 .. 59
    int second() const;        // 0 .. 59
    int weekday() const;       // 0 = Sunday .. 6 = Saturday
    int dayOfYear() const;     // 1 .. 366
    int weekOfYear() const;    // 1 .. 53
    int quarter() const;       // 1 .. 4

    bool isLeapYear() const;   // for this date's year
    bool isWeekend() const;
    bool isWeekday() const;

    std::string monthName() const;      // "January"
    std::string weekdayName() const;    // "Monday"
    std::string monthShortName() const; // "Jan"
    std::string weekdayShortName() const; // "Mon"

    // ---- conversion ----
    std::int64_t toEpoch() const;        // seconds since 1970-01-01 (fields as given)
    std::time_t toTimeT() const;         // same fields as local time
    std::string toString() const;        // "YYYY-MM-DD HH:MM:SS"
    std::string toDateString() const;    // "YYYY-MM-DD"
    std::string toTimeString() const;    // "HH:MM:SS"
    std::string toIsoString() const;     // "YYYY-MM-DDTHH:MM:SS"
    std::string format(const std::string& pattern) const;

    // ---- arithmetic (returns a new Date) ----
    Date addSeconds(std::int64_t n) const;
    Date addMinutes(std::int64_t n) const;
    Date addHours(std::int64_t n) const;
    Date addDays(std::int64_t n) const;
    Date addWeeks(std::int64_t n) const;
    Date addMonths(std::int64_t n) const;   // day is clamped to the month's last day
    Date addYears(std::int64_t n) const;    // 29 Feb -> 28 Feb in a non-leap year

    Date startOfDay() const;
    Date endOfDay() const;                  // 23:59:59
    Date startOfWeek() const;               // Monday 00:00:00
    Date startOfMonth() const;
    Date endOfMonth() const;
    Date startOfYear() const;
    Date endOfYear() const;

    // ---- differences ----
    std::int64_t diffSeconds(const Date& other) const;   // this - other
    std::int64_t diffMinutes(const Date& other) const;
    std::int64_t diffHours(const Date& other) const;
    double diffDays(const Date& other) const;            // this - other, in days

    // ---- comparison ----
    bool operator==(const Date& other) const { return secs_ == other.secs_; }
    bool operator!=(const Date& other) const { return secs_ != other.secs_; }
    bool operator<(const Date& other) const { return secs_ < other.secs_; }
    bool operator<=(const Date& other) const { return secs_ <= other.secs_; }
    bool operator>(const Date& other) const { return secs_ > other.secs_; }
    bool operator>=(const Date& other) const { return secs_ >= other.secs_; }

    // ---- static helpers ----
    static bool isLeapYear(int year);
    static int daysInMonth(int year, int month);
    static int daysInYear(int year);
    static int weekdayOf(int year, int month, int day);   // 0 = Sunday
    static bool isValid(int year, int month, int day, int hour = 0, int minute = 0, int second = 0);
};

std::ostream& operator<<(std::ostream& os, const Date& date);

} // namespace nova
