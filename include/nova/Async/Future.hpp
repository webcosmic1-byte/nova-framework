#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  Future / Promise (nova::Future, nova::Promise)
//
//  Usage:
//      nova::Promise<int> p;
//      nova::Future<int> f = p.getFuture();
//      p.setValue(42);              // ya p.setException(...)
//      f.get();                     // 42 (wait karta hai)
//
//      auto f2 = nova::async([]{ return 6 * 7; });   // naye thread par
//      f2.get();                                     // 42
//
//      auto f3 = nova::async([]{ return 20; }).then([](int x) { return x + 22; });
//      f3.get();                                     // 42
//
//      auto all = nova::whenAll(std::vector<nova::Future<int>>{f, f2});
//      all.get();                                    // {42, 42}
//
//  Future copy hota hai (shared state), Promise move-only hai.
//  get() ek hi baar ke liye value move karta hai.
// ============================================================

namespace detail {

// Future aur Promise ke beech ka shared state.
struct FutureStateBase {
    mutable std::mutex mutex_;
    mutable std::condition_variable cv_;
    bool ready_ = false;
    std::exception_ptr error_;
    std::vector<std::function<void()>> continuations_;

    FutureStateBase() = default;
    FutureStateBase(const FutureStateBase&) = delete;
    FutureStateBase& operator=(const FutureStateBase&) = delete;

    bool isReady() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return ready_;
    }

    void wait() const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return ready_; });
    }

    template <typename Rep, typename Period>
    bool waitFor(std::chrono::duration<Rep, Period> timeout) const
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return cv_.wait_for(lock, timeout, [this] { return ready_; });
    }

    // Ready hone par fn chalega; pehle se ready ho to turant.
    void addContinuation(std::function<void()> fn)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!ready_) {
                continuations_.push_back(std::move(fn));
                return;
            }
        }
        fn();
    }

    // ready_ true karta hai, waiters ko jagata hai, phir continuations chalata hai.
    // Doosri baar call karne par kuch nahi hota.
    void markReady()
    {
        std::vector<std::function<void()>> conts;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (ready_) return;
            ready_ = true;
            conts.swap(continuations_);
        }
        cv_.notify_all();
        for (auto& c : conts) c();
    }

    bool hasError() const noexcept { return static_cast<bool>(error_); }
    std::exception_ptr error() const noexcept { return error_; }
    void setError(std::exception_ptr e) noexcept { error_ = std::move(e); }
};

template <typename T>
struct FutureState : FutureStateBase {
    std::optional<T> value;
};

template <>
struct FutureState<void> : FutureStateBase {};

} // namespace detail

// ============================================================
//  nova::Future<T>
// ============================================================
template <typename T>
class Future {
public:
    using ValueType = T;

    Future() = default;
    explicit Future(std::shared_ptr<detail::FutureState<T>> state) : state_(std::move(state)) {}

    bool valid() const noexcept { return static_cast<bool>(state_); }
    bool isReady() const { return state_ && state_->isReady(); }

    void wait() const
    {
        require();
        state_->wait();
    }

    template <typename Rep, typename Period>
    bool waitFor(std::chrono::duration<Rep, Period> timeout) const
    {
        require();
        return state_->waitFor(timeout);
    }

    // wait karta hai; error ho to wahi exception phir se throw hota hai.
    T get()
    {
        require();
        state_->wait();
        if (state_->hasError()) std::rethrow_exception(state_->error());
        return std::move(*state_->value);
    }

    // Sirf ready hone ke baad matlab rakhta hai.
    bool hasError() const
    {
        require();
        return state_->hasError();
    }

    // fn(T) -> R ; result ek naye Future<R> me aata hai.
    template <typename Fn>
    auto then(Fn fn) const -> Future<std::invoke_result_t<Fn, T>>
    {
        using R = std::invoke_result_t<Fn, T>;
        require();
        auto parent = state_;
        auto next = std::make_shared<detail::FutureState<R>>();
        state_->addContinuation([parent, next, fn]() mutable {
            if (parent->hasError()) {
                next->setError(parent->error());
                next->markReady();
                return;
            }
            try {
                if constexpr (std::is_void_v<R>) {
                    fn(*parent->value);
                    next->markReady();
                } else {
                    next->value.emplace(fn(*parent->value));
                    next->markReady();
                }
            } catch (...) {
                next->setError(std::current_exception());
                next->markReady();
            }
        });
        return Future<R>(next);
    }

