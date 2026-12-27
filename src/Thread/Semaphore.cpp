// ============================================================
//  nova::Semaphore — implementation
// ============================================================

#include <nova/Thread/Semaphore.hpp>

#include <stdexcept>

namespace nova {

Semaphore::Semaphore(std::size_t count) : count_(count) {}

void Semaphore::acquire()
{
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this] { return count_ > 0; });
    --count_;
}

bool Semaphore::tryAcquire()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (count_ == 0) return false;
    --count_;
    return true;
}

void Semaphore::release(std::size_t count)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        count_ += count;
    }
    if (count == 1) {
        cv_.notify_one();
    } else {
        cv_.notify_all();
    }
}

std::size_t Semaphore::count() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
}

} // namespace nova
