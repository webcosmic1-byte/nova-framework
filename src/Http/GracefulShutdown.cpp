// ============================================================
//  nova::Http::GracefulShutdown — implementation
//
//  POSIX: sigaction(SIGINT/SIGTERM) -> handler -> server->stop()
//  Windows: SetConsoleCtrlHandler -> handler -> server->stop()
//  Handler me sirf atomic flag + stop() (atomic store + listen fd
//  shutdown) — ye dono practically async-signal-safe hain.
// ============================================================

#include <nova/Http/Signals.hpp>
#include <nova/Http/Server.hpp>

#include <atomic>
#include <chrono>
#include <thread>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <csignal>
#endif

namespace nova {
namespace Http {

namespace {

std::atomic<bool> g_triggered{false};
Server* g_server = nullptr;
bool g_installed = false;

#if !defined(_WIN32)
struct sigaction g_oldInt;
struct sigaction g_oldTerm;

void signalHandler(int)
{
    g_triggered.store(true);
    if (g_server != nullptr) g_server->stop();
}
#else
BOOL WINAPI consoleHandler(DWORD event)
{
    if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT || event == CTRL_CLOSE_EVENT) {
        g_triggered.store(true);
        if (g_server != nullptr) g_server->stop();
        return TRUE;
    }
    return FALSE;
}
#endif

} // namespace

bool GracefulShutdown::install(Server* server)
{
    g_server = server;
    g_triggered.store(false);
    if (g_installed) return true;

#if defined(_WIN32)
    g_installed = ::SetConsoleCtrlHandler(consoleHandler, TRUE) != 0;
#else
    struct sigaction action{};
    action.sa_handler = signalHandler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;                 // SA_RESTART nahi: poll() turant toote
    sigaction(SIGINT, &action, &g_oldInt);
    sigaction(SIGTERM, &action, &g_oldTerm);
    g_installed = true;
#endif
    return g_installed;
}

void GracefulShutdown::uninstall()
{
    if (!g_installed) return;
#if defined(_WIN32)
    ::SetConsoleCtrlHandler(consoleHandler, FALSE);
#else
    sigaction(SIGINT, &g_oldInt, nullptr);
    sigaction(SIGTERM, &g_oldTerm, nullptr);
#endif
    g_installed = false;
    g_server = nullptr;
}

bool GracefulShutdown::triggered()
{
    return g_triggered.load();
}

void GracefulShutdown::reset()
{
    g_triggered.store(false);
}

void GracefulShutdown::trigger()
{
    g_triggered.store(true);
    if (g_server != nullptr) g_server->stop();
}

} // namespace Http

// ============================================================
//  Server::shutdown — accept band + in-flight drain
// ============================================================

bool Server::shutdown(int drainTimeoutMs)
{
    stop();                                  // naye connections band

    const int limit = drainTimeoutMs < 0 ? 0 : drainTimeoutMs;
    int waited = 0;
    while (waited < limit && activeConnections() > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        waited += 5;
    }
    const bool drained = activeConnections() == 0;
    wait();                                  // loop thread join
    return drained;
}

} // namespace nova
