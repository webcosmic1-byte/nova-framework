#include <nova/Scheduler.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <utility>

namespace nova {

namespace {

const char* const kDayNames[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

std::string twoDigits(int v)
{
    char buffer[8];
    std::snprintf(buffer, sizeof buffer, "%02d", v);
    return std::string(buffer);
}

// ek field ka ek tukda ("*", "5", "1-10", "*/5", "1-10/2") -> {a, b, step}
struct Piece {
    int a = 0;
    int b = 0;
    int step = 1;
    bool ok = false;
};

Piece parsePiece(const std::string& part, int lo, int hi)
{
    Piece p;
    if (part.empty()) return p;

    std::string base = part;
    const std::size_t slash = part.find('/');
    if (slash != std::string::npos) {
        base = part.substr(0, slash);
        const std::string stepText = part.substr(slash + 1);
        if (stepText.empty()) return p;
        try {
            p.step = std::stoi(stepText);
        } catch (...) {
            return p;
        }
        if (p.step <= 0) return p;
    }

    try {
        if (base == "*") {
            p.a = lo;
            p.b = hi;
        } else {
            const std::size_t dash = base.find('-');
            if (dash != std::string::npos) {
                if (dash == 0 || dash + 1 >= base.size()) return p;
                p.a = std::stoi(base.substr(0, dash));
                p.b = std::stoi(base.substr(dash + 1));
            } else {
                p.a = std::stoi(base);
                p.b = p.a;
            }
        }
    } catch (...) {
        return p;   // number nahi hai
    }
    if (p.a < lo || p.b > hi || p.a > p.b) return p;
    p.ok = true;
    return p;
}

// "a,b,c" list ka ek field match karta hai?
bool fieldMatches(const std::string& field, int value, int lo, int hi)
{
    std::size_t start = 0;
    while (start <= field.size()) {
        const std::size_t comma = field.find(',', start);
        const std::string part =
                field.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        const Piece p = parsePiece(part, lo, hi);
        if (p.ok && value >= p.a && value <= p.b && (value - p.a) % p.step == 0) return true;
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return false;
}

bool fieldValid(const std::string& field, int lo, int hi)
{
    if (field.empty()) return false;
    std::size_t start = 0;
    while (start <= field.size()) {
        const std::size_t comma = field.find(',', start);
        const std::string part =
                field.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        if (!parsePiece(part, lo, hi).ok) return false;
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return true;
}

std::vector<std::string> splitFields(const std::string& text)
{
    std::vector<std::string> out;
    std::string current;
    for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (!current.empty()) {
                out.push_back(current);
                current.clear();
            }
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

// "09:30" -> {9, 30}; galat -> false
bool parseTime(const std::string& hhmm, int& hour, int& minute)
{
    const std::size_t colon = hhmm.find(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= hhmm.size()) return false;
    try {
        hour = std::stoi(hhmm.substr(0, colon));
        minute = std::stoi(hhmm.substr(colon + 1));
    } catch (...) {
        return false;
    }
    return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59;
}

} // namespace

std::int64_t Scheduler::now()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

Scheduler::TimeParts Scheduler::partsOf(std::int64_t epoch)
{
    const std::time_t t = static_cast<std::time_t>(epoch);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    TimeParts p;
    p.minute = tm.tm_min;
    p.hour = tm.tm_hour;
    p.day = tm.tm_mday;
    p.month = tm.tm_mon + 1;      // tm_mon 0-based hai
    p.weekday = tm.tm_wday;       // 0 = Sunday
    return p;
}

int Scheduler::add(Entry entry)
{
    std::lock_guard<std::mutex> lock(mutex_);
    entry.info.id = nextId_++;
    if (entry.info.name.empty()) entry.info.name = entry.info.expression;
    const int id = entry.info.id;
    entries_.emplace(id, std::move(entry));
    return id;
}

int Scheduler::everyMinute(Callback callback, const std::string& name)
{
    Entry e;
    e.info.kind = Kind::EveryMinute;
    e.info.name = name;
    e.info.expression = "every minute";
    e.callback = std::move(callback);
    return add(std::move(e));
}

int Scheduler::everyMinutes(int n, Callback callback, const std::string& name)
{
    if (n < 1 || n > 60) throw std::invalid_argument("nova::Scheduler::everyMinutes: n 1..60 hona chahiye");
    Entry e;
    e.info.kind = Kind::EveryNMinutes;
    e.info.name = name;
    e.info.expression = "every " + std::to_string(n) + " minutes";
    e.everyN = n;
    e.callback = std::move(callback);
    return add(std::move(e));
}

int Scheduler::hourly(int minute, Callback callback, const std::string& name)
{
    if (minute < 0 || minute > 59) throw std::invalid_argument("nova::Scheduler::hourly: minute 0..59");
    Entry e;
    e.info.kind = Kind::Hourly;
    e.info.name = name;
    e.info.expression = "hourly at :" + twoDigits(minute);
    e.minute = minute;
    e.callback = std::move(callback);
    return add(std::move(e));
}

int Scheduler::daily(int hour, int minute, Callback callback, const std::string& name)
{
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59)
        throw std::invalid_argument("nova::Scheduler::daily: time galat hai");
    Entry e;
    e.info.kind = Kind::Daily;
    e.info.name = name;
    e.info.expression = "daily " + twoDigits(hour) + ":" + twoDigits(minute);
    e.hour = hour;
    e.minute = minute;
    e.callback = std::move(callback);
    return add(std::move(e));
}

int Scheduler::daily(const std::string& hhmm, Callback callback, const std::string& name)
{
    int hour = 0;
    int minute = 0;
    if (!parseTime(hhmm, hour, minute))
        throw std::invalid_argument("nova::Scheduler::daily: \"" + hhmm + "\" HH:MM nahi hai");
    return daily(hour, minute, std::move(callback), name);
}

int Scheduler::weekly(int weekday, int hour, int minute, Callback callback, const std::string& name)
{
    if (weekday < 0 || weekday > 6) throw std::invalid_argument("nova::Scheduler::weekly: weekday 0..6");
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59)
        throw std::invalid_argument("nova::Scheduler::weekly: time galat hai");
    Entry e;
    e.info.kind = Kind::Weekly;
    e.info.name = name;
    e.info.expression = std::string("weekly ") + kDayNames[weekday] + " " + twoDigits(hour) + ":" +
                        twoDigits(minute);
    e.weekday = weekday;
    e.hour = hour;
    e.minute = minute;
    e.callback = std::move(callback);
    return add(std::move(e));
}

int Scheduler::weekly(int weekday, const std::string& hhmm, Callback callback, const std::string& name)
{
    int hour = 0;
    int minute = 0;
    if (!parseTime(hhmm, hour, minute))
        throw std::invalid_argument("nova::Scheduler::weekly: \"" + hhmm + "\" HH:MM nahi hai");
    return weekly(weekday, hour, minute, std::move(callback), name);
}

int Scheduler::cron(const std::string& expression, Callback callback, const std::string& name)
{
    const std::vector<std::string> fields = splitFields(expression);
    if (fields.size() != 5)
        throw std::invalid_argument("nova::Scheduler::cron: 5 field chahiye (minute hour dom month dow): " +
                                    expression);
    // minute 0-59, hour 0-23, dom 1-31, month 1-12, dow 0-7 (0 aur 7 = Sunday)
    if (!fieldValid(fields[0], 0, 59) || !fieldValid(fields[1], 0, 23) ||
        !fieldValid(fields[2], 1, 31) || !fieldValid(fields[3], 1, 12) ||
        !fieldValid(fields[4], 0, 7))
        throw std::invalid_argument("nova::Scheduler::cron: field galat hai: " + expression);

    Entry e;
    e.info.kind = Kind::Cron;
    e.info.name = name;
    e.info.expression = "cron: " + expression;
    e.cronExpr = expression;
    for (std::size_t i = 0; i < 5; ++i) e.cronFields[i] = fields[i];
    e.callback = std::move(callback);
    return add(std::move(e));
}

bool Scheduler::cronMatches(const std::string& expression, int minute, int hour, int dayOfMonth, int month,
                            int weekday)
{
    const std::vector<std::string> f = splitFields(expression);
    if (f.size() != 5) return false;
    if (!fieldMatches(f[0], minute, 0, 59)) return false;
    if (!fieldMatches(f[1], hour, 0, 23)) return false;
    if (!fieldMatches(f[3], month, 1,12)) return false;

    // day-of-week: 0 aur 7 dono Sunday
    const int dow = ((weekday % 7) + 7) % 7;
    const bool dowMatch = fieldMatches(f[4], dow, 0, 7) || (dow == 0 && fieldMatches(f[4], 7, 0, 7));
    const bool domMatch = fieldMatches(f[2], dayOfMonth, 1, 31);

    // cron ka rule: dom ya dow me se jo "*" na ho wo lagu hota hai;
    // dono restricted ho to koi ek match kare to chalega (OR).
    const bool domStar = f[2] == "*";
    const bool dowStar = f[4] == "*";
    if (domStar && dowStar) return true;
    if (domStar) return dowMatch;
    if (dowStar) return domMatch;
    return domMatch || dowMatch;
}

bool Scheduler::matches(const Entry& entry, const TimeParts& parts) const
{
    switch (entry.info.kind) {
    case Kind::EveryMinute:
        return true;
    case Kind::EveryNMinutes:
        return entry.everyN > 0 && parts.minute % entry.everyN == 0;
    case Kind::Hourly:
        return parts.minute == entry.minute;
    case Kind::Daily:
        return parts.hour == entry.hour && parts.minute == entry.minute;
    case Kind::Weekly:
        return parts.weekday == entry.weekday && parts.hour == entry.hour && parts.minute == entry.minute;
    case Kind::Cron:
        return cronMatches(entry.cronExpr, parts.minute, parts.hour, parts.day,
                           parts.month, parts.weekday);
    }
    return false;
}

bool Scheduler::isDue(int id, std::int64_t nowTime) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(id);
    if (it == entries_.end()) return false;
    const Entry& e = it->second;
    if (!e.info.enabled) return false;
    // ek minute me ek hi baar
    if (e.info.lastRun != 0 && e.info.lastRun / 60 == nowTime / 60) return false;
    return matches(e, partsOf(nowTime));
}

std::vector<int> Scheduler::due(std::int64_t nowTime) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const TimeParts parts = partsOf(nowTime);
    std::vector<int> out;
    for (const auto& pair : entries_) {
        const Entry& e = pair.second;
        if (!e.info.enabled) continue;
        if (e.info.lastRun != 0 && e.info.lastRun / 60 == nowTime / 60) continue;
        if (matches(e, parts)) out.push_back(e.info.id);
    }
    return out;
}

std::vector<int> Scheduler::runDue(std::int64_t nowTime)
{
    std::vector<std::pair<int, Callback>> toRun;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const TimeParts parts = partsOf(nowTime);
        for (auto& pair : entries_) {
            Entry& e = pair.second;
            if (!e.info.enabled) continue;
            if (e.info.lastRun != 0 && e.info.lastRun / 60 == nowTime / 60) continue;
            if (!matches(e, parts)) continue;
            e.info.lastRun = nowTime;
            e.info.runs += 1;
            toRun.emplace_back(e.info.id, e.callback);
        }
    }
    // callback lock ke bahar chalta hai (callback scheduler ko dobara chala sake)
    std::vector<int> ran;
    for (auto& pair : toRun) {
        ran.push_back(pair.first);
        if (pair.second) pair.second();
    }
    return ran;
}

std::vector<int> Scheduler::runDue()
{
    return runDue(now());
}

std::vector<Scheduler::EntryInfo> Scheduler::list() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<EntryInfo> out;
    out.reserve(entries_.size());
    for (const auto& pair : entries_) out.push_back(pair.second.info);
    return out;
}

std::optional<Scheduler::EntryInfo> Scheduler::get(int id) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(id);
    if (it == entries_.end()) return std::nullopt;
    return it->second.info;
}

std::int64_t Scheduler::lastRun(int id) const
{
    const std::optional<EntryInfo> info = get(id);
    return info ? info->lastRun : 0;
}

bool Scheduler::enable(int id, bool on)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = entries_.find(id);
    if (it == entries_.end()) return false;
    it->second.info.enabled = on;
    return true;
}

bool Scheduler::remove(int id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.erase(id) > 0;
}

void Scheduler::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
}

std::size_t Scheduler::size() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.size();
}

} // namespace nova
