# Result / Error

Header: `#include <nova/Result.hpp>`

`nova::Result<T, E>` — ya value ya error (C++17 me `std::expected` jaisa). Exception ke
bina error wapas karne ka tareeqa. `nova::Error` default error type hai (message + code).

```cpp
#include <nova/Result.hpp>

nova::Result<int> r = nova::Result<int>::ok(42);
if (r) {                  // ya r.isOk()
    int v = r.value();    // 42
}

nova::Result<int> bad = nova::Result<int>::fail(nova::Error("kuch galat"));
if (bad.isError()) {
    bad.error().message();   // "kuch galat"
    bad.valueOr(0);          // 0
}
```

## Error

```cpp
nova::Error e("file nahi mili");
nova::Error e2(404, "page nahi mila");
e2.code();      // 404
e2.message();   // "page nahi mila"
e2.toString();  // "[404] page nahi mila"
e2.empty();     // false  (code == 0 aur message khaali -> empty)
```

## Result<T, E>

| Method | Kya karta hai |
|---|---|
| `Result<T>::ok(value)` | ok result banata hai |
| `Result<T>::fail(error)` | error result banata hai |
| `isOk()` / `isError()` | status |
| `operator bool` | `if (r)` — ok? |
| `value()` | value deta hai; error ho to `nova::ResultError` throw |
| `error()` | error deta hai; ok ho to `nova::ResultError` throw |
| `valueOr(fallback)` | ok ho to value, warna fallback |
| `operator*` / `operator->` | value tak seedha pahunchna |

`E` kuch bhi ho sakta hai (default `nova::Error`). `E` default-constructible hona chahiye
(Result ke andar ek default `E` rakha jata hai).

```cpp
nova::Result<int, std::string> r = nova::Result<int, std::string>::fail("custom error");
r.error();    // "custom error"
```

## Result<void, E>

Sirf success ya error (koi value nahi):

```cpp
nova::Result<void> ok = nova::Result<void>::ok();
ok.isOk();                                   // true

nova::Result<void> bad = nova::Result<void>::fail(nova::Error("fail ho gaya"));
bad.isError();                               // true
bad.error().message();                       // "fail ho gaya"
```

## ResultError

Galat side chhune par throw hota hai (`std::logic_error` se bana hai):

```cpp
nova::Result<int> r = nova::Result<int>::fail(nova::Error("x"));
r.value();     // -> nova::ResultError throw
```
