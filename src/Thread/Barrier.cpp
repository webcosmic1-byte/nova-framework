// ============================================================
//  nova::Barrier — implementation
// ============================================================

#include <nova/Thread/Barrier.hpp>

#include <stdexcept>

namespace nova {

Barrier::Barrier(std::size_t count) : count_(count), arrived_(0), generation_(0)
{
    if (count == 0) throw std::invalid_argument("Barrier: count must be >= 1");
}

void Barrier::arriveAndWait()
{
    std::unique_lock<std::mutex> lock(mutex_);
    const std::size_t myGeneration = generation_;

    ++arrived_;
    if (arrived_ == count_) {
        arrived_ = 0;
        ++generation_;          // naya round
        cv_.notify_all();
        return;
    }

    cv_.wait(lock, [this, myGeneration] { return generation_ != myGeneration; });
}

std::size_t Barrier::count() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
}

} // namespace nova
