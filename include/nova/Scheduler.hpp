#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Scheduler — cron jaisa time table (koi thread nahi)
//
//  Caller khud tick karta hai: har second/minute `runDue()` bulaya jao.
//  Scheduler batata hai kaun sa kaam ab due hai, chalata hai aur lastRun
//  yaad rakhta hai (isliye ek minute me do baar nahi chalta).
//
//      nova::Scheduler sched;
//      sched.everyMinute([] { /* har minute */ }, "heartbeat");
//      sched.everyMinutes(5, [] { /* 5-5 minute */ });
//      sched.hourly(0, [] { /* har ghante, minute 0 par */ });
//      sched.daily("09:30", [] { /* roz 09:30 */ }, "morning-mail");
//      sched.weekly(1, "08:00", [] { /* Monday 08:00 */ });   // 0 = Sunday
//      sched.cron("*/15 9-17 * * 1-5", [] { /* office hours */ });
//
//      sched.runDue();             // ab jo due hai, wo chala do
//      sched.isDue(id, now);       // kya ye ab due hai?
//      sched.due(now);             // due ids ki list (chalate nahi)
//      sched.list();               // saari entries (id, name, expression, lastRun, runs)
//
//  Time local time (std::localtime) me samjha jaata hai. Granularity
//  ek minute hai — ek hi minute me ek entry ek hi baar chalti hai.
// ============================================================
class Scheduler {
public:
    using Callback = std::function<void()>;

    enum class Kind {
        EveryMinute,
        EveryNMinutes,
        Hourly,
        Daily,
        Weekly,
        Cron
    };

    // bahar dikhne wali entry (callback ke bina)
    struct EntryInfo {
        int id = 0;
        std::string name;
        std::string expression;     // "every minute", "daily 09:30", "cron: * * * * *" ...
        Kind kind = Kind::EveryMinute;
        std::int64_t lastRun = 0;   // epoch seconds, 0 = kabhi nahi chala
        std::int64_t runs = 0;      // kitni baar chala
        bool enabled = true;
    };

    Scheduler() = default;

    // ---- register (sab id wapas karte hain) ----
    int everyMinute(Callback callback, const std::string& name = "");
    int everyMinutes(int n, Callback callback, const std::string& name = "");
    int hourly(int minute, Callback callback, const std::string& name = "");
    int daily(int hour, int minute, Callback callback, const std::string& name = "");
    int daily(const std::string& hhmm, Callback callback, const std::string& name = "");
    int weekly(int weekday, int hour, int minute, Callback callback, const std::string& name = "");
    int weekly(int weekday, const std::string& hhmm, Callback callback, const std::string& name = "");
    // 5-field cron: minute hour day-of-month month day-of-week (0/7 = Sunday)
    // galat expression -> std::invalid_argument
    int cron(const std::string& expression, Callback callback, const std::string& name = "");

    // ---- due check ----
    bool isDue(int id, std::int64_t now) const;
    std::vector<int> due(std::int64_t now) const;   // due ids (chalate nahi)

    // ---- chalana ----
    // due sab chalte hain, lastRun/runs update hote hain. return: chali ids.
    std::vector<int> runDue(std::int64_t now);
    std::vector<int> runDue();                      // abhi ke time se

    // ---- dekhna / hatana ----
    std::vector<EntryInfo> list() const;
    std::optional<EntryInfo> get(int id) const;
    std::int64_t lastRun(int id) const;             // 0 = nahi mila / kabhi nahi chala
    bool enable(int id, bool on = true);
    bool remove(int id);
    void clear();
    std::size_t size() const;

    // cron ke ek field ka match (test/dbug ke liye bhi useful)
    static bool cronMatches(const std::string& expression, int minute, int hour, int dayOfMonth,
                            int month, int weekday);
    static std::int64_t now();                      // epoch seconds

private:
    struct Entry {
        EntryInfo info;
        Callback callback;
        int everyN = 1;                 // EveryNMinutes
        int minute = 0;                 // Hourly / Daily / Weekly
        int hour = 0;                   // Daily / Weekly
        int weekday = 0;                // Weekly
        std::string cronExpr;           // Cron: asli expression
        std::array<std::string, 5> cronFields;   // Cron: 5 field
    };

    struct TimeParts {
        int minute = 0;
        int hour = 0;
        int day = 1;
        int month = 1;
        int weekday = 0;   // 0 = Sunday
    };

    static TimeParts partsOf(std::int64_t epoch);
    bool matches(const Entry& entry, const TimeParts& parts) const;
    int add(Entry entry);

    mutable std::mutex mutex_;
    std::map<int, Entry> entries_;
    int nextId_ = 1;
};

} // namespace nova
