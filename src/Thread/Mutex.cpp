// ============================================================
//  nova::Mutex / nova::Lock — implementation
// ============================================================

#include <nova/Thread/Mutex.hpp>

namespace nova {

void Mutex::lock() { mutex_.lock(); }

bool Mutex::tryLock() { return mutex_.try_lock(); }

void Mutex::unlock() { mutex_.unlock(); }

Lock::Lock(Mutex& mutex) : mutex_(&mutex), locked_(false)
{
    mutex_->lock();
    locked_ = true;
}

Lock::~Lock()
{
    if (locked_ && mutex_ != nullptr) mutex_->unlock();
}

void Lock::unlock()
{
    if (locked_ && mutex_ != nullptr) {
        locked_ = false;
        mutex_->unlock();
    }
}

bool Lock::ownsLock() const noexcept { return locked_; }

} // namespace nova
