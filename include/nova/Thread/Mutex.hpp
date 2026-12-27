#pragma once

#include <mutex>

namespace nova {

// ============================================================
//  nova::Mutex + nova::Lock — std::mutex ka simple wrapper + RAII lock
//
//  Usage:
//      nova::Mutex mutex;
//      nova::Lock lock(mutex);          // constructor me lock, scope khatam -> unlock
//      // ... critical section ...
//
//  Ya std::lock_guard / std::unique_lock bhi chalega — native() se
//  andar ka std::mutex mil jata hai:
//      std::lock_guard<std::mutex> guard(mutex.native());
//
//  Mutex copy nahi hota (std::mutex jaisa hi).
// ============================================================
class Mutex {
public:
    Mutex() = default;
    ~Mutex() = default;

    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;

    void lock();
    bool tryLock();
    void unlock();

    std::mutex& native() noexcept { return mutex_; }

private:
    std::mutex mutex_;
};

// ============================================================
//  nova::Lock — RAII lock (constructor lock karta hai, destructor unlock)
//
//  Usage:
//      {
//          nova::Lock lock(mutex);
//          // yahan tak sirf ek thread
//      }   // yahan unlock
//
//  lock.unlock() se pehle bhi chhoda ja sakta hai (dubara unlock nahi hoga).
// ============================================================
class Lock {
public:
    explicit Lock(Mutex& mutex);
    ~Lock();

    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;

    void unlock();
    bool ownsLock() const noexcept;

private:
    Mutex* mutex_;
    bool locked_;
};

} // namespace nova
