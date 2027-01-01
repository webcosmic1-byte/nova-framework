// ============================================================
//  nova::Cron — cron parser + matcher + business days (implementation)
//
//  Time sab UTC me. Platform ka gmtime/localtime use nahi hota — civil date
//  Howard Hinnant ke days-from-civil algorithm se nikalti hai, isliye
//  Windows aur Linux par bilkul same result.
// ============================================================

#include <nova/Cron/Cron.hpp>

#include <cctype>
#include <cstdint>
#include <stdexcept>

namespace nova {

namespace {

std::int64_t floorDiv(std::int64_t a, std::int64_t b)
{
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        --q;
    }
    return q;
}

std::int64_t floorMod(std::int64_t a, std::int64_t b)
{
    return a - floorDiv(a, b) * b;
}

// days since 1970-01-01 -> year / month(1-12) / day(1-31)
void civilFromDays(std::int64_t z, int& year, int& month, int& day)
{
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);                       // [0, 146096]
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;         // [0, 399]
    const std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);                       // [0, 365]
    const unsigned mp = (5 * doy + 2) / 153;                                            // [0, 11]
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;                                    // [1, 31]
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;                                       // [1, 12]
    year = static_cast<int>(y + (m <= 2 ? 1 : 0));
    month = static_cast<int>(m);
    day = static_cast<int>(d);
}

bool isLeapYear(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month)
{
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 30;
    }
    if (month == 2 && isLeapYear(year)) {
        return 29;
    }
    return kDays[month - 1];
}

std::string toLowerTrim(std::string_view text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    std::string out;
    for (std::size_t i = begin; i < end; ++i) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(text[i]))));
    }
    return out;
}

std::vector<std::string> splitBy(const std::string& text, char separator)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (;;) {
        const std::size_t pos = text.find(separator, start);
        if (pos == std::string::npos) {
            parts.push_back(text.substr(start));
            break;
        }
        parts.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

std::vector<std::string> splitWhitespace(const std::string& text)
{
    std::vector<std::string> parts;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])) != 0) {
            ++i;
        }
        const std::size_t start = i;
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])) == 0) {
            ++i;
        }
        if (i > start) {
            parts.push_back(text.substr(start, i - start));
        }
    }
    return parts;
}

const char* const kMonthNames[] = {"jan", "feb", "mar", "apr", "may", "jun",
                                   "jul", "aug", "sep", "oct", "nov", "dec"};
const char* const kDayNames[] = {"sun", "mon", "tue", "wed", "thu", "fri", "sat"};

// ek token (number ya naam) -> value. galat -> -1
int parseValue(const std::string& token, int nameBase, const char* const* names, int nameCount)
{
    if (token.empty()) {
        return -1;
    }
    bool allDigits = true;
    for (const char ch : token) {
        if (ch < '0' || ch > '9') {
            allDigits = false;
            break;
        }
    }
    if (allDigits) {
        if (token.size() > 6) {
            return -1;
        }
        int value = 0;
        for (const char ch : token) {
            value = value * 10 + (ch - '0');
        }
        return value;
    }
    for (int i = 0; i < nameCount; ++i) {
        if (token == names[i]) {
            return nameBase + i;
        }
    }
    return -1;
}

struct FieldSpec {
    const char* name;
    int minValue;
    int maxValue;
    const char* const* names;
    int nameCount;
    int nameBase;
};

void parseField(const std::string& field, const FieldSpec& spec, const std::string& expression,
                std::vector<bool>& out, bool& restricted)
{
    if (field.empty()) {
        throw std::invalid_argument("nova::Cron: khaali field — '" + expression + "'");
    }
    restricted = field.find('*') != 0;

    const std::vector<std::string> parts = splitBy(field, ',');
    for (const std::string& rawPart : parts) {
        const std::string part = toLowerTrim(rawPart);
        if (part.empty()) {
            throw std::invalid_argument("nova::Cron: khaali list item — '" + expression + "'");
        }

        std::string base = part;
        int step = 1;
        const std::size_t slash = part.find('/');
        if (slash != std::string::npos) {
            base = part.substr(0, slash);
            const std::string stepText = part.substr(slash + 1);
            if (stepText.empty()) {
                throw std::invalid_argument("nova::Cron: step khaali hai — '" + expression + "'");
            }
            step = parseValue(stepText, 0, nullptr, 0);
            if (step <= 0) {
                throw std::invalid_argument("nova::Cron: step 1 se bada chahiye — '" + expression + "'");
            }
        }

        int from = 0;
        int to = 0;
        if (base == "*") {
            from = spec.minValue;
            to = spec.maxValue;
        } else {
            const std::size_t dash = base.find('-');
            if (dash != std::string::npos) {
                const int a = parseValue(toLowerTrim(base.substr(0, dash)), spec.nameBase, spec.names,
                                         spec.nameCount);
                const int b = parseValue(toLowerTrim(base.substr(dash + 1)), spec.nameBase, spec.names,
                                         spec.nameCount);
                if (a < 0 || b < 0) {
                    throw std::invalid_argument("nova::Cron: range galat hai — '" + expression + "'");
                }
                from = a;
                to = b;
                if (from > to) {
                    throw std::invalid_argument("nova::Cron: range ulta hai (" + std::to_string(from) +
                                                "-" + std::to_string(to) + ") — '" + expression + "'");
                }
            } else {
                const int value = parseValue(base, spec.nameBase, spec.names, spec.nameCount);
                if (value < 0) {
                    throw std::invalid_argument("nova::Cron: '" + base + "' samajh nahi aaya — '" +
                                                expression + "'");
                }
                from = value;
                to = (slash != std::string::npos) ? spec.maxValue : value;   // "5/15" -> 5,20,35...
            }
        }

        if (from < spec.minValue || to > spec.maxValue) {
            throw std::invalid_argument("nova::Cron: " + std::string(spec.name) + " " +
                                        std::to_string(spec.minValue) + "-" +
                                        std::to_string(spec.maxValue) + " ke beech hona chahiye — '" +
                                        expression + "'");
        }
        for (int value = from; value <= to; value += step) {
            out[static_cast<std::size_t>(value)] = true;
        }
    }
}

