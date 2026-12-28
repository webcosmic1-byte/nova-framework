# Async (Future, Promise, Task, EventLoop)

Header: `#include <nova/Async.hpp>` (ya alag-alag: `nova/Async/Future.hpp`,
`nova/Async/Promise.hpp`, `nova/Async/Task.hpp`, `nova/Async/EventLoop.hpp`)

Ek jagah: `Future<T>`, `Promise<T>`, `async()`, `whenAll()`, `whenAny()`,
`Task`, `EventLoop`.

## Future / Promise

`Promise<T>` value (ya exception) deta hai, `Future<T>` usko leta hai.
Dono ek hi shared state par baat karte hain — Future copy hota hai, Promise move-only hai.

```cpp
nova::Promise<int> p;
nova::Future<int> f = p.getFuture();

p.setValue(42);        // ya p.setException(std::runtime_error("fail"))
f.get();               // 42 — wait karta hai, error ho to throw karta hai
```

- `f.valid()` — Future kisi state se juda hai ya nahi
- `f.isReady()` — value aa gayi?
- `f.wait()` / `f.waitFor(std::chrono::milliseconds(100))`
- `f.hasError()` — ready hone ke baad matlab rakhta hai
- `p.isReady()`
- `p.setValue(...)` do baar -> `std::logic_error("nova::Promise already satisfied")`
- `nova::makePromise<T>()` -> `{Future<T>, Promise<T>}` ek saath

## async()

`nova::async(fn, args...)` fn ko naye (detached) thread par chalata hai aur `Future<R>` deta hai.

```cpp
auto f = nova::async([]{ return 6 * 7; });
f.get();                                             // 42

auto f2 = nova::async([](int a, int b) { return a + b; }, 20, 22);
f2.get();                                            // 42

auto bad = nova::async([]() -> int { throw std::runtime_error("boom"); });
bad.get();                                           // throw karta hai
```

## then() / catchError()

```cpp
auto f = nova::async([]{ return 20; })
                 .then([](int x) { return x + 22; })          // Future<int>
                 .then([](int x) { return std::to_string(x); }); // Future<std::string>
f.get();     // "42"

auto ok = nova::async([]() -> int { throw std::runtime_error("fail"); })
                 .catchError([](std::exception_ptr) { return -1; });
ok.get();    // -1
```

- `then(fn)` — parent ka error ho to fn nahi chalta, error aage badh jaata hai
- `catchError(fn)` — `fn(std::exception_ptr)` se recover karo
- Continuation usi thread par chalta hai jo promise set karta hai (ya jisne `then` lagaya, agar already ready ho)

## whenAll() / whenAny()

```cpp
std::vector<nova::Future<int>> fs;
for (int i = 0; i < 5; ++i) fs.push_back(nova::async([i]{ return i * i; }));

auto all = nova::whenAll(fs);      // Future<std::vector<int>>
all.get();                         // {0, 1, 4, 9, 16}

auto any = nova::whenAny(fs);      // jo pehla khatam ho
any.get();
```

- `whenAll` — sab khatam hone par; ek bhi fail hua to poora future fail
- `whenAny` — pehla result; khaali list -> `std::invalid_argument`

## Task

Ek kaam ka handle — deferred work, cancel ho sakta hai.

```cpp
nova::Task t([]{ std::cout << "kaam\n"; });
t.run();             // ek baar chalao (exception bahar aata hai)
t.done();            // true

t.cancel();          // cancel — chalne se pehle
t.cancelled();
```

`Task` copy hota hai (state shared) — kisi bhi copy se `cancel()` poore kaam par asar karta hai.

## EventLoop

Single-threaded event loop — `post`, timers, aur `Task` handles.

```cpp
nova::EventLoop loop;

loop.post([]{ std::cout << "baad me\n"; });
loop.setTimeout([]{ std::cout << "100ms baad\n"; }, std::chrono::milliseconds(100));
nova::Task tick = loop.setInterval([]{ ... }, std::chrono::milliseconds(500));
tick.cancel();

loop.run();       // jab tak stop() na ho
loop.runOnce();   // abhi jo ready hai bas wahi (kitne chale, wo return)
loop.drain();     // sab pending khatam hone tak
loop.stop();      // loop rok do (kisi bhi thread se)
```

- `post()`, `setTimeout()`, `setInterval()` kisi bhi thread se call ho sakte hain
- `pending()` — queue + timers me kitna kaam
- `executed()` — ab tak kitne tasks chale
- `running()`, `stopped()`, `reset()`
- `onError(fn)` — task ka exception yahan aata hai, loop nahi rukta
- `drain()` active interval ke saath kabhi khatam nahi hoga — pehle `cancel()` karo

Timers `std::chrono::steady_clock` par chalte hain.
