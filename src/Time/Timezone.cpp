// ============================================================
//  nova::Timezone — implementation (fixed + local + IANA TZif)
// ============================================================

#include <nova/Time/Timezone.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <iterator>
#include <stdexcept>

#if !defined(_WIN32)
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace nova {

namespace {

std::int32_t readBigEndian32(const std::string& data, std::size_t pos)
{
    const std::uint32_t v = (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos])) << 24) |
                            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 1])) << 16) |
                            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 2])) << 8) |
                            static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[pos + 3]));
    return static_cast<std::int32_t>(v);
}

std::int64_t readBigEndian64(const std::string& data, std::size_t pos)
{
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | static_cast<std::uint8_t>(data[pos + static_cast<std::size_t>(i)]);
    return static_cast<std::int64_t>(v);
}

std::string tzDataDir()
{
    const char* env = std::getenv("TZDIR");
    if (env != nullptr && *env != '\0') return std::string(env);
    return "/usr/share/zoneinfo";
}

} // namespace

Timezone Timezone::utc() { return fixed(0, "UTC"); }

Timezone Timezone::fixed(int offsetMinutes, const std::string& name)
{
    Timezone tz;
    if (name.empty()) {
        const int absMin = offsetMinutes < 0 ? -offsetMinutes : offsetMinutes;
        std::string n = std::string("UTC") + (offsetMinutes < 0 ? "-" : "+") + std::to_string(absMin / 60);
        if (absMin % 60 != 0) {
            const int mm = absMin % 60;
            n += ":" + (mm < 10 ? std::string("0") : std::string()) + std::to_string(mm);
        }
        tz.name_ = n;
    } else {
        tz.name_ = name;
    }
    tz.fixedOffsetSeconds_ = offsetMinutes * 60;
    return tz;
}

Timezone Timezone::local()
{
    Timezone tz;
    tz.name_ = "local";
    tz.fixedOffsetSeconds_ = 0;
    tz.hasTransitions_ = true;   // local = system ke hisaab se
    return tz;
}

Timezone Timezone::iana(const std::string& name)
{
    // path traversal se bachao: sirf relative IANA naam allowed
    if (name.empty() || name.front() == '/' || name.find("..") != std::string::npos ||
        name.find('\\') != std::string::npos || name.find('\0') != std::string::npos) {
        throw std::runtime_error("Timezone::iana: galat zone naam: " + name);
    }
    const std::string path = tzDataDir() + "/" + name;
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Timezone::iana: tzdata nahi mila: " + name);

    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (data.size() < 44 || data.compare(0, 4, "TZif") != 0) {
        throw std::runtime_error("Timezone::iana: galat TZif file: " + name);
    }

    Timezone tz;
    tz.name_ = name;

    // header: magic(4) version(1) reserved(15) then 6 counts (4 bytes each, big-endian)
    std::size_t pos = 20;
    std::uint32_t isGmtCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
    std::uint32_t isStdCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
    std::uint32_t leapCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
    std::uint32_t timeCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
    std::uint32_t typeCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
    std::uint32_t charCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;

    bool use64 = false;

    // TZif v2/v3: pehla (32-bit) block skip karke dusra (64-bit) block padho
    if (data.size() > 4 && (data[4] == '2' || data[4] == '3' || data[4] == '4')) {
        const std::size_t v1Size = static_cast<std::size_t>(timeCnt) * 4 + timeCnt + static_cast<std::size_t>(typeCnt) * 6 +
                                   charCnt + static_cast<std::size_t>(leapCnt) * 8 + isStdCnt + isGmtCnt;
        const std::size_t secondHeader = pos + v1Size;
        if (secondHeader + 44 <= data.size() && data.compare(secondHeader, 4, "TZif") == 0) {
            pos = secondHeader + 20;
            isGmtCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
            isStdCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
            leapCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
            timeCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
            typeCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
            charCnt = static_cast<std::uint32_t>(readBigEndian32(data, pos)); pos += 4;
            use64 = true;
        }
    }

    const std::size_t timeSize = use64 ? 8 : 4;
    if (pos + static_cast<std::size_t>(timeCnt) * timeSize + timeCnt + static_cast<std::size_t>(typeCnt) * 6 > data.size()) {
        throw std::runtime_error("Timezone::iana: TZif data adhura: " + name);
    }

    std::vector<std::int64_t> times(timeCnt);
    for (std::uint32_t i = 0; i < timeCnt; ++i) {
        times[i] = use64 ? readBigEndian64(data, pos) : static_cast<std::int64_t>(readBigEndian32(data, pos));
        pos += timeSize;
    }

    std::vector<std::uint8_t> typeIndex(timeCnt);
    for (std::uint32_t i = 0; i < timeCnt; ++i) typeIndex[i] = static_cast<std::uint8_t>(data[pos++]);

    std::vector<int> typeOffset(typeCnt, 0);
    for (std::uint32_t i = 0; i < typeCnt; ++i) {
        typeOffset[i] = readBigEndian32(data, pos);   // gmtoff
        pos += 6;                                     // gmtoff(4) + isdst(1) + abbrind(1)
    }

    for (std::uint32_t i = 0; i < timeCnt; ++i) {
        if (typeIndex[i] >= typeCnt) {
            throw std::runtime_error("Timezone::iana: galat TZif type index: " + name);
        }
    }

    tz.transitions_.reserve(timeCnt + 1);
    for (std::uint32_t i = 0; i < timeCnt; ++i) {
        tz.transitions_.push_back(Transition{times[i], typeOffset[typeIndex[i]]});
    }

    // pehla offset (pehle transition se pehle)
    if (typeCnt > 0) tz.fixedOffsetSeconds_ = typeOffset[0];
    tz.hasTransitions_ = !tz.transitions_.empty();
    return tz;
}

