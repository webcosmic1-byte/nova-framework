#include <nova/SystemInfo.hpp>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <unistd.h>
extern char** environ;
#endif

namespace nova {
namespace SystemInfo {

namespace {

std::string trim(const std::string& s)
{
    std::size_t a = 0;
    std::size_t b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) {
        ++a;
    }
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) {
        --b;
    }
    return s.substr(a, b - a);
}

#if !defined(_WIN32)
// "MemTotal:       16301088 kB" -> value kB me
std::uint64_t procKbValue(const std::string& line)
{
    std::size_t colon = line.find(':');
    if (colon == std::string::npos) {
        return 0;
    }
    std::istringstream in(line.substr(colon + 1));
    std::uint64_t value = 0;
    in >> value;
    return value;
}

std::string procValueText(const std::string& line)
{
    std::size_t colon = line.find(':');
    if (colon == std::string::npos) {
        return "";
    }
    return trim(line.substr(colon + 1));
}
#endif

} // namespace

// ------------------------------------------------------------
//  OS
// ------------------------------------------------------------

OsInfo os()
{
    OsInfo info;
    info.name = "Unknown";
    info.arch = "unknown";
#if defined(_WIN32)
    info.name = "Windows";
    // GetVersionExA deprecated hai par ABI stable hai; GetVersionEx se major/minor milte hain.
    OSVERSIONINFOA version;
    std::memset(&version, 0, sizeof version);
    version.dwOSVersionInfoSize = sizeof version;
    if (GetVersionExA(&version)) {
        info.version = std::to_string(version.dwMajorVersion) + "." + std::to_string(version.dwMinorVersion) +
                       "." + std::to_string(version.dwBuildNumber);
    } else {
        info.version = "";
    }
    info.kernel = info.version;
    SYSTEM_INFO sysInfo;
    std::memset(&sysInfo, 0, sizeof sysInfo);
    GetNativeSystemInfo(&sysInfo);
    switch (sysInfo.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_AMD64: info.arch = "x86_64"; break;
        case PROCESSOR_ARCHITECTURE_INTEL: info.arch = "x86"; break;
#if defined(PROCESSOR_ARCHITECTURE_ARM64)
        case PROCESSOR_ARCHITECTURE_ARM64: info.arch = "arm64"; break;
#endif
        case PROCESSOR_ARCHITECTURE_ARM:   info.arch = "arm"; break;
        default:                           info.arch = "unknown"; break;
    }
#else
    struct utsname uts;
    if (uname(&uts) == 0) {
        info.name = uts.sysname;          // "Linux" / "Darwin" / "FreeBSD"
        info.version = uts.release;
        info.kernel = uts.release;
        info.arch = uts.machine;
    }
    if (info.name == "Darwin") {
        info.name = "macOS";
    }
#endif
    return info;
}

std::string osName() { return os().name; }
std::string osVersion() { return os().version; }
std::string arch() { return os().arch; }

std::string hostname()
{
#if defined(_WIN32)
    char buffer[256];
    DWORD size = static_cast<DWORD>(sizeof buffer);
    if (GetComputerNameA(buffer, &size) && size > 0) {
        return std::string(buffer, size);
    }
    return "";
#else
    char buffer[256];
    std::memset(buffer, 0, sizeof buffer);
    if (gethostname(buffer, sizeof buffer - 1) == 0) {
        return std::string(buffer);
    }
    return "";
#endif
}

// ------------------------------------------------------------
//  User
// ------------------------------------------------------------

UserInfo user()
{
    UserInfo info;
#if defined(_WIN32)
    info.name = env("USERNAME", "");
    const std::string drive = env("HOMEDRIVE", "");
    const std::string path = env("HOMEPATH", "");
    info.home = drive + path;
    if (info.home.empty()) {
        info.home = env("USERPROFILE", "");
    }
#else
    info.name = env("USER", "");
    if (info.name.empty()) {
        info.name = env("LOGNAME", "");
    }
    info.home = env("HOME", "");
#endif
    return info;
}

std::string username() { return user().name; }
std::string homeDir() { return user().home; }

// ------------------------------------------------------------
//  CPU
// ------------------------------------------------------------

int cpuCount()
{
    unsigned int hw = std::thread::hardware_concurrency();
#if !defined(_WIN32)
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n > 0) {
        return static_cast<int>(n);
    }
#endif
    if (hw > 0) {
        return static_cast<int>(hw);
    }
    return 1;
}

