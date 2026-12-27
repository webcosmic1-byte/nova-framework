// ============================================================
//  nova::Latch — implementation
// ============================================================

#include <nova/Thread/Latch.hpp>

#include <stdexcept>

namespace nova {

Latch::Latch(std::size_t count) : count_(count) {}

void Latch::countDown()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (count_ == 0) return;   // pehle hi khul chuka hai
        --count_;
        if (count_ > 0) return;
    }
    cv_.notify_all();
}

void Latch::wait()
{
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this] { return count_ == 0; });
}

std::size_t Latch::count() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
}

} // namespace nova
