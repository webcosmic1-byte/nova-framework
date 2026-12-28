// ============================================================
//  nova::CountdownTimer / nova::Cooldown — implementation
// ============================================================

#include <nova/Game/Tween.hpp>

namespace nova {

// ============================================================
//  Timer
// ============================================================

CountdownTimer::CountdownTimer(float seconds, bool repeat)
{
    start(seconds, repeat);
}

void CountdownTimer::start(float seconds, bool repeat)
{
    duration_ = seconds > 0.0f ? seconds : 0.0f;
    remaining_ = duration_;
    repeat_ = repeat;
    running_ = duration_ > 0.0f;
    fires_ = 0;
}

void CountdownTimer::reset()
{
    remaining_ = duration_;
    running_ = duration_ > 0.0f;
    fires_ = 0;
}

void CountdownTimer::stop()
{
    running_ = false;
    remaining_ = 0.0f;
}

bool CountdownTimer::tick(float dt)
{
    if (!running_ || dt <= 0.0f) { return false; }
    remaining_ -= dt;
    if (remaining_ > 0.0f) { return false; }

    ++fires_;
    if (repeat_) {
        remaining_ = duration_;   // agli baar isi cadence par
        return true;
    }
    remaining_ = 0.0f;
    running_ = false;
    return true;
}

float CountdownTimer::progress() const
{
    if (duration_ <= 0.0f) { return 1.0f; }
    const float elapsed = duration_ - remaining_;
    if (elapsed <= 0.0f) { return 0.0f; }
    if (elapsed >= duration_) { return 1.0f; }
    return elapsed / duration_;
}

// ============================================================
//  Cooldown
// ============================================================

Cooldown::Cooldown(float seconds)
{
    setDuration(seconds);
}

void Cooldown::setDuration(float seconds)
{
    duration_ = seconds > 0.0f ? seconds : 0.0f;
    if (remaining_ > duration_) { remaining_ = duration_; }
}

void Cooldown::trigger()
{
    remaining_ = duration_;
}

void Cooldown::reset()
{
    remaining_ = 0.0f;
}

bool Cooldown::tick(float dt)
{
    if (remaining_ <= 0.0f || dt <= 0.0f) { return false; }
    remaining_ -= dt;
    if (remaining_ > 0.0f) { return false; }
    remaining_ = 0.0f;
    return true;   // is tick me ready hua
}

float Cooldown::progress() const
{
    if (duration_ <= 0.0f) { return 1.0f; }
    const float done = duration_ - remaining_;
    if (done <= 0.0f) { return 0.0f; }
    if (done >= duration_) { return 1.0f; }
    return done / duration_;
}

} // namespace nova
