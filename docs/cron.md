# Cron

Header: `#include <nova/Cron.hpp>` (ya `nova/Cron/Cron.hpp`)

5-field cron expression ka parser + matcher, aur business-day helpers.
**Time hamesha UTC** maana jaata hai (platform ka `gmtime`/`localtime` use nahi hota —
civil date seedha days-from-civil arithmetic se nikalti hai), isliye Windows aur
Linux par bilkul same result aata hai aur tests deterministic rehte hain.

```cpp
#include <nova/Cron.hpp>

auto c = nova::Cron::parse("*/15 9-18 * * 1-5");
c.matches(1767262500);   // us second par chalna chahiye?
c.next(1767262500);      // agla match (epoch seconds, strictly after) — -1 = koi nahi

nova::Cron::parse("@daily");          // 0 0 * * *
```

| API | Kaam |
| --- | --- |
| `parse(expr)` | `Cron` deta hai; galat expression par `std::invalid_argument` |
| `tryParse(expr, out)` | `bool`, kabhi throw nahi |
| `matches(epochSeconds)` | us second par schedule match karta hai? |
| `next(afterEpoch)` | agla match (strictly after); 5 saal me kuch nahi to `-1` |
| `expression()` / `isValid()` | normalized expression / parsed hai ya nahi |
| `weekdayOf(epochSeconds)` | 0 = Sunday .. 6 = Saturday (UTC) |
| `dayStart(epochSeconds)` | us din ka 00:00:00 UTC |
| `isBusinessDay(epoch[, holidays])` | Mon-Fri (holiday list optional) |
| `addBusinessDays(epoch, n[, holidays])` | n business din aage/peeche, time-of-day wahi |
| `nextBusinessDay(epoch)` | `addBusinessDays(epoch, 1)` |
| `businessDaysBetween(from, to)` | `(from, to]` me business days; `to < from` -> negative |

## Fields

```
minute(0-59)  hour(0-23)  day-of-month(1-31)  month(1-12)  weekday(0-6)
```

| Syntax | Matlab |
| --- | --- |
| `*` | sab values |
| `5` | sirf 5 |
| `1,5,9` | list |
| `9-18` | range (dono included) |
| `*/15` | 0 se shuru, har 15 |
| `5/15` | 5 se shuru, har 15 (`5,20,35,50`) |
| `9-18/2` | range me step |
| `jan`..`dec` | month ke naam |
| `sun`..`sat` | weekday ke naam (`7` bhi Sunday) |
| `@hourly` `@daily` `@midnight` `@weekly` `@monthly` `@yearly` `@annually` | macros |

Day-of-month aur weekday dono restricted hon to standard cron rule lagta hai:
**dono me se koi ek** match ho to din match hai (`0 0 1 * 1` = 1 tarikh YA Monday).

```cpp
nova::Cron::parse("0 0 29 2 *").next(1767225600);   // 2028-02-29 00:00 UTC (leap year)
nova::Cron::parse("0 0 30 2 *").next(1767225600);   // -1 (kabhi nahi)
```

Galat expression ke example: `"* * * *"`, `"60 * * * *"`, `"* 24 * * *"`,
`"* * 32 * *"`, `"* * * 13 *"`, `"* * * * 8"`, `"1-0 * * * *"`, `"*/0 * * * *"`,
`"@bogus"`.

## Business days

```cpp
const std::int64_t jan1 = 1767225600;                 // 2026-01-01 (Thursday)
nova::Cron::isBusinessDay(jan1);                      // true
nova::Cron::isBusinessDay(jan1 + 2 * 86400);          // false (Saturday)

nova::Cron::addBusinessDays(jan1 + 86400 + 10 * 3600, 1);   // Friday 10:00 -> Monday 10:00
nova::Cron::businessDaysBetween(jan1 + 4 * 86400, jan1 + 8 * 86400);   // Mon..Fri -> 4

// holiday list ke saath (holiday ka time-of-day matter nahi karta, sirf din)
const std::vector<std::int64_t> holidays = {jan1 + 4 * 86400};
nova::Cron::isBusinessDay(jan1 + 4 * 86400, holidays);          // false
nova::Cron::addBusinessDays(jan1 + 86400 + 10 * 3600, 1, holidays);   // Tuesday 10:00
```

Business-day helpers isi umbrella me hain (`nova/Date.hpp` ko chhua nahi gaya).
