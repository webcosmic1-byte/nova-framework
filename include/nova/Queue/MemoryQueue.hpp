#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Queue/QueueDriver.hpp>

namespace nova {

// ============================================================
//  nova::MemoryQueue — RAM queue (process ke andar)
//
//      nova::MemoryQueue mem;
//      nova::Job job; job.name = "mail.send";
//      mem.push(job);
//      nova::Job out;
//      mem.pop(out, nova::Queue::now());
// ============================================================
class MemoryQueue : public QueueDriver {
public:
    MemoryQueue() = default;

    void push(const Job& job) override;
    bool pop(Job& out, std::int64_t now) override;
    std::size_t size() override;
    void clear() override;

    void fail(const Job& job) override;
    std::vector<Job> failedList() override;
    bool failedRetry(const std::string& id, std::int64_t now) override;
    bool failedForget(const std::string& id) override;
    std::size_t failedCount() override;
    void clearFailed() override;

    std::string name() const override { return "memory"; }

private:
    mutable std::mutex mutex_;
    std::vector<Job> jobs_;
    std::vector<Job> failed_;
};

} // namespace nova
