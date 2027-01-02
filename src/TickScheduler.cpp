// ============================================================
//  nova::TickScheduler — implementation
// ============================================================

#include <nova/TickScheduler.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <iomanip>
#include <sstream>

namespace nova {

namespace {

// float/double ki tulna me ek chhota buffer — 0.2 ko 5 baar jodne par
// elapsed 1.0000000000000002 banta hai, nextRun 1.0 hai. Bina iske task ek
// tick late chalta aur test flaky hote.
const double kTickEps = 1e-9;

bool isFinitePositive(double value)
{
    return std::isfinite(value) && value > 0.0;
}

} // namespace

TickScheduler::TickScheduler() = default;

// ---- registration ----

int TickScheduler::every(double seconds, std::function<void()> fn,
                         const std::string& name, int priority)
{
    TickTask task;
    task.name = name;
    task.priority = priority;
    task.interval = isFinitePositive(seconds) ? seconds : 0.0;   // <= 0 / NaN = har tick
    task.delay = -1.0;                                          // = interval
    task.repeating = true;
    if (fn) {
        task.fn = [wrapped = std::move(fn)](double) { wrapped(); };
    }
    return add(task);
}

int TickScheduler::after(double seconds, std::function<void()> fn, const std::string& name)
{
    TickTask task;
    task.name = name;
    task.interval = isFinitePositive(seconds) ? seconds : 0.0;
    task.delay = task.interval;      // after(0, ...) -> nextRun = abhi, agle tick par chalega
    task.repeating = false;
    if (fn) {
        task.fn = [wrapped = std::move(fn)](double) { wrapped(); };
    }
    return add(task);
}

int TickScheduler::everyFrame(std::function<void(double)> fn,
                              const std::string& name, int priority)
{
    TickTask task;
    task.name = name;
    task.priority = priority;
    task.interval = 0.0;             // 0 = har tick
    task.delay = 0.0;                // pehle tick se hi
    task.repeating = true;
    task.fn = std::move(fn);
    return add(task);
}

int TickScheduler::add(const TickTask& task)
{
    Task t;
    t.id = nextId_++;
    t.name = task.name;
    t.fn = task.fn;
    t.interval = isFinitePositive(task.interval) ? task.interval : 0.0;
    t.repeating = task.repeating;
    t.paused = task.paused;
    t.priority = task.priority;

    const double delay = (std::isfinite(task.delay) && task.delay >= 0.0)
                             ? task.delay
                             : t.interval;
    t.nextRun = elapsed_ + delay;

    tasks_.push_back(std::move(t));
    return tasks_.back().id;
}

// ---- lookup / removal ----

int TickScheduler::indexOf(int id) const
{
    for (std::size_t i = 0; i < tasks_.size(); ++i) {
        if (tasks_[i].id == id) { return static_cast<int>(i); }
    }
    return -1;
}

bool TickScheduler::remove(int id)
{
    const int index = indexOf(id);
    if (index < 0) { return false; }
    tasks_[static_cast<std::size_t>(index)].dead = true;

    if (tickDepth_ > 0) {
        // Callback ke andar se remove hua — vector ko abhi chhedte nahi, tick ke
        // aakhir me saaf karte hain.
        pendingRemovals_.push_back(id);
        return true;
    }
    compact();
    return true;
}

void TickScheduler::clear()
{
    // Vector seedha khali kar dete hain: due list ids rakhti hai (pointer nahi)
    // aur callback ka std::function copy hokar chalta hai, isliye callback ke
    // andar se clear() bhi safe hai.
    tasks_.clear();
    pendingRemovals_.clear();
}

bool TickScheduler::pause(int id)
{
    const int index = indexOf(id);
    if (index < 0) { return false; }
    tasks_[static_cast<std::size_t>(index)].paused = true;
    return true;
}

bool TickScheduler::resume(int id)
{
    const int index = indexOf(id);
    if (index < 0) { return false; }
    tasks_[static_cast<std::size_t>(index)].paused = false;
    return true;
}

bool TickScheduler::isPaused(int id) const
{
    const int index = indexOf(id);
    if (index < 0) { return false; }
    return tasks_[static_cast<std::size_t>(index)].paused;
}

bool TickScheduler::has(int id) const { return indexOf(id) >= 0; }

std::size_t TickScheduler::size() const { return tasks_.size(); }

std::vector<TickTaskInfo> TickScheduler::tasks() const
{
    std::vector<const Task*> ordered;
    ordered.reserve(tasks_.size());
    for (const Task& t : tasks_) {
        if (!t.dead) { ordered.push_back(&t); }
    }
    std::sort(ordered.begin(), ordered.end(), [](const Task* a, const Task* b) {
        if (a->priority != b->priority) { return a->priority > b->priority; }
        return a->id < b->id;
    });

    std::vector<TickTaskInfo> out;
    out.reserve(ordered.size());
    for (const Task* t : ordered) {
        TickTaskInfo info;
        info.id = t->id;
        info.name = t->name;
        info.interval = t->interval;
        info.nextRun = t->nextRun;
        info.runs = t->runs;
        info.repeating = t->repeating;
        info.paused = t->paused;
        info.priority = t->priority;
        out.push_back(std::move(info));
    }
    return out;
}

// ---- config ----

TickScheduler& TickScheduler::setMaxDelta(double seconds)
{
    if (isFinitePositive(seconds)) { maxDelta_ = seconds; }
    return *this;
}

TickScheduler& TickScheduler::setMaxStepsPerTick(int n)
{
    if (n >= 0) { maxStepsPerTick_ = n; }
    return *this;
}

TickScheduler& TickScheduler::setTimeScale(double scale)
{
    if (std::isfinite(scale) && scale >= 0.0) { timeScale_ = scale; }
    return *this;
}

TickScheduler& TickScheduler::setPaused(bool paused)
{
    paused_ = paused;
    return *this;
}

// ---- advancing ----

void TickScheduler::tick(double dtSeconds)
{
    if (!std::isfinite(dtSeconds) || dtSeconds <= 0.0) { return; }   // NaN / negative ignore
    if (paused_) { return; }                                        // paused scheduler: kuch nahi

    double dt = dtSeconds;
    if (dt > maxDelta_) { dt = maxDelta_; }                         // spiral of death se bacho

    double scaled = dt * timeScale_;
    if (!std::isfinite(scaled) || scaled < 0.0) { scaled = 0.0; }

    lastDt_ = scaled;
    elapsed_ += scaled;
    ++ticks_;

    ++tickDepth_;
    runDue(scaled);
    --tickDepth_;

    if (tickDepth_ == 0) { applyPending(); }
}

void TickScheduler::runDue(double dt)
{
    // due list pehle hi bana lete hain — callback ke andar add kiya hua task is
    // tick me nahi chalega.
    std::vector<const Task*> ordered;
    ordered.reserve(tasks_.size());
    for (const Task& t : tasks_) {
        if (t.dead || t.paused) { continue; }
        if (t.nextRun <= elapsed_ + kTickEps) { ordered.push_back(&t); }
    }
    if (ordered.empty()) { return; }

    std::sort(ordered.begin(), ordered.end(), [](const Task* a, const Task* b) {
        if (a->priority != b->priority) { return a->priority > b->priority; }
        return a->id < b->id;
    });

    std::vector<int> dueIds;
    dueIds.reserve(ordered.size());
    for (const Task* t : ordered) { dueIds.push_back(t->id); }

    int steps = 0;
    for (int id : dueIds) {
        if (maxStepsPerTick_ > 0 && steps >= maxStepsPerTick_) { break; }

        int index = indexOf(id);
        if (index < 0) { continue; }                       // beech me clear() ho gaya
        if (tasks_[static_cast<std::size_t>(index)].dead) { continue; }
        if (tasks_[static_cast<std::size_t>(index)].paused) { continue; }

        ++steps;
        ++runs_;

        // fn ki COPY banate hain: callback ke andar remove()/clear() ho jaye to
        // bhi chal raha std::function zinda rehta hai.
        const std::function<void(double)> fn = tasks_[static_cast<std::size_t>(index)].fn;
        tasks_[static_cast<std::size_t>(index)].runs++;

        const auto started = std::chrono::steady_clock::now();
        try {
            if (fn) { fn(dt); }
        } catch (const std::exception& error) {
            ++failed_;
            lastError_ = error.what();
        } catch (...) {
            ++failed_;
            lastError_ = "unknown exception";
        }
        const auto finished = std::chrono::steady_clock::now();
        busyMs_ += std::chrono::duration<double, std::milli>(finished - started).count();

        // Callback ne vector badal diya ho sakta hai -> id se dobara dhoondho.
        index = indexOf(id);
        if (index < 0) { continue; }
        Task& task = tasks_[static_cast<std::size_t>(index)];
        if (task.dead) { continue; }

        if (!task.repeating) {
            task.dead = true;                     // one-shot: ek baar, phir khatam
            continue;
        }
        if (task.interval > 0.0) {
            double next = task.nextRun + task.interval;
            if (next <= elapsed_ + kTickEps) {
                // interval kitni baar nikal gaya — sab ek saath count, replay nahi.
                const double late = (elapsed_ - next) / task.interval;
                long long skipped = static_cast<long long>(std::floor(late + kTickEps)) + 1;
                if (skipped > 0) {
                    missed_ += skipped;
                    next += static_cast<double>(skipped) * task.interval;
                }
            }
            task.nextRun = next;
        } else {
            task.nextRun = elapsed_;              // har tick wala task
        }
    }
}

void TickScheduler::applyPending()
{
    if (!pendingRemovals_.empty()) {
        for (int id : pendingRemovals_) {
            const int index = indexOf(id);
            if (index >= 0) { tasks_[static_cast<std::size_t>(index)].dead = true; }
        }
        pendingRemovals_.clear();
    }
    compact();
}

void TickScheduler::compact()
{
    tasks_.erase(std::remove_if(tasks_.begin(), tasks_.end(),
                                [](const Task& t) { return t.dead; }),
                 tasks_.end());
}

void TickScheduler::advance(double seconds, double step)
{
    if (!isFinitePositive(seconds)) { return; }
    if (!isFinitePositive(step)) {
        tick(seconds);                       // step 0 -> ek hi tick
        return;
    }

    double remaining = seconds;
    int guard = 0;
    while (remaining > kTickEps && guard < 1000000) {
        const double dt = remaining < step ? remaining : step;
        tick(dt);
        remaining -= dt;
        ++guard;
    }
    if (remaining > kTickEps) { tick(remaining); }   // guard lag gaya
}

// ---- stats ----

TickScheduler::Stats TickScheduler::stats() const
{
    Stats out;
    out.ticks = ticks_;
    out.runs = runs_;
    out.missed = missed_;
    out.busyMs = busyMs_;
    out.failed = failed_;
    return out;
}

void TickScheduler::resetStats()
{
    // NOTE: ticks (yani tickCount()) bhi zero ho jaata hai, elapsed() nahi —
    // elapsed scheduler ka apna time hai, wo chalta rehta hai.
    ticks_ = 0;
    runs_ = 0;
    missed_ = 0;
    failed_ = 0;
    busyMs_ = 0.0;
    lastError_.clear();
}

std::string TickScheduler::describe() const
{
    const Stats s = stats();

    std::ostringstream out;
    out << std::fixed;
    out << "TickScheduler: " << tasks_.size() << " task(s)"
        << ", paused=" << (paused_ ? "yes" : "no")
        << ", elapsed=" << std::setprecision(3) << elapsed_ << "s"
        << ", dt=" << std::setprecision(3) << lastDt_ << "s"
        << ", ticks=" << s.ticks
        << ", runs=" << s.runs
        << ", missed=" << s.missed
        << ", failed=" << s.failed
        << ", busyMs=" << std::setprecision(2) << s.busyMs
        << ", maxDelta=" << std::setprecision(2) << maxDelta_ << "s"
        << ", maxSteps=" << maxStepsPerTick_
        << ", timeScale=" << timeScale_;

    for (const TickTaskInfo& t : tasks()) {
        out << "\n  #" << t.id;
        if (!t.name.empty()) { out << " \"" << t.name << "\""; }
        out << " interval=" << std::setprecision(3) << t.interval << "s"
            << " next=" << t.nextRun << "s"
            << " runs=" << t.runs
            << " priority=" << t.priority
            << " " << (t.repeating ? "repeating" : "one-shot");
        if (t.paused) { out << " (paused)"; }
    }

    if (!lastError_.empty()) { out << "\n  lastError: " << lastError_; }
    return out.str();
}

// ---- integration ----

void TickScheduler::attach(GameLoop& loop)
{
    // GameLoop ka `setUpdate` fixed dt (float) ke saath har update par aata hai —
    // bilkul wahi hamara tick hai. GameLoop khud frame delta ko maxFrameTime par
    // clamp karta hai, to double clamping ho jaati hai (harmless).
    loop.setUpdate([this](float fixedDt) { this->tick(static_cast<double>(fixedDt)); });
}

} // namespace nova
