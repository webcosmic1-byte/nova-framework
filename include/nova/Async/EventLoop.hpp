#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <mutex>
#include <nova/Async/Task.hpp>

namespace nova {

// ============================================================
//  nova::EventLoop — single-threaded event loop (async ka base)
//
//  Usage:
//      nova::EventLoop loop;
//
//      loop.post([]{ std::cout << "baad me\n"; });
//      loop.setTimeout([]{ std::cout << "1s baad\n"; }, std::chrono::milliseconds(1000));
//      nova::Task t = loop.setInterval([]{ ... }, std::chrono::milliseconds(500));
//      t.cancel();
//
//      loop.run();      // jab tak stop() na ho
//      loop.runOnce();  // abhi jo ready hai, bas wahi
//      loop.drain();    // sab pending khatam hone tak (interval ho to cancel karo)
//      loop.stop();
//
//  post() / setTimeout() / setInterval() kisi bhi thread se call ho sakte hain.
//  Loop ka kaam usi thread par chalta hai jo run() / runOnce() / drain() call karta hai.
//  Task me exception aaye to wo onError() handler ko jaata hai (loop nahi rukta).
// ============================================================
class EventLoop {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    EventLoop();
    ~EventLoop();

    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    // Thread-safe: kaam queue me daalo (agli baar loop chalega to hoga).
    Task post(std::function<void()> fn);

    // Ek baar, delay ke baad.
    Task setTimeout(std::function<void()> fn, std::chrono::milliseconds delay);

    // Baar baar, har interval par (cancel karne tak).
    Task setInterval(std::function<void()> fn, std::chrono::milliseconds interval);

    // Abhi jo due hai (timers + queued tasks) sab chalao. Kitne chale, wo return.
    std::size_t runOnce();

    // Loop chalao jab tak stop() na ho.
    void run();

    // Jab tak kuch pending hai chalao, phir wapas aao.
    // (Active interval ho to kabhi khatam nahi hoga — pehle cancel karo.)
    void drain();

    // Loop ko rok do (thread-safe).
    void stop();
    void reset() noexcept { stopRequested_.store(false); }

    bool running() const noexcept { return running_.load(); }
    bool stopped() const noexcept { return stopRequested_.load(); }

    // Queue + timers me kitna kaam pada hai.
    std::size_t pending() const;

    // Ab tak kitne tasks chale.
    std::size_t executed() const noexcept { return executed_.load(); }

    // Task ke exception ka handler (optional).
    void onError(std::function<void(std::exception_ptr)> handler);

private:
    void reportError(std::exception_ptr e);

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Task> queue_;
    std::multimap<TimePoint, Task> timers_;
    std::function<void(std::exception_ptr)> errorHandler_;

    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> running_{false};
    std::atomic<std::size_t> executed_{0};
};

} // namespace nova
