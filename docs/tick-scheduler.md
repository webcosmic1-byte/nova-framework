# Tick scheduler

Header: `#include <nova/TickScheduler.hpp>`

`nova::TickScheduler` game/app ke **tick** par chalne wale kaam sambhalta hai —
"har 0.5 second ye karo", "3 second baad ye ek baar karo", "har frame ye karo".

**Ye `nova::Scheduler` nahi hai.** Repo me pehle se ek `nova::Scheduler` hai jo
cron-style hai (wall-clock par, `docs/cron.md` dekho). `TickScheduler` ka time
**aap khud** `tick(dt)` se dete ho: koi timer thread nahi, koi `sleep` nahi, koi
system clock nahi. Isliye:

- game loop ke andar seedha fit hota hai (`GameLoop` se `dt` aata hai),
- tests deterministic hain (har tick me dt haath se diya jaata hai),
- pause / slow-mo / fast-forward sab bas ek number badalne ka kaam hai.

```cpp
#include <nova/TickScheduler.hpp>

nova::TickScheduler s;

s.every(0.5, [] { spawnEnemy(); }, "spawn", /*priority*/ 10);   // repeating
s.after(3.0, [] { endLevel(); }, "level-end");                   // one-shot
s.everyFrame([](double dt) { movePlayer(dt); }, "player");       // har tick

// har frame (game loop se dt aata hai):
s.tick(dt);

// ya bada time ek saath — fixed steps me toot jaata hai:
s.advance(2.0, 1.0 / 60.0);
```

## Registration

| API | Kaam |
| --- | --- |
| `every(seconds, fn, name="", priority=0)` | har `seconds` second par `fn()`; `seconds <= 0` (ya NaN) = har tick |
| `after(seconds, fn, name="")` | ek baar, `seconds` baad; phir task hat jaata hai |
| `everyFrame(fn(double dt), name="", priority=0)` | har tick, `dt` ke saath |
| `add(const TickTask&)` | poora control: `interval`, `delay`, `repeating`, `paused`, `priority`, `name`, `fn(dt)` |
| `remove(id)` / `clear()` | hatana / sab hatana |
| `pause(id)` / `resume(id)` / `isPaused(id)` | ek task ko rokna / chalana |
| `has(id)` / `size()` | hai kya / kitne hain |
| `tasks()` | `std::vector<TickTaskInfo>` — priority (zyada pehle), phir id (chhota pehle) |

Sabhi registration functions ek **task id (>= 1)** dete hain. Id kabhi reuse
nahi hota — `clear()` ke baad naye tasks ka id purane se bada hi hoga.

`TickTask` (poora control chahiye to):

```cpp
nova::TickTask task;
task.name      = "custom";
task.interval  = 1.0;      // seconds; 0 = har tick
task.delay     = 0.5;      // pehla run kab; < 0 = "interval jitna"
task.repeating = true;     // false = ek baar chal kar hat jaayega
task.paused    = false;
task.priority  = 7;        // zyada = pehle
task.fn        = [](double dt) { /* ... */ };
s.add(task);
```

## Aage badhana

| API | Kaam |
| --- | --- |
| `tick(dt)` | ek frame. `dt` clamp hota hai, `timeScale` se multiply hota hai, phir due tasks chalte hain |
| `advance(seconds, step=0)` | bade time ko fixed steps me todta hai; `step == 0` -> ek hi `tick(seconds)` |
| `elapsed()` | scheduler ka total (scaled) time |
| `tickCount()` | kitne tick process hue |
| `dt()` | aakhri tick ka dt (clamp + scale ke baad) |

## Config (chainable)

```cpp
s.setMaxDelta(0.25);        // default 0.25 s — bade stall par clamp (spiral of death se bacho)
s.setMaxStepsPerTick(64);   // ek tick me max task-runs (0 = unlimited, default 0)
s.setTimeScale(0.5);        // slow-mo; 2.0 = fast-forward; 0 = time ruk jaata hai
s.setPaused(true);          // poora scheduler pause — tick kuch nahi karta
```

`setMaxDelta` sirf positive finite value leta hai, `setTimeScale` 0 ya positive
finite, `setMaxStepsPerTick` `n >= 0`. Galat value chup-chaap ignore hoti hai
(chain phir bhi chalti rehti hai).

## Rules (jo yaad rakhne layak hai)

1. **Ek tick me ek task sirf ek baar.** Agar `interval` ek tick me kitni baar bhi
   nikal gaya ho, task ek hi baar chalega. Baaki chhoote hue runs
   `stats().missed` me ginte hain — **replay nahi hote**.
   Udaharan: `every(0.5)` + ek `tick(2.0)` -> task ek baar chalta hai,
   `missed` 3 hota hai (1.0, 1.5, 2.0 wale slots).
2. **Order**: `priority` zyada pehle; barabar ho to `id` chhota pehle (yani
   registration order). `tasks()` bhi isi order me aata hai.