int Timezone::offsetAt(std::int64_t epochSeconds) const
{
    if (name_ == "local") {
        const std::time_t t = static_cast<std::time_t>(epochSeconds);
        std::tm local{};
#if defined(_WIN32)
        localtime_s(&local, &t);
        // Windows ke tm me tm_gmtoff nahi hota — local wall-clock ko UTC maan kar
        // epoch nikaalo, aur usse farq lo
        const std::time_t asUtc = _mkgmtime(&local);
        return static_cast<int>(static_cast<long long>(asUtc) - static_cast<long long>(t));
#else
        localtime_r(&t, &local);
        return static_cast<int>(local.tm_gmtoff);
#endif
    }

    if (!hasTransitions_) return fixedOffsetSeconds_;

    int offset = fixedOffsetSeconds_;
    for (const auto& t : transitions_) {
        if (t.at <= epochSeconds) offset = t.offsetSeconds;
        else break;
    }
    return offset;
}

int Timezone::offsetSeconds(std::int64_t epochSeconds) const { return offsetAt(epochSeconds); }

int Timezone::offsetMinutes(std::int64_t epochSeconds) const { return offsetAt(epochSeconds) / 60; }

std::int64_t Timezone::toLocal(std::int64_t epochSeconds) const { return epochSeconds + offsetAt(epochSeconds); }

std::int64_t Timezone::toUtc(std::int64_t localSeconds) const
{
    if (!hasTransitions_ || name_ == "local") return localSeconds - offsetAt(localSeconds - fixedOffsetSeconds_);
    // DST boundary par ek guess galat ho sakta hai — fixed point tak iterate karo
    int offset = offsetAt(localSeconds - fixedOffsetSeconds_);
    for (int i = 0; i < 3; ++i) {
        const int next = offsetAt(localSeconds - offset);
        if (next == offset) break;
        offset = next;
    }
    return localSeconds - offset;
}

std::vector<std::string> Timezone::availableIana()
{
    std::vector<std::string> names;
#if !defined(_WIN32)
    std::function<void(const std::string&, const std::string&)> walk = [&](const std::string& dirPath, const std::string& prefix) {
        DIR* dir = opendir(dirPath.c_str());
        if (dir == nullptr) return;
        while (dirent* entry = readdir(dir)) {
            const std::string name = entry->d_name;
            if (name == "." || name == ".." || name == "posix" || name == "right" || name == "leapseconds" ||
                name == "iso3166.tab" || name == "zone.tab" || name == "zone1970.tab" || name == "tzdata.zi") {
                continue;
            }
            const std::string full = dirPath + "/" + name;
            const std::string rel = prefix.empty() ? name : prefix + "/" + name;
            struct stat st {};
            if (::stat(full.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) {
                walk(full, rel);
                continue;
            }
            if (!S_ISREG(st.st_mode)) continue;
            // sirf asli TZif files (magic "TZif")
            std::ifstream in(full, std::ios::binary);
            char magic[4] = {};
            in.read(magic, 4);
            if (in.gcount() == 4 && std::memcmp(magic, "TZif", 4) == 0) names.push_back(rel);
        }
        closedir(dir);
    };
    walk(tzDataDir(), "");
    std::sort(names.begin(), names.end());
#endif
    return names;
}

} // namespace nova
