// ============================================================
//  examples/date_example.cpp — nova::Date (date + time)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_date_example
//      ./build/example_date_example
// ============================================================

#include <nova/Date.hpp>

#include <iostream>

int main()
{
    // ---- banana ----
    const nova::Date d(2026, 12, 25, 10, 30, 0);
    std::cout << "date      = " << d.toString() << "\n";        // 2026-12-25 10:30:00
    std::cout << "date part = " << d.toDateString() << "\n";
    std::cout << "time part = " << d.toTimeString() << "\n";
    std::cout << "iso       = " << d.toIsoString() << "\n";
    std::cout << "format    = " << d.format("DD/MM/YYYY HH:mm") << "\n";

    // ---- components ----
    std::cout << "year=" << d.year() << " month=" << d.month() << " day=" << d.day()
              << " hour=" << d.hour() << " minute=" << d.minute() << " second=" << d.second() << "\n";
    std::cout << "weekday   = " << d.weekdayName() << " (" << d.weekday() << ")\n";
    std::cout << "monthName = " << d.monthName() << "\n";
    std::cout << "dayOfYear = " << d.dayOfYear() << " quarter = " << d.quarter() << "\n";
    std::cout << "leap year = " << (d.isLeapYear() ? "yes" : "no") << "\n";

    // ---- arithmetic (naya Date milta hai) ----
    std::cout << "+7 days   = " << d.addDays(7).toDateString() << "\n";
    std::cout << "+1 month  = " << d.addMonths(1).toDateString() << "\n";
    std::cout << "+1 year   = " << d.addYears(1).toDateString() << "\n";
    std::cout << "startOfMonth = " << d.startOfMonth().toString() << "\n";
    std::cout << "endOfMonth   = " << d.endOfMonth().toString() << "\n";
    std::cout << "startOfWeek  = " << d.startOfWeek().toString() << "\n";

    // ---- diff ----
    const nova::Date later(2027, 1, 1, 0, 0, 0);
    std::cout << "diff days  = " << later.diffDays(d) << "\n";
    std::cout << "diff hours = " << later.diffHours(d) << "\n";

    // ---- parse ----
    const nova::Date p = nova::Date::parse("2026-12-25");
    std::cout << "parsed     = " << p.toDateString() << "\n";
    nova::Date out;
    if (nova::Date::tryParse("2026-12-25 10:30:00", out)) {
        std::cout << "tryParse   = " << out.toString() << "\n";
    }

    // ---- abhi ----
    std::cout << "now        = " << nova::Date::now().toString() << "\n";

    // ---- static helpers ----
    std::cout << "daysInMonth(2026,2) = " << nova::Date::daysInMonth(2026, 2) << "\n";
    std::cout << "isLeapYear(2024)    = " << (nova::Date::isLeapYear(2024) ? "yes" : "no") << "\n";
    std::cout << "isValid(2026,2,30)  = " << (nova::Date::isValid(2026, 2, 30) ? "yes" : "no") << "\n";

    return 0;
}
