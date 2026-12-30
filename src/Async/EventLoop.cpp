#include <nova/Async/EventLoop.hpp>

namespace nova {

EventLoop::EventLoop() = default;

EventLoop::~EventLoop()
{
    stop();
}

Task EventLoop::post(std::function<void()> fn)
{
    Task task(std::move(fn));
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back(task);
    }
    cv_.notify_all();
    return task;
}

Task EventLoop::setTimeout(std::function<void()> fn, std::chrono::milliseconds delay)
{
    Task task(std::move(fn));
    if (task.state()) task.state()->interval = std::chrono::milliseconds(0);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        timers_.emplace(Clock::now() + delay, task);
    }
    cv_.notify_all();
    return task;
}

Task EventLoop::setInterval(std::function<void()> fn, std::chrono::milliseconds interval)
{
    if (interval.count() <= 0) interval = std::chrono::milliseconds(1);
    Task task(std::move(fn));
    if (task.state()) task.state()->interval = interval;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        timers_.emplace(Clock::now() + interval, task);
    }
    cv_.notify_all();
    return task;
}

std::size_t EventLoop::runOnce()
{
    std::deque<Task> ready;
    {
        std::lock_guard<std::mutex> lock(mutex_);

        const TimePoint now = Clock::now();
        while (!timers_.empty() && timers_.begin()->first <= now) {
            auto it = timers_.begin();
            const TimePoint deadline = it->first;
            Task task = it->second;
            timers_.erase(it);

            if (task.cancelled()) continue;

            // Interval wala kaam agle round ke liye phir se schedule ho jata
            // hai. Deadline purani deadline + interval se banti hai (stale
            // `now` se nahi), aur chhoote hue ticks skip kar dete hain —
            // warna slow callback ke baad timer past me pada rehta tha aur
            // turant-fire ka hot loop ban jata tha.
            if (task.state() && task.state()->interval.count() > 0) {
                const auto interval = task.state()->interval;
                TimePoint next = deadline + interval;
                if (next <= now) {
                    const auto behind = now - next;
                    const auto steps = (behind / interval) + 1;
                    next += interval * steps;
                }
                timers_.emplace(next, task);
            }
            ready.push_back(task);
        }

        while (!queue_.empty()) {
            ready.push_back(queue_.front());
            queue_.pop_front();
        }
    }

    std::size_t ran = 0;
    for (auto& task : ready) {
        if (task.cancelled()) continue;
        try {
            task.run();
        } catch (...) {
            reportError(std::current_exception());
        }
        ++ran;
        executed_.fetch_add(1);
    }
    return ran;
}

void EventLoop::run()
{
    running_.store(true);
    while (!stopRequested_.load()) {
        runOnce();

        std::unique_lock<std::mutex> lock(mutex_);
        if (stopRequested_.load()) break;
        if (!queue_.empty()) continue;

        if (timers_.empty()) {
            cv_.wait(lock, [this] {
                return stopRequested_.load() || !queue_.empty() || !timers_.empty();
            });
        } else {
            cv_.wait_until(lock, timers_.begin()->first);
        }
    }
    running_.store(false);
}

void EventLoop::drain()
{
    for (;;) {
        const std::size_t ran = runOnce();

        std::unique_lock<std::mutex> lock(mutex_);
        if (queue_.empty() && timers_.empty()) break;

        if (ran == 0 && !timers_.empty()) {
            // Agla timer due hone tak so jao.
            const TimePoint when = timers_.begin()->first;
            if (when > Clock::now()) cv_.wait_until(lock, when);
        }
    }
}

void EventLoop::stop()
{
    stopRequested_.store(true);
    cv_.notify_all();
}

std::size_t EventLoop::pending() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size() + timers_.size();
}

void EventLoop::onError(std::function<void(std::exception_ptr)> handler)
{
    std::lock_guard<std::mutex> lock(mutex_);
    errorHandler_ = std::move(handler);
}

void EventLoop::reportError(std::exception_ptr e)
{
    std::function<void(std::exception_ptr)> handler;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        handler = errorHandler_;
    }
    if (handler) {
        try {
            handler(e);
        } catch (...) {
            // handler khud fail ho gaya to loop phir bhi na ruke
        }
    }
}

} // namespace nova
