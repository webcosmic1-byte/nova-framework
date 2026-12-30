// ============================================================
//  tests/Queue/SchedulerTest.cpp — Scheduler / Cron tests
//  (due / not-due, every minute, daily, weekly, cron matching)
// ============================================================

#include <nova/Scheduler.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <ctime>
#include <stdexcept>
#include <string>
#include <vector>

using nova::Scheduler;

namespace {

// local time se epoch seconds (test me tz se koi matlab nahi)
std::int64_t at(int year, int month, int day, int hour, int minute, int second = 0)
{
    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min = minute;
    tm.tm_sec = second;
    tm.tm_isdst = -1;
    return static_cast<std::int64_t>(std::mktime(&tm));
}

} // namespace

NOVA_TEST_MAIN("nova::Scheduler")
{
    // 2026-03-01 = Sunday (weekday 0), 2026-03-04 = Wednesday (weekday 3)
    const std::int64_t sunday = at(2026, 3, 1, 10, 0);
    const std::int64_t wednesday = at(2026, 3, 4, 10, 0);

    // ---- everyMinute: due, phir usi minute me dobara nahi ----
    {
        Scheduler sched;
        int runs = 0;
        const int id = sched.everyMinute([&runs] { ++runs; }, "heartbeat");
        NOVA_CHECK_EQ(id, 1);
        NOVA_CHECK_EQ(sched.size(), static_cast<std::size_t>(1));

        const std::int64_t t = at(2026, 3, 1, 9, 15, 10);
        NOVA_CHECK_TRUE(sched.isDue(id, t));
        NOVA_CHECK_EQ(sched.lastRun(id), static_cast<std::int64_t>(0));

        const std::vector<int> ran = sched.runDue(t);
        NOVA_CHECK_EQ(ran.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(ran[0], id);
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_EQ(sched.lastRun(id), t);

        // wahi minute, 40 second baad -> dobara nahi
        NOVA_CHECK_FALSE(sched.isDue(id, t + 40));
        NOVA_CHECK_EQ(sched.runDue(t + 40).size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(runs, 1);

        // agla minute -> phir due
        const std::int64_t next = at(2026, 3, 1, 9, 16, 0);
        NOVA_CHECK_TRUE(sched.isDue(id, next));
        NOVA_CHECK_EQ(sched.runDue(next).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 2);

        const auto info = sched.get(id);
        NOVA_CHECK_TRUE(info.has_value());
        NOVA_CHECK_STR_EQ(info->name, "heartbeat");
        NOVA_CHECK_STR_EQ(info->expression, "every minute");
        NOVA_CHECK_EQ(info->runs, static_cast<std::int64_t>(2));
        NOVA_CHECK_EQ(info->lastRun, next);
        NOVA_CHECK_TRUE(info->enabled);
        NOVA_CHECK_TRUE(info->kind == Scheduler::Kind::EveryMinute);
    }

    // ---- everyMinutes(5): sirf 0, 5, 10 ... minute par ----
    {
        Scheduler sched;
        int runs = 0;
        const int id = sched.everyMinutes(5, [&runs] { ++runs; });
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 10, 3)));
        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 1, 10, 5)));
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 10, 6)));
        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 1, 10, 0)));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 1, 10, 3)).size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 1, 10, 5)).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_STR_EQ(sched.get(id)->expression, "every 5 minutes");
        NOVA_CHECK_STR_EQ(sched.get(id)->name, "every 5 minutes");   // naam na do to expression
        NOVA_CHECK_TRUE(sched.get(id)->kind == Scheduler::Kind::EveryNMinutes);
        NOVA_CHECK_THROWS((sched.everyMinutes(0, [] {})));
        NOVA_CHECK_THROWS((sched.everyMinutes(61, [] {})));
    }

    // ---- hourly ----
    {
        Scheduler sched;
        int runs = 0;
        const int id = sched.hourly(30, [&runs] { ++runs; }, "half-past");
        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 1, 11, 30)));
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 11, 31)));
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 11, 0)));
        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 1, 23, 30)));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 1, 11, 30)).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_STR_EQ(sched.get(id)->expression, "hourly at :30");
        NOVA_CHECK_TRUE(sched.get(id)->kind == Scheduler::Kind::Hourly);
        NOVA_CHECK_THROWS((sched.hourly(60, [] {})));
    }

    // ---- daily at HH:MM ----
    {
        Scheduler sched;
        int runs = 0;
        const int id = sched.daily("09:30", [&runs] { ++runs; }, "morning-mail");
        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 1, 9, 30)));
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 9, 31)));
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 10, 30)));
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 9, 29)));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 1, 9, 31)).size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 1, 9, 30)).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_EQ(sched.lastRun(id), at(2026, 3, 1, 9, 30));
        // agle din wahi time -> phir due
        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 2, 9, 30)));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 2, 9, 30)).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 2);

        const auto info = sched.get(id);
        NOVA_CHECK_STR_EQ(info->expression, "daily 09:30");
        NOVA_CHECK_EQ(info->runs, static_cast<std::int64_t>(2));
        NOVA_CHECK_TRUE(info->kind == Scheduler::Kind::Daily);

        // (hour, minute) wala overload bhi wahi cheez
        const int id2 = sched.daily(9, 30, [] {});
        NOVA_CHECK_STR_EQ(sched.get(id2)->expression, "daily 09:30");
        NOVA_CHECK_TRUE(sched.isDue(id2, at(2026, 3, 1, 9, 30)));
        NOVA_CHECK_THROWS((sched.daily("25:00", [] {})));
        NOVA_CHECK_THROWS((sched.daily("0930", [] {})));
        NOVA_CHECK_THROWS((sched.daily(24, 0, [] {})));
        NOVA_CHECK_THROWS((sched.daily(9, 60, [] {})));
    }

    // ---- weekly ----
    {
        Scheduler sched;
        int runs = 0;
        const int id = sched.weekly(0, "08:00", [&runs] { ++runs; }, "sunday-report");   // 0 = Sunday
        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 1, 8, 0)));      // Sunday
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 8, 1)));
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 4, 8, 0)));     // Wednesday
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 9, 0)));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 4, 8, 0)).size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 1, 8, 0)).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_STR_EQ(sched.get(id)->expression, "weekly Sun 08:00");
        NOVA_CHECK_TRUE(sched.get(id)->kind == Scheduler::Kind::Weekly);

        const int wed = sched.weekly(3, 10, 0, [] {});
        NOVA_CHECK_TRUE(sched.isDue(wed, wednesday));
        NOVA_CHECK_STR_EQ(sched.get(wed)->expression, "weekly Wed 10:00");
        NOVA_CHECK_THROWS((sched.weekly(7, 8, 0, [] {})));
        NOVA_CHECK_THROWS((sched.weekly(-1, 8, 0, [] {})));
    }

    // ---- cron field matching (static helper) ----
    {
        // har minute
        NOVA_CHECK_TRUE(Scheduler::cronMatches("* * * * *", 0, 0, 1, 1, 0));
        NOVA_CHECK_TRUE(Scheduler::cronMatches("* * * * *", 59, 23, 31, 12, 6));

        // */5 minute
        NOVA_CHECK_TRUE(Scheduler::cronMatches("*/5 * * * *", 0, 10, 1, 3, 0));
        NOVA_CHECK_TRUE(Scheduler::cronMatches("*/5 * * * *", 15, 10, 1, 3, 0));
        NOVA_CHECK_TRUE(Scheduler::cronMatches("*/5 * * * *", 55, 10, 1, 3, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("*/5 * * * *", 3, 10, 1, 3, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("*/5 * * * *", 59, 10, 1, 3, 0));

        // exact minute + hour
        NOVA_CHECK_TRUE(Scheduler::cronMatches("30 14 * * *", 30, 14, 1, 3, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("30 14 * * *", 30, 15, 1, 3, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("30 14 * * *", 31, 14, 1, 3, 0));

        // list
        NOVA_CHECK_TRUE(Scheduler::cronMatches("0,30 * * * *", 0, 5, 1, 3, 0));
        NOVA_CHECK_TRUE(Scheduler::cronMatches("0,30 * * * *", 30, 5, 1, 3, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("0,30 * * * *", 15, 5, 1, 3, 0));

        // range
        NOVA_CHECK_TRUE(Scheduler::cronMatches("10-20 * * * *", 10, 5, 1, 3, 0));
        NOVA_CHECK_TRUE(Scheduler::cronMatches("10-20 * * * *", 15, 5, 1, 3, 0));
        NOVA_CHECK_TRUE(Scheduler::cronMatches("10-20 * * * *", 20, 5, 1, 3, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("10-20 * * * *", 21, 5, 1, 3, 0));

        // range + step
        NOVA_CHECK_TRUE(Scheduler::cronMatches("0-30/10 * * * *", 20, 5, 1, 3, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("0-30/10 * * * *", 25, 5, 1, 3, 0));

        // day of week: 1 = Monday, 0 aur 7 dono Sunday
        NOVA_CHECK_TRUE(Scheduler::cronMatches("0 12 * * 1", 0, 12, 2, 3, 1));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("0 12 * * 1", 0, 12, 3, 3, 2));
        NOVA_CHECK_TRUE(Scheduler::cronMatches("0 12 * * 0", 0, 12, 1, 3, 0));
        NOVA_CHECK_TRUE(Scheduler::cronMatches("0 12 * * 7", 0, 12, 1, 3, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("0 12 * * 7", 0, 12, 2, 3, 1));

        // month + day of month
        NOVA_CHECK_TRUE(Scheduler::cronMatches("0 0 1 1 *", 0, 0, 1, 1, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("0 0 1 1 *", 0, 0, 2, 1, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("0 0 1 1 *", 0, 0, 1, 2, 0));

        // galat expression -> false
        NOVA_CHECK_FALSE(Scheduler::cronMatches("* * * *", 0, 0, 1, 1, 0));
        NOVA_CHECK_FALSE(Scheduler::cronMatches("99 * * * *", 0, 0, 1, 1, 0));
    }

    // ---- cron(): register + due + run ----
    {
        Scheduler sched;
        int runs = 0;
        const int id = sched.cron("*/15 9-17 * * 1-5", [&runs] { ++runs; }, "office-hours");
        NOVA_CHECK_STR_EQ(sched.get(id)->expression, "cron: */15 9-17 * * 1-5");
        NOVA_CHECK_TRUE(sched.get(id)->kind == Scheduler::Kind::Cron);

        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 4, 9, 0)));       // Wednesday 09:00
        NOVA_CHECK_TRUE(sched.isDue(id, at(2026, 3, 4, 17, 45)));     // 17:45
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 4, 9, 5)));      // minute 5
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 4, 8, 0)));      // hour 8
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 4, 18, 0)));     // hour 18
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 1, 9, 0)));      // Sunday

        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 4, 9, 5)).size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 4, 9, 15)).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_FALSE(sched.isDue(id, at(2026, 3, 4, 9, 15)));     // usi minute me dobara nahi
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 4, 9, 30)).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 2);

        NOVA_CHECK_THROWS((sched.cron("* * * *", [] {})));
        NOVA_CHECK_THROWS((sched.cron("99 * * * *", [] {})));
        NOVA_CHECK_THROWS((sched.cron("a b c d e", [] {})));
        NOVA_CHECK_THROWS((sched.cron("* * * * * *", [] {})));
        NOVA_CHECK_THROWS((sched.cron("", [] {})));
    }

    // ---- due(): list of due ids, chalate nahi ----
    {
        Scheduler sched;
        const int a = sched.everyMinute([] {});
        const int b = sched.daily("10:00", [] {});
        const int c = sched.weekly(3, "10:00", [] {});       // Wednesday 10:00
        const std::int64_t nowTime = wednesday;              // Wed 10:00
        const std::vector<int> ids = sched.due(nowTime);
        NOVA_CHECK_EQ(ids.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(ids[0], a);
        NOVA_CHECK_EQ(ids[1], b);
        NOVA_CHECK_EQ(ids[2], c);
        NOVA_CHECK_EQ(sched.lastRun(a), static_cast<std::int64_t>(0));   // due() ne chalaya nahi

        const std::int64_t offTime = at(2026, 3, 4, 11, 7);
        const std::vector<int> off = sched.due(offTime);
        NOVA_CHECK_EQ(off.size(), static_cast<std::size_t>(1));          // sirf everyMinute
        NOVA_CHECK_EQ(off[0], a);

        NOVA_CHECK_EQ(sched.runDue(nowTime).size(), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(sched.due(nowTime).size(), static_cast<std::size_t>(0));   // sab chal chuke
    }

    // ---- list() / enable() / remove() / clear() ----
    {
        Scheduler sched;
        NOVA_CHECK_EQ(sched.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_TRUE(sched.list().empty());
        NOVA_CHECK_FALSE(sched.get(1).has_value());

        const int a = sched.everyMinute([] {}, "a");
        const int b = sched.daily("10:00", [] {}, "b");
        const int c = sched.hourly(0, [] {}, "c");
        NOVA_CHECK_EQ(sched.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(a, 1);
        NOVA_CHECK_EQ(b, 2);
        NOVA_CHECK_EQ(c, 3);

        const std::vector<Scheduler::EntryInfo> entries = sched.list();
        NOVA_CHECK_EQ(entries.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(entries[0].name, "a");
        NOVA_CHECK_STR_EQ(entries[1].name, "b");
        NOVA_CHECK_STR_EQ(entries[2].name, "c");
        NOVA_CHECK_STR_EQ(entries[2].expression, "hourly at :00");
        NOVA_CHECK_EQ(entries[0].runs, static_cast<std::int64_t>(0));

        // disable -> due nahi, runDue me bhi nahi
        NOVA_CHECK_TRUE(sched.enable(b, false));
        NOVA_CHECK_FALSE(sched.get(b)->enabled);
        NOVA_CHECK_FALSE(sched.isDue(b, at(2026, 3, 1, 10, 0)));
        NOVA_CHECK_EQ(sched.runDue(at(2026, 3, 1, 10, 0)).size(), static_cast<std::size_t>(2));
        NOVA_CHECK_TRUE(sched.enable(b, true));
        NOVA_CHECK_TRUE(sched.isDue(b, at(2026, 3, 2, 10, 0)));
        NOVA_CHECK_FALSE(sched.enable(999));

        // remove
        NOVA_CHECK_TRUE(sched.remove(c));
        NOVA_CHECK_FALSE(sched.remove(c));
        NOVA_CHECK_EQ(sched.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_FALSE(sched.isDue(c, at(2026, 3, 1, 10, 0)));
        NOVA_CHECK_FALSE(sched.get(c).has_value());

        sched.clear();
        NOVA_CHECK_EQ(sched.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_TRUE(sched.list().empty());
        NOVA_CHECK_FALSE(sched.isDue(a, at(2026, 3, 1, 10, 0)));

        // naya id badhta hai
        const int next = sched.everyMinute([] {});
        NOVA_CHECK_EQ(next, 4);
    }

    // ---- runDue() (bina time) + callback se scheduler dobara use ----
    {
        Scheduler sched;
        int runs = 0;
        int inside = 0;
        sched.everyMinute([&runs, &sched, &inside] {
            ++runs;
            inside = static_cast<int>(sched.size());   // callback ke andar bhi safe
        });
        NOVA_CHECK_EQ(sched.runDue().size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_EQ(inside, 1);
        NOVA_CHECK_TRUE(sched.lastRun(1) > 0);
        NOVA_CHECK_TRUE(Scheduler::now() > 0);
    }

    // ---- do schedulers alag alag ----
    {
        Scheduler one;
        Scheduler two;
        int a = 0;
        int b = 0;
        one.everyMinute([&a] { ++a; });
        two.everyMinute([&b] { ++b; });
        NOVA_CHECK_EQ(one.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(two.size(), static_cast<std::size_t>(1));
        const std::int64_t t = at(2026, 3, 1, 12, 0);
        NOVA_CHECK_EQ(one.runDue(t).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(a, 1);
        NOVA_CHECK_EQ(b, 0);
        NOVA_CHECK_EQ(two.runDue(t).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(b, 1);
        (void)sunday;
    }
}
NOVA_TEST_END()