CpuInfo cpu()
{
    CpuInfo info;
    info.logicalCores = cpuCount();
#if defined(_WIN32)
    SYSTEM_INFO sysInfo;
    std::memset(&sysInfo, 0, sizeof sysInfo);
    GetNativeSystemInfo(&sysInfo);
    if (sysInfo.dwNumberOfProcessors > 0) {
        info.logicalCores = static_cast<int>(sysInfo.dwNumberOfProcessors);
    }
    info.physicalCores = static_cast<int>(sysInfo.dwNumberOfProcessors);
    // Model ka naam registry se (best effort).
    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
                      "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key) ==
        ERROR_SUCCESS) {
        char buffer[256];
        DWORD size = static_cast<DWORD>(sizeof buffer);
        DWORD type = 0;
        if (RegQueryValueExA(key, "ProcessorNameString", nullptr, &type,
                             reinterpret_cast<LPBYTE>(buffer), &size) == ERROR_SUCCESS && size > 0) {
            info.model = trim(std::string(buffer, size > 0 ? size - 1 : 0));
        }
        size = static_cast<DWORD>(sizeof buffer);
        if (RegQueryValueExA(key, "VendorIdentifier", nullptr, &type,
                             reinterpret_cast<LPBYTE>(buffer), &size) == ERROR_SUCCESS && size > 0) {
            info.vendor = trim(std::string(buffer, size > 0 ? size - 1 : 0));
        }
        size = static_cast<DWORD>(sizeof buffer);
        if (RegQueryValueExA(key, "~MHz", nullptr, &type,
                             reinterpret_cast<LPBYTE>(buffer), &size) == ERROR_SUCCESS &&
            size >= sizeof(DWORD)) {
            DWORD mhz = 0;
            std::memcpy(&mhz, buffer, sizeof mhz);
            info.mhz = static_cast<double>(mhz);
        }
        RegCloseKey(key);
    }
#else
    std::ifstream file("/proc/cpuinfo");
    std::string line;
    while (std::getline(file, line)) {
        if (info.model.empty() && line.compare(0, 10, "model name") == 0) {
            info.model = procValueText(line);           // "model name" pehle — "model" sirf number hai
        } else if (info.model.empty() && line.compare(0, 5, "model") == 0 &&
                   line.compare(0, 10, "model name") != 0) {
            info.model = procValueText(line);
        } else if (info.vendor.empty() && line.compare(0, 6, "vendor") == 0) {
            info.vendor = procValueText(line);
        } else if (info.mhz <= 0.0 && line.compare(0, 7, "cpu MHz") == 0) {
            const std::string text = procValueText(line);
            info.mhz = std::atof(text.c_str());
        } else if (line.compare(0, 9, "processor") == 0) {
            info.logicalCores = info.logicalCores < 1 ? 1 : info.logicalCores;
        }
    }
    // physical cores: "core id" unique per physical core (har package ke andar)
    {
        std::ifstream again("/proc/cpuinfo");
        std::vector<std::string> coreIds;
        std::string physicalId = "0";
        std::string coreId;
        while (std::getline(again, line)) {
            if (line.compare(0, 10, "physical id") == 0) {
                physicalId = procValueText(line);
            } else if (line.compare(0, 7, "core id") == 0) {
                coreId = procValueText(line);
            } else if (line.empty() && !coreId.empty()) {
                coreIds.push_back(physicalId + ":" + coreId);
                coreId.clear();
            }
        }
        if (!coreId.empty()) {
            coreIds.push_back(physicalId + ":" + coreId);
        }
        std::size_t unique = 0;
        for (std::size_t i = 0; i < coreIds.size(); ++i) {
            bool seen = false;
            for (std::size_t j = 0; j < i; ++j) {
                if (coreIds[j] == coreIds[i]) {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                ++unique;
            }
        }
        if (unique > 0) {
            info.physicalCores = static_cast<int>(unique);
        }
    }
    if (info.physicalCores == 0) {
        info.physicalCores = info.logicalCores;
    }
#endif
    if (info.logicalCores < 1) {
        info.logicalCores = 1;
    }
    return info;
}

// ------------------------------------------------------------
//  Memory / uptime / disk
// ------------------------------------------------------------