    // Error hone par fn(std::exception_ptr) -> T se recover karo.
    template <typename Fn>
    Future<T> catchError(Fn fn) const
    {
        require();
        auto parent = state_;
        auto next = std::make_shared<detail::FutureState<T>>();
        state_->addContinuation([parent, next, fn]() mutable {
            if (!parent->hasError()) {
                next->value.emplace(*parent->value);
                next->markReady();
                return;
            }
            try {
                next->value.emplace(fn(parent->error()));
                next->markReady();
            } catch (...) {
                next->setError(std::current_exception());
                next->markReady();
            }
        });
        return Future<T>(next);
    }

    static Future<T> makeReady(T value)
    {
        auto st = std::make_shared<detail::FutureState<T>>();
        st->value.emplace(std::move(value));
        st->markReady();
        return Future<T>(st);
    }

    static Future<T> makeFailed(std::exception_ptr e)
    {
        auto st = std::make_shared<detail::FutureState<T>>();
        st->setError(std::move(e));
        st->markReady();
        return Future<T>(st);
    }

    // Internal: whenAll / whenAny ke liye.
    const std::shared_ptr<detail::FutureState<T>>& state() const noexcept { return state_; }

private:
    void require() const
    {
        if (!state_) throw std::logic_error("nova::Future is not valid");
    }

    std::shared_ptr<detail::FutureState<T>> state_;
};

// ============================================================
//  nova::Future<void>
// ============================================================
template <>
class Future<void> {
public:
    using ValueType = void;

    Future() = default;
    explicit Future(std::shared_ptr<detail::FutureState<void>> state) : state_(std::move(state)) {}

    bool valid() const noexcept { return static_cast<bool>(state_); }
    bool isReady() const { return state_ && state_->isReady(); }

    void wait() const
    {
        require();
        state_->wait();
    }

    template <typename Rep, typename Period>
    bool waitFor(std::chrono::duration<Rep, Period> timeout) const
    {
        require();
        return state_->waitFor(timeout);
    }

    void get()
    {
        require();
        state_->wait();
        if (state_->hasError()) std::rethrow_exception(state_->error());
    }

    bool hasError() const
    {
        require();
        return state_->hasError();
    }

    template <typename Fn>
    auto then(Fn fn) const -> Future<std::invoke_result_t<Fn>>
    {
        using R = std::invoke_result_t<Fn>;
        require();
        auto parent = state_;
        auto next = std::make_shared<detail::FutureState<R>>();
        state_->addContinuation([parent, next, fn]() mutable {
            if (parent->hasError()) {
                next->setError(parent->error());
                next->markReady();
                return;
            }
            try {
                if constexpr (std::is_void_v<R>) {
                    fn();
                    next->markReady();
                } else {
                    next->value.emplace(fn());
                    next->markReady();
                }
            } catch (...) {
                next->setError(std::current_exception());
                next->markReady();
            }
        });
        return Future<R>(next);
    }

    template <typename Fn>
    Future<void> catchError(Fn fn) const
    {
        require();
        auto parent = state_;
        auto next = std::make_shared<detail::FutureState<void>>();
        state_->addContinuation([parent, next, fn]() mutable {
            if (!parent->hasError()) {
                next->markReady();
                return;
            }
            try {
                fn(parent->error());
                next->markReady();
            } catch (...) {
                next->setError(std::current_exception());
                next->markReady();
            }
        });
        return Future<void>(next);
    }

    static Future<void> makeReady()
    {
        auto st = std::make_shared<detail::FutureState<void>>();
        st->markReady();
        return Future<void>(st);
    }

    static Future<void> makeFailed(std::exception_ptr e)
    {
        auto st = std::make_shared<detail::FutureState<void>>();
        st->setError(std::move(e));
        st->markReady();
        return Future<void>(st);
    }

