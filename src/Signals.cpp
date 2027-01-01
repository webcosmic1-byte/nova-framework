#include <nova/Signals.hpp>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace nova {
namespace Signals {

namespace {

// Ye do cheezein signal handler ke andar chhui jaati hain — dono
// async-signal-safe hain (sig_atomic_t + atomic store).
volatile std::sig_atomic_t g_stopFlag = 0;
std::atomic<int> g_lastSignal{0};

std::mutex g_mutex;
std::vector<Handler> g_handlers;
std::vector<std::function<void()>> g_callbacks;
bool g_installed = false;
bool g_shutdownDone = false;

void rawHandler(int signum)
{
    g_stopFlag = 1;
    g_lastSignal.store(signum);
}

#if defined(_WIN32)
BOOL WINAPI consoleHandler(DWORD ctrlType)
{
    switch (ctrlType) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            g_stopFlag = 1;
            g_lastSignal.store(2);      // SIGINT jaisa number
            return TRUE;
        default:
            return FALSE;
    }
}
#endif

} // namespace

bool install(Handler handler)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (handler) {
        g_handlers.push_back(handler);
    }
#if defined(_WIN32)
    SetConsoleCtrlHandler(consoleHandler, TRUE);
    std::signal(SIGINT, rawHandler);
    std::signal(SIGTERM, rawHandler);
#else
    std::signal(SIGINT, rawHandler);
    std::signal(SIGTERM, rawHandler);
#endif
    g_installed = true;
    return true;
}

bool installSignal(int signum, Handler handler)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (handler) {
        g_handlers.push_back(handler);
    }
#if defined(_WIN32)
    if (signum == SIGINT || signum == SIGTERM) {
        SetConsoleCtrlHandler(consoleHandler, TRUE);
        std::signal(signum, rawHandler);
        g_installed = true;
        return true;
    }
    return false;
#else
    if (signum <= 0) {
        return false;
    }
    if (std::signal(signum, rawHandler) == SIG_ERR) {
        return false;
    }
    g_installed = true;
    return true;
#endif
}

void uninstall()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    std::signal(SIGINT, SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);
#if defined(_WIN32)
    SetConsoleCtrlHandler(consoleHandler, FALSE);
#endif
    g_installed = false;
    g_handlers.clear();
}

bool installed()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_installed;
}

bool stopRequested()
{
    return g_stopFlag != 0;
}

int lastSignal()
{
    return g_lastSignal.load();
}

void requestStop(int signum)
{
    g_stopFlag = 1;
    if (signum != 0) {
        g_lastSignal.store(signum);
    }
}

void reset()
{
    g_stopFlag = 0;
    g_lastSignal.store(0);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_callbacks.clear();
    g_shutdownDone = false;
}

void onShutdown(std::function<void()> callback)
{
    if (!callback) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_callbacks.push_back(std::move(callback));
}

std::size_t shutdownCallbackCount()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_callbacks.size();
}

bool runShutdown()
{
    std::vector<Handler> handlers;
    std::vector<std::function<void()>> callbacks;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_shutdownDone) {
            return false;      // sirf ek hi baar
        }
        g_shutdownDone = true;
        handlers = g_handlers;
        callbacks = g_callbacks;
    }

    const int signum = g_lastSignal.load();
    for (const auto& handler : handlers) {
        if (!handler) {
            continue;
        }
        try {
            handler(signum);
        } catch (...) {
            // shutdown ke waqt exception ko nigal jaate hain
        }
    }
    for (const auto& callback : callbacks) {
        if (!callback) {
            continue;
        }
        try {
            callback();
        } catch (...) {
        }
    }
    return true;
}

bool shutdownRun()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_shutdownDone;
}

int waitForStop(double timeoutSeconds)
{
    const bool reached = waitForStopFlag(timeoutSeconds);
    if (g_stopFlag != 0) {
        runShutdown();
    }
    return reached ? g_lastSignal.load() : 0;
}

bool waitForStopFlag(double timeoutSeconds)
{
    const bool useTimeout = timeoutSeconds >= 0.0;
    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() +
        std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(useTimeout ? timeoutSeconds : 0.0));

    for (;;) {
        if (g_stopFlag != 0) {
            return true;
        }
        if (useTimeout && std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

bool raise(int signum)
{
    return std::raise(signum) == 0;
}

int signalNumber(const std::string& name)
{
    std::string key = name;
    if (key.compare(0, 3, "SIG") != 0 && key.compare(0, 3, "sig") != 0) {
        key = "SIG" + key;
    }
    for (std::size_t i = 0; i < key.size(); ++i) {
        if (key[i] >= 'a' && key[i] <= 'z') {
            key[i] = static_cast<char>(key[i] - 'a' + 'A');
        }
    }
    if (key == "SIGINT")  return SIGINT;
    if (key == "SIGTERM") return SIGTERM;
    if (key == "SIGABRT") return SIGABRT;
    if (key == "SIGFPE")  return SIGFPE;
    if (key == "SIGILL")  return SIGILL;
    if (key == "SIGSEGV") return SIGSEGV;
#if !defined(_WIN32)
    if (key == "SIGHUP")  return SIGHUP;
    if (key == "SIGQUIT") return SIGQUIT;
    if (key == "SIGKILL") return SIGKILL;
    if (key == "SIGUSR1") return SIGUSR1;
    if (key == "SIGUSR2") return SIGUSR2;
    if (key == "SIGPIPE") return SIGPIPE;
    if (key == "SIGALRM") return SIGALRM;
    if (key == "SIGCHLD") return SIGCHLD;
#endif
    return -1;
}

std::string signalName(int signum)
{
    if (signum == SIGINT)  return "SIGINT";
    if (signum == SIGTERM) return "SIGTERM";
    if (signum == SIGABRT) return "SIGABRT";
    if (signum == SIGFPE)  return "SIGFPE";
    if (signum == SIGILL)  return "SIGILL";
    if (signum == SIGSEGV) return "SIGSEGV";
#if !defined(_WIN32)
    if (signum == SIGHUP)  return "SIGHUP";
    if (signum == SIGQUIT) return "SIGQUIT";
    if (signum == SIGKILL) return "SIGKILL";
    if (signum == SIGUSR1) return "SIGUSR1";
    if (signum == SIGUSR2) return "SIGUSR2";
    if (signum == SIGPIPE) return "SIGPIPE";
    if (signum == SIGALRM) return "SIGALRM";
    if (signum == SIGCHLD) return "SIGCHLD";
#endif
    return "SIG?";
}

} // namespace Signals
} // namespace nova
