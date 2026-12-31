#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::ThreadPool — kaam ke liye fixed threads ka pool
//
//  Usage:
//      nova::ThreadPool pool;                   // hardware_concurrency() threads
//      nova::ThreadPool pool(4);                // 4 threads
//
//      std::future<int> f = pool.submit([]{ return 6 * 7; });
//      int answer = f.get();                    // 42
//
//      auto f2 = pool.submit([](int a, int b) { return a + b; }, 3, 4);
//      f2.get();                                // 7
//
//      pool.pending();     // queue me abhi kitne kaam
//      pool.size();        // kitne worker threads
//      pool.waitAll();     // saare kaam khatam hone tak wait
//      pool.shutdown();    // kaam poore karke threads band (destructor bhi karta hai)
//
//  submit() ek std::future deta hai — result / exception wahi se milta hai.
//  Pool band hone ke baad submit() -> std::runtime_error.
// ============================================================
class ThreadPool {
public:
    explicit ThreadPool(std::size_t threads = 0);   // 0 -> hardware_concurrency (kam se kam 1)
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    template <typename Fn, typename... Args>
    auto submit(Fn&& fn, Args&&... args)
        -> std::future<typename std::invoke_result<Fn, Args...>::type>;

    std::size_t size() const noexcept;
    std::size_t pending() const;
    bool isRunning() const;
    bool isBusy() const;

    void waitAll();
    void shutdown();

private:
    // Worker ka poora state ek shared_ptr me rehta hai: shutdown() khud worker
    // se bulane par wo thread detach ho jata hai, aur pool object (uska daba)
    // tab tak mar chuka hota hai. shared_ptr ki wajah se detached worker ke
    // paas state zinda rehta hai — use destroyed pool ko chhune ki zarurat nahi.
    struct SharedState {
        std::queue<std::function<void()>> tasks;
        mutable std::mutex mutex;
        std::condition_variable cv;
        std::condition_variable idleCv;
        bool stopping = false;
        std::size_t active = 0;
    };

    // static hai taaki detached worker ko `this` ki zarurat na pade
    static void workerLoop(std::shared_ptr<SharedState> state);

    std::shared_ptr<SharedState> state_;
    std::vector<std::thread> workers_;
    bool joined_ = false;
    std::mutex joinMutex_;
    std::size_t threadCount_ = 0;
};

// ============================================================
//  template method
// ============================================================
template <typename Fn, typename... Args>
auto ThreadPool::submit(Fn&& fn, Args&&... args)
    -> std::future<typename std::invoke_result<Fn, Args...>::type>
{
    using ReturnType = typename std::invoke_result<Fn, Args...>::type;

    auto task = std::make_shared<std::packaged_task<ReturnType()>>(
        std::bind(std::forward<Fn>(fn), std::forward<Args>(args)...));
    std::future<ReturnType> future = task->get_future();

    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->stopping) throw std::runtime_error("ThreadPool::submit: pool band ho chuka hai");
        state_->tasks.push([task]() { (*task)(); });
    }
    state_->cv.notify_one();
    return future;
}

} // namespace nova
