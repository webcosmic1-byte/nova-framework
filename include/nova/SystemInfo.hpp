#pragma once

// ============================================================
//  <nova/SystemInfo.hpp> — machine ka bhoogol (OS, CPU, RAM, disk, env)
//
//      #include <nova/SystemInfo.hpp>
//
//      std::cout << nova::SystemInfo::osName() << " " << nova::SystemInfo::arch() << "\n";
//      auto mem = nova::SystemInfo::memory();
//      std::cout << nova::SystemInfo::humanBytes(mem.availableBytes) << " free\n";
//      std::cout << nova::SystemInfo::summary() << "\n";
//
//  Sab getters safe hain: kuch na mila to 0 / "" / false — kabhi throw nahi.
//
//  POSIX: /proc/meminfo, /proc/cpuinfo, /proc/uptime, uname, sysconf,
//         statvfs, gethostname.
//  Windows: GlobalMemoryStatusEx, GetSystemInfo, GetTickCount64,
//           GetDiskFreeSpaceExA, GetVersionExA, GetComputerNameA.
// ============================================================

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nova {
namespace SystemInfo {

struct OsInfo {
    std::string name;        // "Linux", "Windows", "macOS", "Unknown"
    std::string version;     // kernel release / Windows version
    std::string arch;        // "x86_64", "arm64", "x86", ...
    std::string kernel;      // uname -r jaisa; Windows par bhi version string
};

struct CpuInfo {
    std::string model;       // "Intel(R) Xeon(R) ..." (khaali ho sakta hai)
    std::string vendor;      // "GenuineIntel" (khaali ho sakta hai)
    int physicalCores = 0;   // 0 = pata nahi
    int logicalCores = 0;    // hardware_concurrency / sysconf
    double mhz = 0.0;        // 0 = pata nahi
};

struct MemoryInfo {
    std::uint64_t totalBytes = 0;
    std::uint64_t availableBytes = 0;   // Linux "MemAvailable" (fallback: free + buffers + cached)
    std::uint64_t freeBytes = 0;
    std::uint64_t totalSwapBytes = 0;
    std::uint64_t freeSwapBytes = 0;
};

struct DiskInfo {
    std::string path;
    std::uint64_t totalBytes = 0;
    std::uint64_t freeBytes = 0;        // filesystem ke hisaab se free
    std::uint64_t availableBytes = 0;   // non-root user ke liye available
    bool ok = false;                    // false = path nahi mila
};

struct UserInfo {
    std::string name;
    std::string home;
};

// ---- OS / CPU ----
OsInfo os();
std::string osName();            // "Linux" | "Windows" | "macOS" | "Unknown"
std::string osVersion();
std::string arch();
std::string hostname();

// ---- user ----
UserInfo user();
std::string username();
std::string homeDir();

// ---- CPU ----
CpuInfo cpu();
int cpuCount();                  // logical cores (>= 1)

// ---- memory / uptime / disk ----
MemoryInfo memory();
double uptimeSeconds();          // 0 = pata nahi
DiskInfo disk(const std::string& path = "");   // "" = root ("/" ya "C:\\")

// ---- env ----
std::string env(const std::string& name, const std::string& fallback = "");
bool hasEnv(const std::string& name);
bool setEnv(const std::string& name, const std::string& value);
bool unsetEnv(const std::string& name);
std::map<std::string, std::string> environment();

// ---- misc ----
std::string humanBytes(std::uint64_t bytes);          // "1.5 GB"
std::string humanDuration(double seconds);            // "3d 4h 5m"
std::string summary();                                // multi-line text

} // namespace SystemInfo
} // namespace nova
