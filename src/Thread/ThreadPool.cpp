// ============================================================
//  nova::ThreadPool — implementation
// ============================================================

#include <nova/Thread/ThreadPool.hpp>

#include <nova/Config.hpp>

#include <cstdio>

namespace nova {

namespace {

thread_local const ThreadPool* activeThreadPool = nullptr;

} // namespace

ThreadPool::ThreadPool(std::size_t threads)
{
    // NOVA_THREADS (.env) set ho to wahi default; 0 / na ho to hardware_concurrency.
    if (threads == 0) {
        const int fromEnv = Config::envInt("NOVA_THREADS", 0);
        if (fromEnv > 0) threads = static_cast<std::size_t>(fromEnv);
    }
    if (threads == 0) threads = std::thread::hardware_concurrency();
    if (threads == 0) threads = 1;

    threadCount_ = threads;
    workers_.reserve(threads);
    try {
        for (std::size_t i = 0; i < threads; ++i) {
            workers_.emplace_back([this] { workerLoop(); });
        }
    } catch (...) {
        // aadhe bane joinable threads ka destructor std::terminate karta — pehle band karo
        shutdown();
        throw;
    }
}

ThreadPool::~ThreadPool() { shutdown(); }

void ThreadPool::workerLoop()
{
    activeThreadPool = this;
    for (;;) {
        std::function<void()> task;

        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !tasks_.empty(); });
            if (stopping_ && tasks_.empty()) {
                activeThreadPool = nullptr;
                return;
            }

            task = std::move(tasks_.front());
            tasks_.pop();
            ++active_;
        }

        try {
            task();
        } catch (...) {
            // packaged_task exception ko future me rakh deta hai; ye sirf safety
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            --active_;
            if (tasks_.empty() && active_ == 0) idleCv_.notify_all();
        }
    }
}

std::size_t ThreadPool::size() const noexcept { return threadCount_; }

std::size_t ThreadPool::pending() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return tasks_.size();
}

bool ThreadPool::isRunning() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return !stopping_;
}

bool ThreadPool::isBusy() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return !tasks_.empty() || active_ > 0;
}

void ThreadPool::waitAll()
{
    std::unique_lock<std::mutex> lock(mutex_);
    idleCv_.wait(lock, [this] { return tasks_.empty() && active_ == 0; });
}

void ThreadPool::shutdown()
{
    if (activeThreadPool != nullptr) {
        std::fprintf(stderr, "ThreadPool::shutdown this=%p active=%p\n",
                     static_cast<const void*>(this),
                     static_cast<const void*>(activeThreadPool));
    }
    if (activeThreadPool == this) {
        std::fprintf(stderr, "ThreadPool::shutdown worker branch\n");
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        cv_.notify_all();
        std::fprintf(stderr, "ThreadPool::shutdown worker branch returned\n");
        return;
    }

    std::lock_guard<std::mutex> joinLock(joinMutex_);   // dusra shutdown() join khatam hone tak ruke
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (joined_) return;
        stopping_ = true;
    }
    cv_.notify_all();

    for (auto& worker : workers_) {
        if (!worker.joinable()) continue;
        worker.join();
    }
    workers_.clear();
    joined_ = true;
}

} // namespace nova