3. **Callback ke andar se badlaav safe hai**:
   - `remove(id)` — task isi tick me aur nahi chalega; agar wahi task khud ko
     hata raha hai to bhi theek (removal defer hota hai, tick ke aakhir me
     vector saaf hota hai),
   - `clear()` — sab ud jaata hai,
   - `pause(id)` / `resume(id)` — turant asar,
   - naya `every()`/`after()`/`add()` — **agle** tick se chalega (is tick ka due
     list pehle hi ban chuka hota hai).
4. **Throw karna safe hai.** Callback `throw` kare to scheduler nahi girta:
   `stats().failed` badhta hai, message `lastError()` me aata hai, aur baaki
   tasks chalte rehte hain. Wo task apne schedule par chalta rehta hai.
5. **Galat dt ignore hota hai**: `dt <= 0`, `NaN`, `Inf` -> poora tick skip
   (na time badhta, na `tickCount()`).
6. **`after(0, fn)` agle tick par chalta hai**, register hote hi nahi.
7. **Pause ka matlab**: paused task ka schedule aage nahi badhta. `resume()` ke
   baad agar uska `nextRun` beet chuka hai to wo agle tick me ek baar chalega
   aur beech ke slots `missed` me ginte hain.
8. **`setPaused(true)`** par `tick()` kuch bhi nahi karta — time bhi nahi badhta.
9. **`setTimeScale(0)`** alag cheez hai: tick hota hai, `dt` 0 milta hai,
   `elapsed()` nahi badhta, par due tasks (jaise `everyFrame`) phir bhi chalte hain.
10. **`setMaxStepsPerTick(n)`** se ruke hue tasks `missed` me nahi ginte — wo
    due rehte hain aur agle tick me chalte hain.
11. Scheduler **thread-safe nahi** hai: ek hi thread se use karo.

## Stats

```cpp
struct Stats {
    long long ticks;    // kitne tick process hue
    long long runs;     // kitni baar callbacks chale
    long long missed;   // interval nikal gaya lekin run nahi hua
    double    busyMs;   // callbacks me kitna time gaya (ms, wall clock)
    long long failed;   // kitne callbacks throw kiye
};
```

`stats()` snapshot deta hai, `resetStats()` in sab ko (aur `tickCount()` ko)
zero kar deta hai — par `elapsed()` aur registered tasks waisi hi rehti hain.
`lastError()` aakhri exception ka message deta hai (reset se saaf).

`describe()` ek human-readable summary deta hai — ek line jisme counts/config
hain, aur neeche har task ki ek line (id, naam, interval, next run, runs,
priority, repeating/one-shot, paused):

```
TickScheduler: 2 task(s), paused=no, elapsed=4.000s, dt=0.017s, ticks=240, runs=13, missed=0, failed=0, busyMs=0.05, maxDelta=0.25s, maxSteps=0, timeScale=1
  #1 "spawn" interval=0.500s next=4.500s runs=8 priority=0 repeating
  #2 "save" interval=1.000s next=5.000s runs=4 priority=0 repeating
```

## GameLoop ke saath

```cpp
nova::GameLoop loop(1.0f / 60.0f);
nova::TickScheduler scheduler;

scheduler.attach(loop);      // loop.setUpdate([this](float dt) { tick(dt); })
loop.tick(realDeltaSeconds); // har fixed update par scheduler ka ek tick
```

`attach()` `GameLoop::setUpdate()` hook use karta hai (wahi ek hook hai jo fixed
`dt` deta hai). Dhyan rakhne wali baatein:

- ye loop ka **purana update callback replace** kar deta hai (pehle set kiya tha
  to wo chala jaayega),
- scheduler ko loop se **zyada jeena** chahiye — lambda `this` pakadta hai,
- `GameLoop` khud frame delta ko `maxFrameTime` par clamp karta hai aur har
  update ka `dt` `fixedStep` hota hai, to `TickScheduler::setMaxDelta` ka clamp
  upar se lag jaata hai (harmless) — chahein to `setMaxDelta(fixedStep)` kar do.

Agar `GameLoop` ke andar koi aur update kaam bhi chahiye, to `attach()` use na
karo aur seedha `loop.setUpdate([&](float dt) { scheduler.tick(dt); apnaKaam(dt); })`
likh lo.

## Example

`examples/tick_scheduler.cpp` — 0.5 s "spawn", 1 s "save", ek everyFrame
distance counter, aur 3 s par ek one-shot; 240 frames chala kar `describe()`
print karta hai.

## Tests

`tests/Game/TickSchedulerTest.cpp` — sab deterministic (koi wall-clock wait
nahi): `every` ka tick timing, one-shot, `after(0)`, `everyFrame` ka dt,
priority order, pause/resume, callback ke andar remove/clear/add, maxSteps,
maxDelta clamp, timeScale, missed counting, exception safety, galat dt,
`advance`, `add(TickTask)`, `stats`/`describe`, `attach(GameLoop)`, aur
`Config/Features.hpp` ke checks.
