#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <thread>
#include <utility>

namespace nova {

// ============================================================
//  nova::Thread — std::thread ka simple wrapper
//
//  Usage:
//      nova::Thread t([]{ std::cout << "kaam\n"; });
//      t.join();                                  // khatam hone ka wait
//
//      nova::Thread t2([](int x) { ... }, 42);    // argument ke saath
//
//      nova::Thread::sleepFor(std::chrono::milliseconds(100));
//      nova::Thread::sleepMillis(250);
//      nova::Thread::hardwareConcurrency();       // CPU cores
//      nova::Thread::currentId();                 // current thread ki id
//
//  Note: destructor joinable thread ko join kar deta hai (std::thread ki
//  tarah std::terminate nahi hota). Chahiye to pehle detach() kar do.
// ============================================================
class Thread {
public:
    Thread() noexcept = default;

    template <typename Fn, typename... Args>
    explicit Thread(Fn&& fn, Args&&... args)
        : thread_(std::forward<Fn>(fn), std::forward<Args>(args)...)
    {
    }

    Thread(Thread&& other) noexcept;
    Thread& operator=(Thread&& other) noexcept;

    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;

    ~Thread();

    bool joinable() const noexcept;
    void join();
    void detach();
    std::thread::id id() const noexcept;

    // ---- static helpers ----
    static std::thread::id currentId() noexcept;
    static unsigned int hardwareConcurrency() noexcept;
    static void yield() noexcept;

    template <typename Rep, typename Period>
    static void sleepFor(const std::chrono::duration<Rep, Period>& duration)
    {
        std::this_thread::sleep_for(duration);
    }

    static void sleepMillis(std::int64_t milliseconds);

private:
    std::thread thread_;
};

} // namespace nova
