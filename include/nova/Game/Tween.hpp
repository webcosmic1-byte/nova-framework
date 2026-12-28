#pragma once

#include <cmath>

#include <nova/Game/Easing.hpp>
#include <nova/Game/Vec2.hpp>
#include <nova/Game/Vec3.hpp>

namespace nova {

// ============================================================
//  nova::TweenT<T> — ek value ko easing ke saath from -> to le jaana
//
//  Usage:
//      nova::Tween fade(0.0f, 1.0f, 0.5f, nova::Easing::cubicOut);
//      fade.setDelay(0.2f);
//      // har frame:
//      fade.update(dt);
//      float alpha = fade.value();        // 0..1
//
//      nova::TweenVec3 move(nova::Vec3::zero(), nova::Vec3(10, 0, 0), 2.0f);
//      move.setPingPong(true);            // aage-piche
//      move.update(dt);
//      nova::Vec3 pos = move.value();
//
//  update(dt) -> true jab tak chal raha hai, false jab khatam ho gaya.
//  loop / pingPong wale tween kabhi khatam nahi hote (finished() false rehta hai).
// ============================================================
template <typename T>
class TweenT {
public:
    TweenT() = default;
    TweenT(const T& from, const T& to, float duration, Easing::Function easing = Easing::linear)
        : from_(from), to_(to), duration_(duration > 0.0f ? duration : 0.0001f),
          easing_(easing != nullptr ? easing : Easing::linear) {}

    TweenT& setEasing(Easing::Function easing)
    {
        easing_ = easing != nullptr ? easing : Easing::linear;
        return *this;
    }
    TweenT& setDelay(float seconds)
    {
        delay_ = seconds > 0.0f ? seconds : 0.0f;
        return *this;
    }
    TweenT& setLoop(bool loop) { loop_ = loop; return *this; }
    TweenT& setPingPong(bool pingPong) { pingPong_ = pingPong; return *this; }
    TweenT& setFrom(const T& from) { from_ = from; return *this; }
    TweenT& setTo(const T& to) { to_ = to; return *this; }

    // har frame ek baar — false = khatam
    bool update(float dt)
    {
        if (finished_) { return false; }
        if (dt < 0.0f) { dt = 0.0f; }
        elapsed_ += dt;
        if (elapsed_ < delay_) { return true; }
        if (loop_ || pingPong_) { return true; }
        if (elapsed_ - delay_ >= duration_) {
            elapsed_ = delay_ + duration_;
            finished_ = true;
            return false;
        }
        return true;
    }

    void restart()
    {
        elapsed_ = 0.0f;
        finished_ = false;
    }

    void finish()   // seedha end par
    {
        elapsed_ = delay_ + duration_;
        finished_ = true;
    }

    void stop() { finished_ = true; }

    T value() const
    {
        const float eased = easing_(progress());
        return from_ + (to_ - from_) * eased;
    }

    float progress() const   // raw 0..1 (easing se pehle)
    {
        if (elapsed_ <= delay_) { return 0.0f; }
        const float active = elapsed_ - delay_;
        if (pingPong_) {
            const float period = duration_ * 2.0f;
            float phase = std::fmod(active, period);
            if (phase < 0.0f) { phase += period; }
            if (phase <= duration_) { return phase / duration_; }
            return 1.0f - (phase - duration_) / duration_;
        }
        if (loop_) {
            float phase = std::fmod(active, duration_);
            if (phase < 0.0f) { phase += duration_; }
            return phase / duration_;
        }
        const float p = active / duration_;
        return p > 1.0f ? 1.0f : p;
    }

    float easedProgress() const { return easing_(progress()); }

    bool finished() const { return finished_; }
    bool isLooping() const { return loop_ || pingPong_; }
    float duration() const { return duration_; }
    float delay() const { return delay_; }
    float elapsed() const { return elapsed_; }
    const T& from() const { return from_; }
    const T& to() const { return to_; }

private:
    T from_{};
    T to_{};
    float duration_ = 1.0f;
    float elapsed_ = 0.0f;
    float delay_ = 0.0f;
    Easing::Function easing_ = Easing::linear;
    bool loop_ = false;
    bool pingPong_ = false;
    bool finished_ = false;
};

using Tween = TweenT<float>;
using TweenVec2 = TweenT<Vec2>;
using TweenVec3 = TweenT<Vec3>;

// ============================================================
//  nova::CountdownTimer — countdown timer (ek baar ya repeat)
//
//  Usage:
//      nova::CountdownTimer timer(1.5f);           // 1.5 second
//      timer.tick(dt);                    // true = is tick me fire hua
//      timer.remaining();
//
//      nova::CountdownTimer spawn(2.0f, true);     // har 2 second repeat
// ============================================================
class CountdownTimer {
public:
    CountdownTimer() = default;
    explicit CountdownTimer(float seconds, bool repeat = false);

    void start(float seconds, bool repeat = false);
    void reset();     // wahi duration se dobara shuru
    void stop();

    bool tick(float dt);     // true = is tick me fire hua

    bool running() const { return running_; }
    bool finished() const { return !running_ && fires_ > 0; }
    bool repeating() const { return repeat_; }
    float duration() const { return duration_; }
    float remaining() const { return remaining_; }
    float progress() const;   // 0..1
    int fires() const { return fires_; }

private:
    float duration_ = 0.0f;
    float remaining_ = 0.0f;
    bool repeat_ = false;
    bool running_ = false;
    int fires_ = 0;
};

// ============================================================
//  nova::Cooldown — "abhi fire kar sakta hoon?" (skill / attack cooldown)
//
//  Usage:
//      nova::Cooldown attack(0.5f);
//      if (attack.ready()) { attack.trigger(); /* fire */ }
//      // har frame:
//      attack.tick(dt);
// ============================================================
class Cooldown {
public:
    explicit Cooldown(float seconds = 1.0f);

    void setDuration(float seconds);
    float duration() const { return duration_; }

    void trigger();     // cooldown shuru
    void reset();       // turant ready
    bool ready() const { return remaining_ <= 0.0f; }
    bool tick(float dt);    // true = is tick me ready hua
    float remaining() const { return remaining_; }
    float progress() const; // 0 = abhi trigger hua, 1 = ready

private:
    float duration_ = 1.0f;
    float remaining_ = 0.0f;
};

} // namespace nova