// dow me 7 ka matlab Sunday (0) bhi hota hai
void foldSunday(std::vector<bool>& weekdays)
{
    if (weekdays.size() > 7 && weekdays[7]) {
        weekdays[0] = true;
        weekdays[7] = false;
    }
}

} // namespace

// ---- parsing ----

Cron Cron::parse(std::string_view expression)
{
    Cron cron;
    if (!tryParse(expression, cron)) {
        throw std::invalid_argument("nova::Cron: galat expression '" + std::string(expression) + "'");
    }
    return cron;
}

bool Cron::tryParse(std::string_view expression, Cron& out)
{
    std::string text = toLowerTrim(expression);
    if (text.empty()) {
        return false;
    }

    // macros
    if (text[0] == '@') {
        if (text == "@yearly" || text == "@annually") {
            text = "0 0 1 1 *";
        } else if (text == "@monthly") {
            text = "0 0 1 * *";
        } else if (text == "@weekly") {
            text = "0 0 * * 0";
        } else if (text == "@daily" || text == "@midnight") {
            text = "0 0 * * *";
        } else if (text == "@hourly") {
            text = "0 * * * *";
        } else {
            return false;
        }
    }

    const std::vector<std::string> parts = splitWhitespace(text);
    if (parts.size() != 5) {
        return false;
    }

    Cron cron;
    cron.minutes_.assign(60, false);
    cron.hours_.assign(24, false);
    cron.days_.assign(32, false);
    cron.months_.assign(13, false);
    cron.weekdays_.assign(8, false);   // 0..7 (7 = Sunday alias)

    const FieldSpec minuteSpec{"minute", 0, 59, nullptr, 0, 0};
    const FieldSpec hourSpec{"hour", 0, 23, nullptr, 0, 0};
    const FieldSpec daySpec{"day-of-month", 1, 31, nullptr, 0, 0};
    const FieldSpec monthSpec{"month", 1, 12, kMonthNames, 12, 1};
    const FieldSpec weekdaySpec{"weekday", 0, 7, kDayNames, 7, 0};

    bool minuteRestricted = false;
    bool hourRestricted = false;
    bool monthRestricted = false;
    try {
        parseField(parts[0], minuteSpec, text, cron.minutes_, minuteRestricted);
        parseField(parts[1], hourSpec, text, cron.hours_, hourRestricted);
        parseField(parts[2], daySpec, text, cron.days_, cron.domRestricted_);
        parseField(parts[3], monthSpec, text, cron.months_, monthRestricted);
        parseField(parts[4], weekdaySpec, text, cron.weekdays_, cron.dowRestricted_);
    } catch (const std::invalid_argument&) {
        return false;
    }

    foldSunday(cron.weekdays_);
    cron.expression_ = text;
    out = cron;
    return true;
}

// ---- matching ----

int Cron::weekdayOf(std::int64_t epochSeconds)
{
    return static_cast<int>(floorMod(floorDiv(epochSeconds, 86400) + 4, 7));   // 1970-01-01 = Thursday
}

std::int64_t Cron::dayStart(std::int64_t epochSeconds)
{
    return floorDiv(epochSeconds, 86400) * 86400;
}

bool Cron::matches(std::int64_t epochSeconds) const
{
    if (expression_.empty()) {
        return false;
    }
    const std::int64_t days = floorDiv(epochSeconds, 86400);
    const std::int64_t secOfDay = epochSeconds - days * 86400;
    const int hour = static_cast<int>(secOfDay / 3600);
    const int minute = static_cast<int>((secOfDay % 3600) / 60);

    int year = 1970;
    int month = 1;
    int day = 1;
    civilFromDays(days, year, month, day);
    const int weekday = static_cast<int>(floorMod(days + 4, 7));

    if (!months_[static_cast<std::size_t>(month)]) {
        return false;
    }
    const bool domOk = days_[static_cast<std::size_t>(day)];
    const bool dowOk = weekdays_[static_cast<std::size_t>(weekday)];
    if (domRestricted_ && dowRestricted_) {
        if (!domOk && !dowOk) {
            return false;
        }
    } else if (domRestricted_) {
        if (!domOk) {
            return false;
        }
    } else if (dowRestricted_) {
        if (!dowOk) {
            return false;
        }
    }
    if (!hours_[static_cast<std::size_t>(hour)]) {
        return false;
    }
    return minutes_[static_cast<std::size_t>(minute)];
}

