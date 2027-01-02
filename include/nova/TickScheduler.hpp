#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <nova/Game/GameLoop.hpp>

namespace nova {

// ============================================================
//  nova::TickScheduler — game/app tick scheduler
//
//  NOTE: repo me ek aur class hai `nova::Scheduler` (cron-style, wall-clock par
//  chalti hai). Ye alag cheez hai — iska time aap khud `tick(dt)` se dete ho,
//  koi timer thread nahi, koi wall clock nahi. Isliye tests deterministic hain
//  aur game loop ke andar seedha fit hota hai.
//
//  Usage:
//      nova::TickScheduler s;
//      s.every(0.5, [] { spawnEnemy(); }, "spawn", /*priority*/ 10);
//      s.after(3.0, [] { endLevel(); }, "level-end");
//      s.everyFrame([](double dt) { movePlayer(dt); }, "player");
//
//      // har frame (game loop se dt aata hai):
//      s.tick(dt);
//
//      // ya bada time ek saath (fixed steps me tootta hai):
//      s.advance(2.0, 1.0 / 60.0);
//
//  Semantics (jo baat yaad rakhni hai):
//    - Task ka interval ek tick me kitni baar bhi nikal gaya ho, wo us tick me
//      SIRF EK BAAR chalta hai. Baaki chhoote hue runs `stats().missed` me
//      ginte hain, replay nahi hote (spiral of death se bachne ke liye).
//    - Due tasks ka order: `priority` zyada pehle, barabar ho to `id` chhota
//      pehle (yani registration order).
//    - Apne hi callback ke andar `remove(id)` / `clear()` / `pause(id)` /
//      `resume(id)` / naya task add karna safe hai. Removed task isi tick me
//      aur nahi chalega; naya add kiya hua task AGLE tick se chalega.
//    - Callback throw kare to scheduler nahi girta: `stats().failed` badhta hai,
//      message `lastError()` me aata hai, baaki tasks chalte rehte hain.
//    - `tick(dt)` me dt <= 0, NaN ya Inf -> poora tick ignore (kuch nahi hota).
//      dt maxDelta par clamp hota hai, phir timeScale se multiply hota hai.
//    - `setPaused(true)` par tick kuch nahi karta (time bhi nahi badhta).
//    - Scheduler ek hi thread se use karein (koi lock nahi hai).
// ============================================================

// Ek registered task ki poori definition — `add()` ke liye.
struct TickTask {
    std::string name;
    std::function<void(double)> fn;   // dt (clamped + scaled) ke saath

    // seconds; 0 = har tick (everyFrame jaisa)
    double interval = 0.0;

    // pehla run kab (seconds me). < 0 = "interval jitna" (everyFrame me 0)
    double delay = -1.0;

    bool repeating = true;            // false = ek baar chal kar hat jaata hai
    bool paused = false;
    int priority = 0;                 // zyada = pehle
};

// Introspection ke liye (tasks() se milta hai).
struct TickTaskInfo {
    int id = 0;
    std::string name;
    double interval = 0.0;
    double nextRun = 0.0;             // scheduler ke elapsed() time me
    long long runs = 0;
    bool repeating = true;
    bool paused = false;
    int priority = 0;
};

class TickScheduler {
public:
    struct Stats {
        long long ticks = 0;      // kitne tick process hue
        long long runs = 0;       // kitni baar task callbacks chale
        long long missed = 0;     // interval nikal gaya lekin run nahi hua
        double busyMs = 0.0;      // callbacks me kitna time gaya (ms)
        long long failed = 0;     // kitne callbacks throw kiye
    };

    TickScheduler();

    // ---- registration (sab id >= 1 dete hain) ----
    int every(double seconds, std::function<void()> fn,
              const std::string& name = "", int priority = 0);
    int after(double seconds, std::function<void()> fn,
              const std::string& name = "");
    int everyFrame(std::function<void(double)> fn,
                   const std::string& name = "", int priority = 0);
    int add(const TickTask& task);

    bool remove(int id);
    void clear();

    bool pause(int id);
    bool resume(int id);
    bool isPaused(int id) const;

    bool has(int id) const;
    std::size_t size() const;

    // priority (zyada pehle) -> id (chhota pehle) order me
    std::vector<TickTaskInfo> tasks() const;

    // ---- advancing ----
    void tick(double dtSeconds);
    void advance(double seconds, double step = 0.0);

    double elapsed() const { return elapsed_; }
    long long tickCount() const { return ticks_; }
    double dt() const { return lastDt_; }

    // ---- config (chainable) ----
    TickScheduler& setMaxDelta(double seconds);
    TickScheduler& setMaxStepsPerTick(int n);
    TickScheduler& setTimeScale(double scale);
    TickScheduler& setPaused(bool paused);

    double maxDelta() const { return maxDelta_; }
    int maxStepsPerTick() const { return maxStepsPerTick_; }
    double timeScale() const { return timeScale_; }
    bool paused() const { return paused_; }

    // ---- stats ----
    Stats stats() const;
    void resetStats();
    const std::string& lastError() const { return lastError_; }

    // logs ke liye ek line + per-task lines
    std::string describe() const;

    // ---- integration ----
    // GameLoop me `setUpdate(fn)` hook hota hai (fixed dt ke saath aata hai) —
    // wahi use hota hai. Dhyan: ye loop ka purana update callback replace kar
    // dega, aur scheduler ko loop se zyada jeena chahiye (lambda `this` pakadta hai).
    void attach(GameLoop& loop);

private:
    struct Task {
        int id = 0;
        std::string name;
        std::function<void(double)> fn;
        double interval = 0.0;
        double nextRun = 0.0;
        long long runs = 0;
        bool repeating = true;
        bool paused = false;
        int priority = 0;
        bool dead = false;
    };

    std::vector<Task> tasks_;
    std::vector<int> pendingRemovals_;

    int nextId_ = 1;
    double elapsed_ = 0.0;
    double lastDt_ = 0.0;
    double maxDelta_ = 0.25;
    double timeScale_ = 1.0;
    int maxStepsPerTick_ = 0;
    bool paused_ = false;

    long long ticks_ = 0;
    long long runs_ = 0;
    long long missed_ = 0;
    long long failed_ = 0;
    double busyMs_ = 0.0;
    std::string lastError_;

    int tickDepth_ = 0;      // tick ke andar hain? (removal defer karne ke liye)

    int indexOf(int id) const;
    void runDue(double dt);
    void applyPending();
    void compact();
};

} // namespace nova
