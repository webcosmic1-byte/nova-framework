# Date (date + time)

Header: `#include <nova/Date.hpp>`

`nova::Date` ek civil date + time hai (year, month, day, hour, minute, second) — koi
timezone attached nahi hota. `Date::now()` local clock se leta hai, baaki sab plain
field arithmetic hai.

```cpp
#include <nova/Date.hpp>

nova::Date d(2026, 12, 25, 10, 30, 0);
d.year(); d.month(); d.day(); d.hour(); d.minute(); d.second();
d.format("YYYY-MM-DD HH:mm:ss");      // "2026-12-25 10:30:00"
d.addDays(7).addHours(2);
nova::Date::now();                    // current local date + time
nova::Date::parse("2026-12-25");      // ISO 8601
```

## Factories

| Method | Kya deta hai |
|---|---|
| `now()` / `nowUtc()` / `today()` | abhi (local) / abhi (UTC) / aaj 00:00:00 |
| `fromEpoch(seconds)` / `fromSeconds(seconds)` | 1970-01-01 se seconds |
| `fromTimeT(t)` | `time_t` se local time |
| `parse(text)` / `parse(text, format)` | ISO 8601 ya apna format (bad text -> throw) |
| `tryParse(text, out)` | bool, throw nahi |

## Components

`year()`, `month()` (1-12), `day()`, `hour()`, `minute()`, `second()`,
`weekday()` (0 = Sunday .. 6 = Saturday), `dayOfYear()`, `weekOfYear()`, `quarter()`,
`isLeapYear()`, `isWeekend()`, `isWeekday()`,
`monthName()`, `weekdayName()`, `monthShortName()`, `weekdayShortName()`.

Note: `weekOfYear()` simple formula `(dayOfYear() - 1) / 7 + 1` use karta hai — ISO-8601
week nahi. Saal ke pehle/aakhri dinon par ISO se alag aa sakta hai.

## Text / conversion

`toString()` -> `"YYYY-MM-DD HH:MM:SS"`, `toDateString()`, `toTimeString()`,
`toIsoString()` -> `"YYYY-MM-DDTHH:MM:SS"`, `format(pattern)`, `toEpoch()`, `toTimeT()`.

Format tokens: `YYYY`, `YY`, `MM`, `DD`, `HH`, `mm`, `ss` (jaise code me use hota hai).

## Arithmetic (naya Date dete hain)

`addSeconds`, `addMinutes`, `addHours`, `addDays`, `addWeeks`, `addMonths` (din month ke
last din par clamp hota hai), `addYears` (29 Feb -> 28 Feb).

Boundaries: `startOfDay`, `endOfDay` (23:59:59), `startOfWeek` (Monday 00:00:00),
`startOfMonth`, `endOfMonth`, `startOfYear`, `endOfYear`.

## Difference / compare

`diffSeconds(other)`, `diffMinutes`, `diffHours`, `diffDays` (sab `this - other`),
aur `==`, `!=`, `<`, `<=`, `>`, `>=`.

Static helpers: `Date::isLeapYear(year)`, `Date::daysInMonth(year, month)`,
`Date::daysInYear(year)`, `Date::weekdayOf(y, m, d)`, `Date::isValid(y, m, d, h, mi, s)`.

Example file: `examples/date_example.cpp`
