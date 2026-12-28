#pragma once

#include <chrono>
#include <condition_variable>

#include <nova/Thread/Mutex.hpp>

namespace nova {

// ============================================================
//  nova::ConditionVariable — ek thread ka doosre ka intezaar
//
//  Usage:
//      nova::Mutex mutex;
//      nova::ConditionVariable cv;
//      bool ready = false;
//
//      // waiter thread
//      {
//          nova::Lock lock(mutex);
//          cv.wait(mutex, [&]{ return ready; });      // ready hone tak wait
//      }
//
//      // notifier thread
//      {
//          nova::Lock lock(mutex);
//          ready = true;
//      }
//      cv.notifyAll();                                 // ya notifyOne()
//
//  Zaroori: wait() / waitFor() / waitUntil() call karte waqt mutex pehle se
//  locked hona chahiye (nova::Lock ya std::lock_guard se). wait() usko
//  chhodta hai, jagane par phir se lock kar deta hai.
// ============================================================
class ConditionVariable {
public:
    ConditionVariable() = default;
    ~ConditionVariable() = default;

    ConditionVariable(const ConditionVariable&) = delete;
    ConditionVariable& operator=(const ConditionVariable&) = delete;

    void wait(Mutex& mutex);

    template <typename Predicate>
    void wait(Mutex& mutex, Predicate predicate);

    template <typename Rep, typename Period>
    bool waitFor(Mutex& mutex, const std::chrono::duration<Rep, Period>& timeout);

    template <typename Clock, typename Duration>
    bool waitUntil(Mutex& mutex, const std::chrono::time_point<Clock, Duration>& timePoint);

    void notifyOne();
    void notifyAll();

private:
    std::condition_variable cv_;
};

// ============================================================
//  template methods
// ============================================================

template <typename Predicate>
void ConditionVariable::wait(Mutex& mutex, Predicate predicate)
{
    std::unique_lock<std::mutex> lock(mutex.native(), std::adopt_lock);
    try {
        cv_.wait(lock, predicate);
    } catch (...) {
        // predicate throw kare to bhi mutex wapas locked hai -> caller ke paas chhodo
        lock.release();
        throw;
    }
    lock.release();   // unlock caller ka Lock karega
}

template <typename Rep, typename Period>
bool ConditionVariable::waitFor(Mutex& mutex, const std::chrono::duration<Rep, Period>& timeout)
{
    std::unique_lock<std::mutex> lock(mutex.native(), std::adopt_lock);
    bool woke = false;
    try {
        woke = (cv_.wait_for(lock, timeout) == std::cv_status::no_timeout);
    } catch (...) {
        lock.release();
        throw;
    }
    lock.release();
    return woke;
}

template <typename Clock, typename Duration>
bool ConditionVariable::waitUntil(Mutex& mutex, const std::chrono::time_point<Clock, Duration>& timePoint)
{
    std::unique_lock<std::mutex> lock(mutex.native(), std::adopt_lock);
    bool woke = false;
    try {
        woke = (cv_.wait_until(lock, timePoint) == std::cv_status::no_timeout);
    } catch (...) {
        lock.release();
        throw;
    }
    lock.release();
    return woke;
}

} // namespace nova
