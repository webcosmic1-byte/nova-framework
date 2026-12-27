# Thread (concurrency)

Header: `#include <nova/Thread.hpp>` (ya alag-alag: `nova/Thread/Thread.hpp`, `nova/Thread/ThreadPool.hpp`, ...)

Ek jagah: `Thread`, `ThreadPool`, `Mutex` + `Lock`, `RWLock` + `ReadLock`/`WriteLock`,
`ConditionVariable`, `Semaphore`, `Latch`, `Barrier`, `Once`, `Atomic<T>`.

## Thread

```cpp
#include <nova/Thread/Thread.hpp>

nova::Thread t([]{ std::cout << "kaam\n"; });
t.join();                                  // khatam hone ka wait

nova::Thread t2([](int x) { ... }, 42);    // argument ke saath

t.joinable();            // true / false
t.detach();              // alag chhod do
t.id();                  // std::thread::id

nova::Thread::sleepMillis(100);
nova::Thread::sleepFor(std::chrono::milliseconds(100));
nova::Thread::hardwareConcurrency();   // CPU cores (kam se kam 1)
nova::Thread::currentId();
nova::Thread::yield();
```

`nova::Thread` move hota hai (copy nahi). Destructor joinable thread ko join kar deta
hai — `std::thread` ki tarah `std::terminate` nahi hota. Chahiye to pehle `detach()`.
`join()` agar thread joinable nahi hai to kuch nahi karta (throw nahi karta).

## ThreadPool

```cpp
#include <nova/Thread/ThreadPool.hpp>

nova::ThreadPool pool;          // hardware_concurrency() threads
nova::ThreadPool pool(4);       // 4 threads

std::future<int> f = pool.submit([]{ return 6 * 7; });
int answer = f.get();           // 42

auto f2 = pool.submit([](int a, int b) { return a + b; }, 3, 4);
f2.get();                       // 7

pool.size();        // kitne worker threads
pool.pending();     // queue me abhi kitne kaam
pool.isBusy();      // koi kaam chal raha / queued hai?
pool.waitAll();     // saare kaam khatam hone tak wait
pool.shutdown();    // kaam poore karke threads band (destructor bhi karta hai)
pool.isRunning();   // false after shutdown
```

- `submit()` ek `std::future` deta hai — result ya exception wahi se milta hai.
- Shutdown ke baad `submit()` -> `std::runtime_error`.
- `submit()` ke arguments copyable hone chahiye (`std::bind` use hota hai).
- `waitAll()` / `shutdown()` main thread se bulao — worker ke andar se bulaane par deadlock ho sakta hai.
- Pool band karte waqt jo kaam queue me hain wo poore hote hain (graceful).

## Mutex + Lock

```cpp
#include <nova/Thread/Mutex.hpp>

nova::Mutex mutex;
{
    nova::Lock lock(mutex);     // constructor lock, scope khatam -> unlock
    // ... critical section ...
}

mutex.lock(); mutex.unlock();
mutex.tryLock();                // mil gaya -> true
mutex.native();                 // andar ka std::mutex (std::lock_guard ke liye)
```

`nova::Lock` ek hi baar unlock karta hai — `lock.unlock()` se pehle bhi chhoda ja sakta
hai, `lock.ownsLock()` batata hai ki abhi lock hai ya nahi.

## RWLock (reader-writer)

```cpp
#include <nova/Thread/RWLock.hpp>

nova::RWLock lock;

{
    nova::ReadLock read(lock);      // shared — kai readers ek saath
    // padho
}
{
    nova::WriteLock write(lock);    // exclusive — akele
    // likho
}

// manual: lock.lockShared() / tryLockShared() / unlockShared()
//         lock.lockExclusive() / tryLockExclusive() / unlockExclusive()
```

## ConditionVariable

```cpp
#include <nova/Thread/ConditionVariable.hpp>

nova::Mutex mutex;
nova::ConditionVariable cv;
bool ready = false;

// waiter
{
    nova::Lock lock(mutex);
    cv.wait(mutex, [&]{ return ready; });     // ready hone tak wait
}

// notifier
{
    nova::Lock lock(mutex);
    ready = true;
}
cv.notifyAll();      // ya notifyOne()
```

- `wait(mutex)` — mutex pehle se locked hona chahiye (nova::Lock ya std::lock_guard).
- `wait(mutex, predicate)` — predicate true hone tak wait.
- `waitFor(mutex, timeout)` / `waitUntil(mutex, timePoint)` — timeout par `false`.
- `notifyOne()` / `notifyAll()`.

## Semaphore

```cpp
#include <nova/Thread/Semaphore.hpp>

nova::Semaphore sem(2);      // 2 permit

sem.acquire();               // permit na ho to wait
sem.release();               // wapas do
sem.tryAcquire();            // turant mile to true
sem.tryAcquireFor(std::chrono::milliseconds(50));
sem.count();                 // abhi kitne permit
```

## Latch

```cpp
#include <nova/Thread/Latch.hpp>

nova::Latch latch(3);        // 3 threads ka intezaar
latch.countDown();           // har worker kaam khatam hone par
latch.wait();                // count 0 hone tak wait
latch.waitFor(std::chrono::milliseconds(100));   // timeout -> false
latch.count();               // bache hue count
```

Ek baar khulta hai; khulne ke baad `wait()` turant laut aata hai.

## Barrier (reusable)

```cpp
#include <nova/Thread/Barrier.hpp>

nova::Barrier barrier(4);

// har thread:
pehlaHissa();
barrier.arriveAndWait();     // sab aane tak wait
doosraHissa();
```

Har round ke baad reset ho jata hai (Latch se farq). `Barrier(0)` -> `std::invalid_argument`.

## Once

```cpp
#include <nova/Thread/Once.hpp>

nova::Once once;
once.call([&]{ init(); });    // sirf ek hi baar — kai threads bulaaye to bhi
```

`std::call_once` ka wrapper. Agar fn exception throw kare to next call phir se try karega.

## Atomic

```cpp
#include <nova/Thread/Atomic.hpp>

nova::Atomic<int> counter(0);

counter.load();               // padho
counter.store(10);            // likho
counter.exchange(20);         // purana do, naya set karo
counter.fetchAdd(5);          // purana do, 5 jodo
counter.fetchSub(5);
counter.increment();          // ++counter (naya value)
counter.decrement();          // --counter
counter++;  ++counter;  counter += 3;  counter -= 1;

int expected = 20;
counter.compareExchange(expected, 99);   // 20 tha -> 99, true; warna expected me actual

counter.load(std::memory_order_relaxed);        // memory order overload
counter.store(5, std::memory_order_relaxed);
counter.native();             // andar ka std::atomic<int>
nova::isAtomicLockFree<int>();  // lock-free hai?
```

Copy nahi hota (`std::atomic` jaisa hi).
