#pragma once

#include <shared_mutex>

namespace nova {

// ============================================================
//  nova::RWLock — reader-writer lock (std::shared_mutex ka wrapper)
//
//  Koi bhi number ke readers ek saath, par writer akele.
//
//  Usage:
//      nova::RWLock lock;
//      {
//          nova::ReadLock read(lock);      // shared lock
//          // padho — kai threads ek saath padh sakte hain
//      }
//      {
//          nova::WriteLock write(lock);    // exclusive lock
//          // likho — koi aur nahi
//      }
//
//  Ya manually: lock.lockShared() / unlockShared() / lockExclusive() / unlockExclusive().
// ============================================================
class RWLock {
public:
    RWLock() = default;
    ~RWLock() = default;

    RWLock(const RWLock&) = delete;
    RWLock& operator=(const RWLock&) = delete;

    void lockShared();
    bool tryLockShared();
    void unlockShared();

    void lockExclusive();
    bool tryLockExclusive();
    void unlockExclusive();

    std::shared_mutex& native() noexcept { return mutex_; }

private:
    std::shared_mutex mutex_;
};

// ============================================================
//  nova::ReadLock — RAII shared lock
// ============================================================
class ReadLock {
public:
    explicit ReadLock(RWLock& lock);
    ~ReadLock();

    ReadLock(const ReadLock&) = delete;
    ReadLock& operator=(const ReadLock&) = delete;

private:
    RWLock* lock_;
};

// ============================================================
//  nova::WriteLock — RAII exclusive lock
// ============================================================
class WriteLock {
public:
    explicit WriteLock(RWLock& lock);
    ~WriteLock();

    WriteLock(const WriteLock&) = delete;
    WriteLock& operator=(const WriteLock&) = delete;

private:
    RWLock* lock_;
};

} // namespace nova
