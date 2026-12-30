#pragma once

#include <nova/Async/Future.hpp>

#include <exception>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace nova {

// ============================================================
//  nova::Promise<T> — Future ka doosra sira (value dena wala)
//
//  Usage:
//      nova::Promise<int> p;
//      nova::Future<int> f = p.getFuture();
//      p.setValue(42);                 // f.get() -> 42
//
//      p.setException(std::runtime_error("fail"));   // f.get() throw karega
//
//  Promise move-only hai (ek hi baar value deni hoti hai).
//  Doosri baar setValue/setException -> std::logic_error.
// ============================================================
template <typename T>
class Promise {
public:
    Promise() : state_(std::make_shared<detail::FutureState<T>>()) {}

    Promise(Promise&&) noexcept = default;
    Promise& operator=(Promise&&) noexcept = default;
    Promise(const Promise&) = delete;
    Promise& operator=(const Promise&) = delete;

    Future<T> getFuture() const { return Future<T>(state_); }

    void setValue(T value)
    {
        {
            std::lock_guard<std::mutex> lock(state_->mutex_);
            // satisfied_ ek hi critical section me set hota hai; ready_ to
            // markReady() me baad me lagta hai, isliye do thread dono
            // check pass kar leti thin.
            if (satisfied_) throw std::logic_error("nova::Promise already satisfied");
            satisfied_ = true;
            state_->value.emplace(std::move(value));
        }
        state_->markReady();
    }

    void setException(std::exception_ptr e)
    {
        {
            std::lock_guard<std::mutex> lock(state_->mutex_);
            if (satisfied_) throw std::logic_error("nova::Promise already satisfied");
            satisfied_ = true;
            state_->error_ = std::move(e);
        }
        state_->markReady();
    }

    void setException(const std::exception& e) { setException(std::make_exception_ptr(e)); }

    template <typename E,
              typename = std::enable_if_t<!std::is_base_of<std::exception, std::decay_t<E>>::value &&
                                          !std::is_same<std::decay_t<E>, std::exception_ptr>::value>>
    void setException(E&& e)
    {
        setException(std::make_exception_ptr(std::forward<E>(e)));
    }

    bool isReady() const { return state_->isReady(); }

private:
    std::shared_ptr<detail::FutureState<T>> state_;
    bool satisfied_ = false;   // state_->mutex_ ke andar hi padha/likha jaata hai
};

// ============================================================
//  nova::Promise<void> — bas "ho gaya" batane ke liye
// ============================================================
template <>
class Promise<void> {
public:
    Promise() : state_(std::make_shared<detail::FutureState<void>>()) {}

    Promise(Promise&&) noexcept = default;
    Promise& operator=(Promise&&) noexcept = default;
    Promise(const Promise&) = delete;
    Promise& operator=(const Promise&) = delete;

    Future<void> getFuture() const { return Future<void>(state_); }

    void setValue()
    {
        {
            std::lock_guard<std::mutex> lock(state_->mutex_);
            if (satisfied_) throw std::logic_error("nova::Promise already satisfied");
            satisfied_ = true;
        }
        state_->markReady();
    }

    void setException(std::exception_ptr e)
    {
        {
            std::lock_guard<std::mutex> lock(state_->mutex_);
            if (satisfied_) throw std::logic_error("nova::Promise already satisfied");
            satisfied_ = true;
            state_->error_ = std::move(e);
        }
        state_->markReady();
    }

    void setException(const std::exception& e) { setException(std::make_exception_ptr(e)); }

    template <typename E,
              typename = std::enable_if_t<!std::is_base_of<std::exception, std::decay_t<E>>::value &&
                                          !std::is_same<std::decay_t<E>, std::exception_ptr>::value>>
    void setException(E&& e)
    {
        setException(std::make_exception_ptr(std::forward<E>(e)));
    }

    bool isReady() const { return state_->isReady(); }

private:
    std::shared_ptr<detail::FutureState<void>> state_;
    bool satisfied_ = false;   // state_->mutex_ ke andar hi padha/likha jaata hai
};

// ============================================================
//  nova::makePromise<T>() — {Future, Promise} ek saath
//
//      auto [f, p] = nova::makePromise<int>();
//      p.setValue(42);
//      f.get();       // 42
// ============================================================
template <typename T>
std::pair<Future<T>, Promise<T>> makePromise()
{
    Promise<T> promise;
    Future<T> future = promise.getFuture();
    return {std::move(future), std::move(promise)};
}

} // namespace nova
