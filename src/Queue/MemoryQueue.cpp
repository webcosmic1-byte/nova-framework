#include <nova/Queue/MemoryQueue.hpp>

#include <algorithm>

namespace nova {

void MemoryQueue::push(const Job& job)
{
    std::lock_guard<std::mutex> lock(mutex_);
    jobs_.push_back(job);
}

bool MemoryQueue::pop(Job& out, std::int64_t now)
{
    std::lock_guard<std::mutex> lock(mutex_);
    // push ke order me pehla due job (delayed job time se pehle nahi nikalta)
    for (auto it = jobs_.begin(); it != jobs_.end(); ++it) {
        if (it->due(now)) {
            out = *it;
            jobs_.erase(it);
            return true;
        }
    }
    return false;
}

std::size_t MemoryQueue::size()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return jobs_.size();
}

void MemoryQueue::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    jobs_.clear();
}

void MemoryQueue::fail(const Job& job)
{
    std::lock_guard<std::mutex> lock(mutex_);
    failed_.push_back(job);
}

std::vector<Job> MemoryQueue::failedList()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return failed_;
}

bool MemoryQueue::failedRetry(const std::string& id, std::int64_t now)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = failed_.begin(); it != failed_.end(); ++it) {
        if (it->id != id) continue;
        Job job = *it;
        failed_.erase(it);
        job.attempts = 0;         // naye sire se maxAttempts mauke
        job.lastError.clear();
        job.availableAt = now;    // turant available
        jobs_.push_back(job);
        return true;
    }
    return false;
}

bool MemoryQueue::failedForget(const std::string& id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t before = failed_.size();
    failed_.erase(std::remove_if(failed_.begin(), failed_.end(),
                                 [&id](const Job& j) { return j.id == id; }),
                  failed_.end());
    return failed_.size() != before;
}

std::size_t MemoryQueue::failedCount()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return failed_.size();
}

void MemoryQueue::clearFailed()
{
    std::lock_guard<std::mutex> lock(mutex_);
    failed_.clear();
}

} // namespace nova
