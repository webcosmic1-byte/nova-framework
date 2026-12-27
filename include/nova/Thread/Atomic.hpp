#pragma once

#include <atomic>
#include <cstdint>
#include <type_traits>

namespace nova {

// ============================================================
//  nova::Atomic<T> — std::atomic ka thoda aasan wrapper
//
//  Usage:
//      nova::Atomic<int> counter(0);
//
//      counter.increment();          // ++counter  (naya value deta hai)
//      counter.decrement();          // --counter
//      counter.fetchAdd(5);          // purana value deta hai
//      counter.load();               // padho
//      counter.store(10);            // likho
//      counter.exchange(20);         // purana value do, naya set karo
//
//      int expected = 20;
//      counter.compareExchange(expected, 25);   // 20 tha -> 25 ho gaya, true
//      // expected ab 25 (jo actual tha)
//
//      counter++;  ++counter;  counter += 3;    // operator bhi chalte hain
//
//  Memory order wale overload: load(order), store(value, order).
//  Copy nahi hota (std::atomic jaisa hi).
// ============================================================
template <typename T>
class Atomic {
public:
    Atomic() noexcept = default;
    explicit Atomic(T value) noexcept : value_(value) {}

    Atomic(const Atomic&) = delete;
    Atomic& operator=(const Atomic&) = delete;

    // ---- load / store ----
    T load() const noexcept { return value_.load(); }
    T load(std::memory_order order) const noexcept { return value_.load(order); }
    void store(T value) noexcept { value_.store(value); }
    void store(T value, std::memory_order order) noexcept { value_.store(value, order); }

    // ---- read-modify-write ----
    T exchange(T value) noexcept { return value_.exchange(value); }

    bool compareExchange(T& expected, T desired) noexcept
    {
        return value_.compare_exchange_strong(expected, desired);
    }

    T fetchAdd(T delta) noexcept { return value_.fetch_add(delta); }
    T fetchSub(T delta) noexcept { return value_.fetch_sub(delta); }
    T fetchAnd(T mask) noexcept { return value_.fetch_and(mask); }
    T fetchOr(T mask) noexcept { return value_.fetch_or(mask); }
    T fetchXor(T mask) noexcept { return value_.fetch_xor(mask); }

    // ---- integral operators ----
    T increment() noexcept { return value_.fetch_add(1) + 1; }   // naya value
    T decrement() noexcept { return value_.fetch_sub(1) - 1; }

    T operator++() noexcept { return increment(); }
    T operator++(int) noexcept { return value_.fetch_add(1); }
    T operator--() noexcept { return decrement(); }
    T operator--(int) noexcept { return value_.fetch_sub(1); }

    T operator+=(T delta) noexcept { return value_.fetch_add(delta) + delta; }
    T operator-=(T delta) noexcept { return value_.fetch_sub(delta) - delta; }

    // ---- underlying ----
    std::atomic<T>& native() noexcept { return value_; }
    const std::atomic<T>& native() const noexcept { return value_; }

private:
    std::atomic<T> value_{};
};

// ============================================================
//  atomic helper: lock-free hai ya nahi
// ============================================================
template <typename T>
inline bool isAtomicLockFree() noexcept
{
    return std::atomic<T>::is_always_lock_free;
}

} // namespace nova