    const std::shared_ptr<detail::FutureState<void>>& state() const noexcept { return state_; }

private:
    void require() const
    {
        if (!state_) throw std::logic_error("nova::Future is not valid");
    }

    std::shared_ptr<detail::FutureState<void>> state_;
};

// ============================================================
//  nova::async — fn ko naye (detached) thread par chalao
//
//      auto f = nova::async([]{ return 6 * 7; });
//      auto f2 = nova::async([](int a, int b) { return a + b; }, 3, 4);
// ============================================================
template <typename Fn, typename... Args>
auto async(Fn&& fn, Args&&... args) -> Future<std::invoke_result_t<Fn, Args...>>
{
    using R = std::invoke_result_t<Fn, Args...>;

    auto state = std::make_shared<detail::FutureState<R>>();
    auto bound = std::make_shared<std::tuple<std::decay_t<Fn>, std::decay_t<Args>...>>(
            std::forward<Fn>(fn), std::forward<Args>(args)...);

    std::thread([state, bound]() mutable {
        try {
            if constexpr (std::is_void_v<R>) {
                std::apply([](auto&& f, auto&&... a) { std::invoke(f, a...); }, *bound);
                state->markReady();
            } else {
                state->value.emplace(std::apply(
                        [](auto&& f, auto&&... a) -> R { return std::invoke(f, a...); }, *bound));
                state->markReady();
            }
        } catch (...) {
            state->setError(std::current_exception());
            state->markReady();
        }
    }).detach();

    return Future<R>(state);
}

// ============================================================
//  nova::whenAll — saare futures khatam hone par vector<T>
// ============================================================
template <typename T>
Future<std::vector<T>> whenAll(const std::vector<Future<T>>& futures)
{
    struct Agg {
        std::mutex mutex;
        std::vector<T> results;
        std::size_t remaining = 0;
        std::exception_ptr error;
        bool hasError = false;
        std::shared_ptr<detail::FutureState<std::vector<T>>> out;
    };

    auto agg = std::make_shared<Agg>();
    agg->results.resize(futures.size());
    agg->remaining = futures.size();
    agg->out = std::make_shared<detail::FutureState<std::vector<T>>>();

    if (futures.empty()) {
        agg->out->value.emplace();
        agg->out->markReady();
        return Future<std::vector<T>>(agg->out);
    }

    for (std::size_t i = 0; i < futures.size(); ++i) {
        auto st = futures[i].state();
        if (!st) throw std::invalid_argument("nova::whenAll: invalid Future");
        st->addContinuation([agg, i, st]() {
            bool last = false;
            {
                std::lock_guard<std::mutex> lock(agg->mutex);
                if (st->hasError()) {
                    if (!agg->hasError) {
                        agg->hasError = true;
                        agg->error = st->error();
                    }
                } else {
                    agg->results[i] = std::move(*st->value);
                }
                last = (--agg->remaining == 0);
                if (last) {
                    if (agg->hasError) agg->out->setError(agg->error);
                    else agg->out->value.emplace(std::move(agg->results));
                }
            }
            if (last) agg->out->markReady();
        });
    }

    return Future<std::vector<T>>(agg->out);
}

// ============================================================
//  nova::whenAny — jo pehla khatam ho, wahi value
// ============================================================
template <typename T>
Future<T> whenAny(const std::vector<Future<T>>& futures)
{
    struct Flag {
        std::atomic<bool> taken{false};
    };

    if (futures.empty()) throw std::invalid_argument("nova::whenAny: empty future list");

    auto flag = std::make_shared<Flag>();
    auto out = std::make_shared<detail::FutureState<T>>();

    for (const auto& f : futures) {
        auto st = f.state();
        if (!st) throw std::invalid_argument("nova::whenAny: invalid Future");
        st->addContinuation([flag, out, st]() {
            if (flag->taken.exchange(true)) return;
            if (st->hasError()) out->setError(st->error());
            else out->value.emplace(*st->value);
            out->markReady();
        });
    }

    return Future<T>(out);
}

} // namespace nova