MemoryInfo memory()
{
    MemoryInfo info;
#if defined(_WIN32)
    MEMORYSTATUSEX status;
    std::memset(&status, 0, sizeof status);
    status.dwLength = sizeof status;
    if (GlobalMemoryStatusEx(&status)) {
        info.totalBytes = static_cast<std::uint64_t>(status.ullTotalPhys);
        info.availableBytes = static_cast<std::uint64_t>(status.ullAvailPhys);
        info.freeBytes = static_cast<std::uint64_t>(status.ullAvailPhys);
        info.totalSwapBytes = static_cast<std::uint64_t>(status.ullTotalPageFile);
        info.freeSwapBytes = static_cast<std::uint64_t>(status.ullAvailPageFile);
    }
#else
    std::ifstream file("/proc/meminfo");
    std::string line;
    std::uint64_t buffers = 0;
    std::uint64_t cached = 0;
    while (std::getline(file, line)) {
        const std::uint64_t kb = procKbValue(line);
        if (line.compare(0, 8, "MemTotal") == 0) {
            info.totalBytes = kb * 1024ULL;
        } else if (line.compare(0, 12, "MemAvailable") == 0) {
            info.availableBytes = kb * 1024ULL;
        } else if (line.compare(0, 7, "MemFree") == 0) {
            info.freeBytes = kb * 1024ULL;
        } else if (line.compare(0, 8, "Buffers:") == 0) {
            buffers = kb * 1024ULL;
        } else if (line.compare(0, 7, "Cached:") == 0) {
            cached = kb * 1024ULL;
        } else if (line.compare(0, 9, "SwapTotal") == 0) {
            info.totalSwapBytes = kb * 1024ULL;
        } else if (line.compare(0, 8, "SwapFree") == 0) {
            info.freeSwapBytes = kb * 1024ULL;
        }
    }
    if (info.availableBytes == 0 && info.freeBytes > 0) {
        info.availableBytes = info.freeBytes + buffers + cached;
    }
    if (info.totalBytes == 0) {
        // /proc na ho (macOS) — sysconf se total pages
        long pages = sysconf(_SC_PHYS_PAGES);
        long pageSize = sysconf(_SC_PAGESIZE);
        if (pages > 0 && pageSize > 0) {
            info.totalBytes = static_cast<std::uint64_t>(pages) * static_cast<std::uint64_t>(pageSize);
        }
        long availPages = sysconf(_SC_AVPHYS_PAGES);
        if (availPages > 0 && pageSize > 0) {
            info.availableBytes = static_cast<std::uint64_t>(availPages) * static_cast<std::uint64_t>(pageSize);
            info.freeBytes = info.availableBytes;
        }
    }
#endif
    return info;
}

double uptimeSeconds()
{
#if defined(_WIN32)
    return static_cast<double>(GetTickCount64()) / 1000.0;
#else
    std::ifstream file("/proc/uptime");
    double seconds = 0.0;
    if (file >> seconds) {
        return seconds;
    }
    return 0.0;
#endif
}

DiskInfo disk(const std::string& path)
{
    DiskInfo info;
    std::string target = path;
#if defined(_WIN32)
    if (target.empty()) {
        target = "C:\\";
    }
    ULARGE_INTEGER freeBytes;
    ULARGE_INTEGER totalBytes;
    ULARGE_INTEGER totalFree;
    std::memset(&freeBytes, 0, sizeof freeBytes);
    std::memset(&totalBytes, 0, sizeof totalBytes);
    std::memset(&totalFree, 0, sizeof totalFree);
    if (GetDiskFreeSpaceExA(target.c_str(), &freeBytes, &totalBytes, &totalFree)) {
        info.path = target;
        info.totalBytes = static_cast<std::uint64_t>(totalBytes.QuadPart);
        info.availableBytes = static_cast<std::uint64_t>(freeBytes.QuadPart);
        info.freeBytes = static_cast<std::uint64_t>(totalFree.QuadPart);
        info.ok = true;
    } else {
        info.path = target;
        info.ok = false;
    }
#else
    if (target.empty()) {
        target = "/";
    }
    struct statvfs stats;
    std::memset(&stats, 0, sizeof stats);
    if (statvfs(target.c_str(), &stats) == 0) {
        const std::uint64_t blockSize = static_cast<std::uint64_t>(stats.f_frsize ? stats.f_frsize : stats.f_bsize);
        info.path = target;
        info.totalBytes = static_cast<std::uint64_t>(stats.f_blocks) * blockSize;
        info.freeBytes = static_cast<std::uint64_t>(stats.f_bfree) * blockSize;
        info.availableBytes = static_cast<std::uint64_t>(stats.f_bavail) * blockSize;
        info.ok = true;
    } else {
        info.path = target;
        info.ok = false;
    }
#endif
    return info;
}

