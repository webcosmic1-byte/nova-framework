# Signals — SIGINT/SIGTERM aur graceful shutdown

Header: `#include <nova/Signals.hpp>`

Namespace: `nova::Signals`.

```cpp
#include <nova/Signals.hpp>

nova::Signals::onShutdown([]{ std::cout << "bye\n"; });
nova::Signals::install();                     // SIGINT + SIGTERM (+ Windows console ctrl)

while (!nova::Signals::stopRequested()) {
    // kaam karo
}
nova::Signals::runShutdown();                 // callbacks ek hi baar
```

Signal handler ke andar **sirf ek flag** set hota hai (async-signal-safe:
`volatile sig_atomic_t` + `std::atomic`). Aapke callbacks (`std::function`)
handler me nahi chalte — wo `runShutdown()` / `waitForStop()` se chalte hain.
Isliye handler ke andar koi allocation/lock nahi hota.

## Functions

| Function | Kya karta hai |
|---|---|
| `install(handler = nullptr)` | SIGINT + SIGTERM (Windows: `SetConsoleCtrlHandler` bhi) |
| `installSignal(signum, handler = nullptr)` | ek specific signal |
| `uninstall()` | purane handlers wapas (`SIG_DFL`) |
| `installed()` | handler laga hai? |
| `stopRequested()` | koi signal aa chuka hai? |
| `lastSignal()` | signal number, `0` = kuch nahi |
| `requestStop(signum = 0)` | programmatically flag set |
| `reset()` | flag + callbacks saaf (tests ke liye) |
| `onShutdown(callback)` | shutdown callback register (order = register order) |
| `shutdownCallbackCount()` | kitne callbacks hain |
| `runShutdown()` | callbacks ek hi baar chalao; `true` = is call me chale |
| `shutdownRun()` | pehle chal chuka hai? |
| `waitForStop(timeoutSeconds = -1)` | flag aane tak wait; signal number ya `0` = timeout. Signal aane par callbacks bhi chala deta hai |
| `waitForStopFlag(timeoutSeconds = -1)` | sirf flag par wait (`bool`) |
| `raise(signum)` | is process ko signal bhejo (`std::raise`) |
| `signalNumber("SIGINT")` | naam -> number (`-1` = unknown) |
| `signalName(2)` | `"SIGINT"`, unknown -> `"SIG?"` |

`timeoutSeconds = -1` ka matlab hai "hamesha wait karo"; `0` = turant check.

## Example — server ka graceful shutdown

```cpp
nova::Signals::install();
nova::Signals::onShutdown([&server]{
    server.stop();          // sockets band, in-flight requests nipat jaayein
});

const int signum = nova::Signals::waitForStop(-1.0);   // SIGINT/SIGTERM par wapas
std::cout << "signal " << nova::Signals::signalName(signum) << "\n";
```

> Note: HTTP server ke liye `nova::Http::GracefulShutdown` (dekho
> [http.md](http.md)) pehle se hai — wo in signals par `Server::stop()`
> call karta hai. `nova::Signals` aam programs ke liye hai.

## Windows

`SetConsoleCtrlHandler` se `CTRL_C_EVENT`, `CTRL_BREAK_EVENT`,
`CTRL_CLOSE_EVENT`, `CTRL_SHUTDOWN_EVENT` pakde jaate hain; `lastSignal()` me
`2` (SIGINT jaisa) set hota hai.