std::int64_t Cron::next(std::int64_t afterEpoch) const
{
    if (expression_.empty()) {
        return -1;
    }
    // strictly after -> agle minute par align (ceil)
    std::int64_t t = afterEpoch + 1;
    t += (60 - floorMod(t, 60)) % 60;

    for (int iteration = 0; iteration < 400000; ++iteration) {
        const std::int64_t days = floorDiv(t, 86400);
        const std::int64_t secOfDay = t - days * 86400;
        int year = 1970;
        int month = 1;
        int day = 1;
        civilFromDays(days, year, month, day);
        const int weekday = static_cast<int>(floorMod(days + 4, 7));

        if (!months_[static_cast<std::size_t>(month)]) {
            const std::int64_t firstOfNextMonth = days + (daysInMonth(year, month) - day + 1);
            t = firstOfNextMonth * 86400;
            continue;
        }
        const bool domOk = days_[static_cast<std::size_t>(day)];
        const bool dowOk = weekdays_[static_cast<std::size_t>(weekday)];
        bool dayOk = true;
        if (domRestricted_ && dowRestricted_) {
            dayOk = domOk || dowOk;
        } else if (domRestricted_) {
            dayOk = domOk;
        } else if (dowRestricted_) {
            dayOk = dowOk;
        }
        if (!dayOk) {
            t = (days + 1) * 86400;
            continue;
        }
        const int hour = static_cast<int>(secOfDay / 3600);
        if (!hours_[static_cast<std::size_t>(hour)]) {
            t = days * 86400 + static_cast<std::int64_t>(hour + 1) * 3600;
            continue;
        }
        const int minute = static_cast<int>((secOfDay % 3600) / 60);
        if (!minutes_[static_cast<std::size_t>(minute)]) {
            t += 60;
            continue;
        }
        return t;
    }
    return -1;
}

// ---- business days ----

namespace {

bool isBusinessDayOfDayIndex(std::int64_t dayIndex)
{
    const int weekday = static_cast<int>(floorMod(dayIndex + 4, 7));
    return weekday >= 1 && weekday <= 5;   // Mon..Fri
}

bool inHolidays(std::int64_t dayIndex, const std::vector<std::int64_t>& holidays)
{
    for (const std::int64_t holiday : holidays) {
        if (floorDiv(holiday, 86400) == dayIndex) {
            return true;
        }
    }
    return false;
}

} // namespace

bool Cron::isBusinessDay(std::int64_t epochSeconds)
{
    return isBusinessDayOfDayIndex(floorDiv(epochSeconds, 86400));
}

bool Cron::isBusinessDay(std::int64_t epochSeconds, const std::vector<std::int64_t>& holidays)
{
    const std::int64_t dayIndex = floorDiv(epochSeconds, 86400);
    if (!isBusinessDayOfDayIndex(dayIndex)) {
        return false;
    }
    return !inHolidays(dayIndex, holidays);
}

std::int64_t Cron::addBusinessDays(std::int64_t epochSeconds, int days)
{
    static const std::vector<std::int64_t> kNoHolidays;
    return addBusinessDays(epochSeconds, days, kNoHolidays);
}

std::int64_t Cron::addBusinessDays(std::int64_t epochSeconds, int days,
                                   const std::vector<std::int64_t>& holidays)
{
    if (days == 0) {
        return epochSeconds;
    }
    std::int64_t dayIndex = floorDiv(epochSeconds, 86400);
    const std::int64_t timeOfDay = epochSeconds - dayIndex * 86400;
    const int step = days > 0 ? 1 : -1;
    int remaining = days > 0 ? days : -days;
    while (remaining > 0) {
        dayIndex += step;
        if (isBusinessDayOfDayIndex(dayIndex) && !inHolidays(dayIndex, holidays)) {
            --remaining;
        }
    }
    return dayIndex * 86400 + timeOfDay;
}

std::int64_t Cron::nextBusinessDay(std::int64_t epochSeconds)
{
    return addBusinessDays(epochSeconds, 1);
}

int Cron::businessDaysBetween(std::int64_t fromEpoch, std::int64_t toEpoch)
{
    if (toEpoch < fromEpoch) {
        return -businessDaysBetween(toEpoch, fromEpoch);
    }
    const std::int64_t fromDay = floorDiv(fromEpoch, 86400);
    const std::int64_t toDay = floorDiv(toEpoch, 86400);
    int count = 0;
    for (std::int64_t day = fromDay + 1; day <= toDay; ++day) {
        if (isBusinessDayOfDayIndex(day)) {
            ++count;
        }
    }
    return count;
}

} // namespace nova
