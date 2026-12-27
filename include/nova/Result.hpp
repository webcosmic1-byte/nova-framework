#pragma once

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace nova {

// ============================================================
//  nova::Error — ek error ka message + optional code
//
//  Usage:
//      nova::Error e("file nahi mili");
//      nova::Error e2(404, "page nahi mila");
//      e2.code();      // 404
//      e2.message();   // "page nahi mila"
//      e2.toString();  // "[404] page nahi mila"
//      e2.empty();     // false (khaali error nahi)
// ============================================================
class Error {
public:
    Error() = default;
    Error(const char* message);
    explicit Error(const std::string& message);
    Error(int code, const std::string& message);

    int code() const noexcept { return code_; }
    const std::string& message() const noexcept { return message_; }
    bool empty() const noexcept { return code_ == 0 && message_.empty(); }

    std::string toString() const;

private:
    int code_ = 0;
    std::string message_;
};

// Result me galat side chhune par ye exception aata hai (value() jab error ho, error() jab ok ho)
class ResultError : public std::logic_error {
public:
    explicit ResultError(const std::string& what) : std::logic_error(what) {}
};

// ============================================================
//  nova::Result<T, E> — ya value ya error (std::expected jaisa, C++17 me)
//
//  Usage:
//      nova::Result<int> r = nova::Result<int>::ok(42);
//      r.isOk();        // true
//      r.value();       // 42
//      if (r) { ... }   // ok?
//
//      nova::Result<int> bad = nova::Result<int>::fail(nova::Error("kuch galat"));
//      bad.isError();   // true
//      bad.error().message();   // "kuch galat"
//      bad.valueOr(0);          // 0
//
//      // galat side chhune par nova::ResultError throw hota hai
//
//  void (bas success/fail) ke liye: nova::Result<void>
// ============================================================
template <typename T, typename E = Error>
class Result {
private:
    struct OkTag {};
    struct FailTag {};

    Result(OkTag, T value) : value_(std::move(value)) {}
    Result(FailTag, E error) : error_(std::move(error)) {}

    std::optional<T> value_;
    E error_{};

public:
    using ValueType = T;
    using ErrorType = E;

    static Result ok(T value) { return Result(OkTag{}, std::move(value)); }
    static Result fail(E error) { return Result(FailTag{}, std::move(error)); }

    bool isOk() const noexcept { return value_.has_value(); }
    bool isError() const noexcept { return !value_.has_value(); }
    explicit operator bool() const noexcept { return isOk(); }

    // ---- value (error ho to ResultError) ----
    T& value()
    {
        if (!value_) throw ResultError("Result: value nahi hai (error hai)");
        return *value_;
    }
    const T& value() const
    {
        if (!value_) throw ResultError("Result: value nahi hai (error hai)");
        return *value_;
    }

    // ---- error (ok ho to ResultError) ----
    E& error()
    {
        if (value_) throw ResultError("Result: error nahi hai (ok hai)");
        return error_;
    }
    const E& error() const
    {
        if (value_) throw ResultError("Result: error nahi hai (ok hai)");
        return error_;
    }

    T valueOr(const T& fallback) const { return value_ ? *value_ : fallback; }

    T& operator*() { return value(); }
    const T& operator*() const { return value(); }
    T* operator->() { return &value(); }
    const T* operator->() const { return &value(); }
};

// ============================================================
//  nova::Result<void, E> — sirf success ya error (koi value nahi)
//
//  Usage:
//      nova::Result<void> r = nova::Result<void>::ok();
//      r.isOk();                                  // true
//      nova::Result<void> bad = nova::Result<void>::fail(nova::Error("fail"));
// ============================================================
template <typename E>
class Result<void, E> {
private:
    struct OkTag {};
    struct FailTag {};

    Result(OkTag) : ok_(true) {}
    Result(FailTag, E error) : ok_(false), error_(std::move(error)) {}

    bool ok_;
    E error_{};

public:
    using ValueType = void;
    using ErrorType = E;

    static Result ok() { return Result(OkTag{}); }
    static Result fail(E error) { return Result(FailTag{}, std::move(error)); }

    bool isOk() const noexcept { return ok_; }
    bool isError() const noexcept { return !ok_; }
    explicit operator bool() const noexcept { return ok_; }

    E& error()
    {
        if (ok_) throw ResultError("Result: error nahi hai (ok hai)");
        return error_;
    }
    const E& error() const
    {
        if (ok_) throw ResultError("Result: error nahi hai (ok hai)");
        return error_;
    }
};

} // namespace nova
