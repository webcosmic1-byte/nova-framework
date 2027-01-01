# SystemInfo — OS, CPU, RAM, disk, env

Header: `#include <nova/SystemInfo.hpp>`

Namespace: `nova::SystemInfo`. Har getter **safe** hai: kuch na mila to
`0` / `""` / `false` — kabhi exception nahi.

```cpp
#include <nova/SystemInfo.hpp>

std::cout << nova::SystemInfo::osName() << " " << nova::SystemInfo::arch() << "\n";
auto mem = nova::SystemInfo::memory();
std::cout << nova::SystemInfo::humanBytes(mem.availableBytes) << " free\n";
std::cout << nova::SystemInfo::summary();
```

## Structs

| Struct | Fields |
|---|---|
| `OsInfo` | `name` ("Linux"/"Windows"/"macOS"), `version`, `arch`, `kernel` |
| `CpuInfo` | `model`, `vendor`, `physicalCores`, `logicalCores`, `mhz` |
| `MemoryInfo` | `totalBytes`, `availableBytes`, `freeBytes`, `totalSwapBytes`, `freeSwapBytes` |
| `DiskInfo` | `path`, `totalBytes`, `freeBytes`, `availableBytes`, `ok` |
| `UserInfo` | `name`, `home` |

## Functions

| Function | Kya deta hai |
|---|---|
| `os()` / `osName()` / `osVersion()` / `arch()` | OS info (`uname` / `GetVersionExA` + `GetNativeSystemInfo`) |
| `hostname()` | machine ka naam (`gethostname` / `GetComputerNameA`) |
| `user()` / `username()` / `homeDir()` | `USER`/`USERNAME`, `HOME`/`USERPROFILE` |
| `cpu()` / `cpuCount()` | model, cores, MHz (`/proc/cpuinfo` + registry / `GetSystemInfo`) |
| `memory()` | `/proc/meminfo` (MemTotal/MemAvailable/Swap) / `GlobalMemoryStatusEx` |
| `uptimeSeconds()` | `/proc/uptime` / `GetTickCount64` |
| `disk(path = "")` | `statvfs` / `GetDiskFreeSpaceExA`; `""` = root (`/` ya `C:\`) |
| `env(name, fallback = "")` / `hasEnv(name)` | env var padho |
| `setEnv(name, value)` / `unsetEnv(name)` | env var likho/hatao (`setenv` / `_putenv_s`) |
| `environment()` | saare env vars ka `map<string,string>` |
| `humanBytes(n)` | `"1.5 KB"`, `"2.0 GB"` (B/KB/MB/GB/TB/PB) |
| `humanDuration(seconds)` | `"3d 4h 5m 6s"` |
| `summary()` | multi-line text (OS, host, user, CPU, memory, uptime, disk) |

## Platform notes

| | POSIX | Windows |
|---|---|---|
| OS | `uname` | `GetVersionExA` + `GetNativeSystemInfo` |
| CPU | `/proc/cpuinfo` (model, vendor, MHz, physical cores) | registry `CentralProcessor\0` |
| RAM | `/proc/meminfo`, fallback `sysconf(_SC_PHYS_PAGES)` | `GlobalMemoryStatusEx` |
| Uptime | `/proc/uptime` | `GetTickCount64` |
| Disk | `statvfs` | `GetDiskFreeSpaceExA` |
| Host | `gethostname` | `GetComputerNameA` |

`disk("/koi/galat/path")` par `ok == false` aur baaki fields `0` — throw nahi.

```cpp
if (auto d = nova::SystemInfo::disk("/"); d.ok) {
    std::cout << nova::SystemInfo::humanBytes(d.availableBytes) << " free\n";
}
```
