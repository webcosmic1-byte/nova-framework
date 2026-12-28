#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <utility>

namespace nova {

// ============================================================
//  nova::Task — ek kaam ka handle (deferred work)
//
//  Usage:
//      nova::Task t([]{ std::cout << "kaam\n"; });
//      t.run();                 // ek baar chalao
//      t.done();                // true
//
//  EventLoop me:
//      nova::Task t = loop.post([]{ ... });
//      t.cancel();              // chalne se pehle cancel
//      t.cancelled();           // true
//
//  Task copy hota hai (state shared hai) — cancel kisi bhi copy se
//  poore kaam par asar karta hai. Exception andar nahi dabta:
//  run() se bahar aata hai (EventLoop usko onError par bhejta hai).
// ============================================================
class Task {
public:
    struct State {
        std::atomic<bool> cancelled{false};
        std::atomic<bool> done{false};
        std::atomic<bool> running{false};
        std::chrono::milliseconds interval{0};   // 0 = ek baar, >0 = setInterval
    };

    Task() = default;

    explicit Task(std::function<void()> fn)
        : state_(std::make_shared<State>()), fn_(std::move(fn))
    {
    }

    bool valid() const noexcept { return state_ && static_cast<bool>(fn_); }
    bool cancelled() const noexcept { return state_ && state_->cancelled.load(); }
    bool done() const noexcept { return state_ && state_->done.load(); }
    bool running() const noexcept { return state_ && state_->running.load(); }

    void cancel() noexcept
    {
        if (state_) state_->cancelled.store(true);
    }

    // Kaam chalao. Cancel ho chuka ho to kuch nahi hota.
    void run()
    {
        if (!fn_ || !state_) return;
        if (state_->cancelled.load()) {
            state_->done.store(true);
            return;
        }
        state_->running.store(true);
        try {
            fn_();
        } catch (...) {
            state_->running.store(false);
            state_->done.store(true);
            throw;
        }
        state_->running.store(false);
        state_->done.store(true);
    }

    const std::shared_ptr<State>& state() const noexcept { return state_; }

private:
    std::shared_ptr<State> state_;
    std::function<void()> fn_;
};

} // namespace nova
