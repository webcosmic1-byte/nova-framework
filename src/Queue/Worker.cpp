#include <nova/Queue/Worker.hpp>

#include <exception>
#include <memory>
#include <utility>

namespace nova {

Worker::Worker(Queue& queue)
    : queue_(&queue), owned_(new JobRegistry()), registry_(owned_.get())
{
}

Worker::Worker(Queue& queue, JobRegistry& registry)
    : queue_(&queue), owned_(), registry_(&registry)
{
}

void Worker::on(const std::string& name, JobRegistry::Handler handler)
{
    registry_->on(name, std::move(handler));
}

bool Worker::processNext()
{
    return processNext(Queue::now());
}

bool Worker::processNext(std::int64_t nowTime)
{
    Job job;
    if (!queue_->pop(job, nowTime)) return false;

    job.attempts += 1;
    const JobRegistry::Handler handler = registry_->find(job.name);
    if (!handler) {
        ++failed_;
        queue_->fail(job, "no handler registered for job: " + job.name, nowTime);
        return true;
    }
    try {
        handler(job.payload);
        ++processed_;
    } catch (const std::exception& e) {
        ++failed_;
        queue_->fail(job, e.what(), nowTime);
    } catch (...) {
        ++failed_;
        queue_->fail(job, "unknown error", nowTime);
    }
    return true;
}

int Worker::run(int maxJobs)
{
    return run(maxJobs, Queue::now());
}

int Worker::run(int maxJobs, std::int64_t nowTime)
{
    int ran = 0;
    while (!stop_.load()) {
        if (maxJobs > 0 && ran >= maxJobs) break;
        if (!processNext(nowTime)) break;   // ab koi due job nahi
        ++ran;
    }
    return ran;
}

void Worker::stop()
{
    stop_.store(true);
}

void Worker::reset()
{
    stop_.store(false);
}

} // namespace nova