// ------------------------------------------------------------
//  Env
// ------------------------------------------------------------

std::string env(const std::string& name, const std::string& fallback)
{
    if (name.empty()) {
        return fallback;
    }
    const char* value = std::getenv(name.c_str());
    if (value == nullptr) {
        return fallback;
    }
    return std::string(value);
}

bool hasEnv(const std::string& name)
{
    if (name.empty()) {
        return false;
    }
    return std::getenv(name.c_str()) != nullptr;
}

bool setEnv(const std::string& name, const std::string& value)
{
    if (name.empty()) {
        return false;
    }
#if defined(_WIN32)
    return _putenv_s(name.c_str(), value.c_str()) == 0;
#else
    return setenv(name.c_str(), value.c_str(), 1) == 0;
#endif
}

bool unsetEnv(const std::string& name)
{
    if (name.empty()) {
        return false;
    }
#if defined(_WIN32)
    return _putenv_s(name.c_str(), "") == 0;
#else
    return unsetenv(name.c_str()) == 0;
#endif
}

std::map<std::string, std::string> environment()
{
    std::map<std::string, std::string> out;
#if defined(_WIN32)
    LPCH block = GetEnvironmentStringsA();
    if (block == nullptr) {
        return out;
    }
    const char* p = block;
    while (*p != '\0') {
        const std::string entry(p);
        const std::size_t eq = entry.find('=');
        if (eq != std::string::npos && eq > 0) {
            out[entry.substr(0, eq)] = entry.substr(eq + 1);
        }
        p += entry.size() + 1;
    }
    FreeEnvironmentStringsA(block);
#else
    if (environ == nullptr) {
        return out;
    }
    for (char** p = environ; *p != nullptr; ++p) {
        const std::string entry(*p);
        const std::size_t eq = entry.find('=');
        if (eq != std::string::npos && eq > 0) {
            out[entry.substr(0, eq)] = entry.substr(eq + 1);
        }
    }
#endif
    return out;
}

// ------------------------------------------------------------
//  Formatting
// ------------------------------------------------------------

std::string humanBytes(std::uint64_t bytes)
{
    const char* units[] = {"B", "KB", "MB", "GB", "TB", "PB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 5) {
        value /= 1024.0;
        ++unit;
    }
    char buffer[48];
    if (unit == 0) {
        std::snprintf(buffer, sizeof buffer, "%.0f %s", value, units[unit]);
    } else if (value >= 100.0) {
        std::snprintf(buffer, sizeof buffer, "%.0f %s", value, units[unit]);
    } else {
        std::snprintf(buffer, sizeof buffer, "%.1f %s", value, units[unit]);
    }
    return std::string(buffer);
}

std::string humanDuration(double seconds)
{
    if (seconds < 0) {
        seconds = 0;
    }
    long total = static_cast<long>(seconds);
    const long days = total / 86400;
    total %= 86400;
    const long hours = total / 3600;
    total %= 3600;
    const long minutes = total / 60;
    const long secs = total % 60;

    std::string out;
    if (days > 0) {
        out += std::to_string(days) + "d ";
    }
    if (hours > 0 || days > 0) {
        out += std::to_string(hours) + "h ";
    }
    if (minutes > 0 || hours > 0 || days > 0) {
        out += std::to_string(minutes) + "m ";
    }
    out += std::to_string(secs) + "s";
    return out;
}

std::string summary()
{
    const OsInfo osInfo = os();
    const CpuInfo cpuInfo = cpu();
    const MemoryInfo mem = memory();
    const DiskInfo rootDisk = disk();

    std::ostringstream out;
    out << "OS      : " << osInfo.name << " " << osInfo.version << " (" << osInfo.arch << ")\n";
    out << "Host    : " << hostname() << "\n";
    out << "User    : " << username() << "  home=" << homeDir() << "\n";
    out << "CPU     : " << cpuInfo.model << " [" << cpuInfo.logicalCores << " logical / "
        << cpuInfo.physicalCores << " physical]\n";
    out << "Memory  : " << humanBytes(mem.totalBytes) << " total, " << humanBytes(mem.availableBytes)
        << " available\n";
    out << "Uptime  : " << humanDuration(uptimeSeconds()) << "\n";
    out << "Disk(" << rootDisk.path << "): " << humanBytes(rootDisk.availableBytes) << " free of "
        << humanBytes(rootDisk.totalBytes) << "\n";
    return out.str();
}

} // namespace SystemInfo
} // namespace nova
