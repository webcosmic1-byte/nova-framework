#include <nova/Queue/Queue.hpp>

#include <nova/Uuid.hpp>

#include <algorithm>
#include <chrono>
#include <memory>
#include <utility>

namespace nova {

std::int64_t Queue::now()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

Queue::Queue() : driver_(std::make_shared<MemoryQueue>()) {}

Queue::Queue(std::shared_ptr<QueueDriver> driver)
    : driver_(driver ? std::move(driver) : std::shared_ptr<QueueDriver>(std::make_shared<MemoryQueue>()))
{
}

Queue Queue::memory()
{
    return Queue(std::make_shared<MemoryQueue>());
}

Queue Queue::file(const std::string& directory)
{
    return Queue(std::make_shared<FileQueue>(directory));
}

std::string Queue::push(const std::string& name, const Json& payload, int delay)
{
    Job job;
    job.id = Uuid::v4().toString();
    job.name = name;
    job.payload = payload;
    job.delay = delay < 0 ? 0 : delay;
    job.maxAttempts = maxAttempts_;
    const std::int64_t t = now();
    job.createdAt = t;
    job.availableAt = t + job.delay;
    driver_->push(job);
    return job.id;
}

void Queue::push(Job job)
{
    if (job.id.empty()) job.id = Uuid::v4().toString();
    if (job.maxAttempts <= 0) job.maxAttempts = maxAttempts_;
    const std::int64_t t = now();
    if (job.createdAt == 0) job.createdAt = t;
    if (job.availableAt == 0) job.availableAt = t + job.delay;
    driver_->push(job);
}

bool Queue::pop(Job& out)
{
    return pop(out, now());
}

bool Queue::pop(Job& out, std::int64_t nowTime)
{
    return driver_->pop(out, nowTime);
}

std::size_t Queue::size()
{
    return driver_->size();
}

void Queue::clear()
{
    driver_->clear();
}

bool Queue::fail(Job job, const std::string& error, std::int64_t nowTime)
{
    job.lastError = error;
    if (job.attempts < job.maxAttempts) {
        // backoff: base * 2^(attempts-1)  (attempts 1 -> base, 2 -> 2*base ...)
        // int me multiply karne se overflow ho kar wait negative ho jata tha
        // aur "wait < 0 ? 0 : wait" use 0 bana deta -> hot retry loop.
        // Ab 64-bit + cap (kisi bhi retry ka wait maxBackoffSeconds se aage nahi).
        const long long maxBackoff = 86400;   // ek din
        const int shift = std::min(std::max(job.attempts - 1, 0), 30);
        long long wait = static_cast<long long>(backoff_) * (1LL << shift);
        if (wait < 0 || wait > maxBackoff) wait = maxBackoff;
        job.availableAt = nowTime + wait;
        driver_->push(job);
        return false;      // retry ke liye wapas queue me
    }
    job.availableAt = nowTime;
    driver_->fail(job);
    return true;           // failed store me
}

std::size_t Queue::failed()
{
    return driver_->failedCount();
}

std::vector<Job> Queue::failedJobs()
{
    return driver_->failedList();
}

bool Queue::retryFailed(const std::string& id)
{
    return driver_->failedRetry(id, now());
}

int Queue::retryAllFailed()
{
    int count = 0;
    for (const Job& job : driver_->failedList()) {
        if (driver_->failedRetry(job.id, now())) ++count;
    }
    return count;
}

bool Queue::forgetFailed(const std::string& id)
{
    return driver_->failedForget(id);
}

void Queue::clearFailed()
{
    driver_->clearFailed();
}

void Queue::setMaxAttempts(int n)
{
    if (n > 0) maxAttempts_ = n;
}

void Queue::setBackoff(int baseSeconds)
{
    backoff_ = baseSeconds < 0 ? 0 : baseSeconds;
}

} // namespace nova
