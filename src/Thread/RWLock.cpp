// ============================================================
//  nova::RWLock / ReadLock / WriteLock — implementation
// ============================================================

#include <nova/Thread/RWLock.hpp>

namespace nova {

void RWLock::lockShared() { mutex_.lock_shared(); }

bool RWLock::tryLockShared() { return mutex_.try_lock_shared(); }

void RWLock::unlockShared() { mutex_.unlock_shared(); }

void RWLock::lockExclusive() { mutex_.lock(); }

bool RWLock::tryLockExclusive() { return mutex_.try_lock(); }

void RWLock::unlockExclusive() { mutex_.unlock(); }

ReadLock::ReadLock(RWLock& lock) : lock_(&lock) { lock_->lockShared(); }

ReadLock::~ReadLock()
{
    if (lock_ != nullptr) lock_->unlockShared();
}

WriteLock::WriteLock(RWLock& lock) : lock_(&lock) { lock_->lockExclusive(); }

WriteLock::~WriteLock()
{
    if (lock_ != nullptr) lock_->unlockExclusive();
}

} // namespace nova
