#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Timezone — timezone offset (fixed / local / IANA)
//
//  Usage:
//      nova::Timezone utc = nova::Timezone::utc();
//      nova::Timezone ist = nova::Timezone::fixed(330, "IST");   // UTC+5:30
//      nova::Timezone local = nova::Timezone::local();           // system local
//      nova::Timezone iana = nova::Timezone::iana("Asia/Kolkata"); // tzdata se
//
//      iana.offsetSeconds(1700000000);   // us waqt ka offset (DST ke saath)
//      iana.name();                       // "Asia/Kolkata"
//
//      iana.toLocal(epochSeconds);        // epoch + offset
//      iana.toUtc(localSeconds);          // local - offset
//
//  IANA ke liye system ka tzdata (/usr/share/zoneinfo/<name>, TZif format)
//  padha jata hai. Na mile to std::runtime_error.
// ============================================================
class Timezone {
public:
    static Timezone utc();
    static Timezone fixed(int offsetMinutes, const std::string& name = "");
    static Timezone local();
    static Timezone iana(const std::string& name);   // "Asia/Kolkata"

    const std::string& name() const { return name_; }
    int offsetSeconds(std::int64_t epochSeconds) const;
    int offsetMinutes(std::int64_t epochSeconds) const;

    std::int64_t toLocal(std::int64_t epochSeconds) const;
    std::int64_t toUtc(std::int64_t localSeconds) const;

    static std::vector<std::string> availableIana();   // tzdata me kya hai (agar mile)

private:
    struct Transition {
        std::int64_t at = 0;      // epoch seconds (UTC)
        int offsetSeconds = 0;
    };

    std::string name_;
    int fixedOffsetSeconds_ = 0;
    bool hasTransitions_ = false;
    std::vector<Transition> transitions_;

    int offsetAt(std::int64_t epochSeconds) const;
};

} // namespace nova
