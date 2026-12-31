// ============================================================
//  nova::ThreadPool — implementation
// ============================================================

#include <nova/Thread/ThreadPool.hpp>

#include <nova/Config.hpp>

namespace nova {

ThreadPool::ThreadPool(std::size_t threads) : state_(std::make_shared<SharedState>())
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
            std::shared_ptr<SharedState> state = state_;
            workers_.emplace_back([state] { workerLoop(state); });
        }
    } catch (...) {
        // aadhe bane joinable threads ka destructor std::terminate karta — pehle band karo
        shutdown();
        throw;
    }
}

ThreadPool::~ThreadPool() { shutdown(); }

void ThreadPool::workerLoop(std::shared_ptr<SharedState> state)
{
    for (;;) {
        std::function<void()> task;

        {
            std::unique_lock<std::mutex> lock(state->mutex);
            state->cv.wait(lock, [&state] { return state->stopping || !state->tasks.empty(); });
            if (state->stopping && state->tasks.empty()) return;

            task = std::move(state->tasks.front());
            state->tasks.pop();
            ++state->active;
        }

        try {
            task();
        } catch (...) {
            // packaged_task exception ko future me rakh deta hai; ye sirf safety
        }

        {
            std::lock_guard<std::mutex> lock(state->mutex);
            --state->active;
            if (state->tasks.empty() && state->active == 0) state->idleCv.notify_all();
        }
    }
}

std::size_t ThreadPool::size() const noexcept { return threadCount_; }

std::size_t ThreadPool::pending() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->tasks.size();
}

bool ThreadPool::isRunning() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return !state_->stopping;
}

bool ThreadPool::isBusy() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return !state_->tasks.empty() || state_->active > 0;
}

void ThreadPool::waitAll()
{
    std::unique_lock<std::mutex> lock(state_->mutex);
    state_->idleCv.wait(lock, [this] { return state_->tasks.empty() && state_->active == 0; });
}

void ThreadPool::shutdown()
{
    std::lock_guard<std::mutex> joinLock(joinMutex_);   // dusra shutdown() join khatam hone tak ruke
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (joined_) return;
        state_->stopping = true;
    }
    state_->cv.notify_all();

    const std::thread::id self = std::this_thread::get_id();
    for (auto& worker : workers_) {
        if (!worker.joinable()) continue;
        if (worker.get_id() == self) {
            // Worker ke andar se shutdown()/~ThreadPool(): khud ko join karna
            // resource_deadlock_would_occur / hang deta tha. Apne aap ko
            // detach kar do, baaki workers normal join hote hain.
            // Detached thread ke paas SharedState ka shared_ptr hai, isliye
            // pool object marne ke baad bhi wo safe rehta hai.
            worker.detach();
            continue;
        }
        worker.join();
    }
    workers_.clear();
    joined_ = true;
}

} // namespace nova
