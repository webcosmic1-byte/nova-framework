#pragma once

// ============================================================
//  <nova/Signals.hpp> — SIGINT / SIGTERM pakadna aur graceful shutdown
//
//      #include <nova/Signals.hpp>
//
//      nova::Signals::onShutdown([]{ std::cout << "bye\n"; });
//      nova::Signals::install();                     // SIGINT + SIGTERM
//
//      while (!nova::Signals::stopRequested()) {
//          // kaam karo
//      }
//      nova::Signals::runShutdown();                 // callbacks ek hi baar
//
//  Signal handler ke andar sirf ek flag set hota hai (async-signal-safe).
//  Aapke callbacks (std::function) handler me nahi chalte — wo
//  runShutdown() / waitForStop() se chalte hain.
//
//  Windows par SetConsoleCtrlHandler use hota hai (CTRL_C_EVENT,
//  CTRL_BREAK_EVENT, CTRL_CLOSE_EVENT).
// ============================================================

#include <cstddef>
#include <functional>
#include <string>

namespace nova {
namespace Signals {

using Handler = std::function<void(int)>;      // signal number

// ---- install / uninstall ----
// Default: SIGINT + SIGTERM (+ Windows console ctrl events).
bool install(Handler handler = nullptr);
// Ek specific signal ke liye (Windows par sirf console events ke liye useful).
bool installSignal(int signum, Handler handler = nullptr);
// Pehle wale handlers wapas laga do.
void uninstall();
bool installed();

// ---- flag ----
bool stopRequested();            // koi signal aa chuka hai?
int lastSignal();                // 0 = kuch nahi aaya
void requestStop(int signum = 0);  // programmatically flag set karo
void reset();                    // flag + callbacks saaf (tests ke liye)

// ---- shutdown callbacks ----
// Register karo; runShutdown() ek hi baar chalata hai (order = register order).
void onShutdown(std::function<void()> callback);
std::size_t shutdownCallbackCount();
// Sab callbacks ek hi baar chalao. true = is call me chalaye gaye.
bool runShutdown();
bool shutdownRun();              // already chal chuka hai?

// ---- wait ----
// Flag aane tak (ya timeout tak) wait karo; signal number ya 0 = timeout.
// Jab signal aata hai to shutdown callbacks bhi chal jaate hain.
int waitForStop(double timeoutSeconds = -1.0);
bool waitForStopFlag(double timeoutSeconds = -1.0);

// ---- raise ----
bool raise(int signum);          // is process ko signal bhejo (std::raise)

// Naam <-> number (POSIX names; Windows par bhi known names)
int signalNumber(const std::string& name);       // "SIGINT" -> 2, -1 = unknown
std::string signalName(int signum);              // 2 -> "SIGINT", "SIG?" = unknown

} // namespace Signals
} // namespace nova
