#pragma once

#include <cstdint>
#include <functional>

namespace nova {

// ============================================================
//  nova::GameLoop — fixed timestep loop (delta time + interpolation)
//
//  Update hamesha fixed dt par chalta hai (1/60 by default), render har frame
//  ek baar — aur usse alpha (0..1) milta hai taaki position interpolate kar sako.
//
//  Usage:
//      nova::GameLoop loop;                  // 60 Hz update
//      loop.setUpdate([](float dt) { /* fixed dt */ });
//      loop.setRender([](float alpha) { /* alpha se interpolate */ });

//      loop.tick(realDeltaSeconds);          // ek frame — kitne update chale, wo return
//
//      // ya poora loop:
//      loop.run();                           // stop() tak chalta hai
//
//  Bade pause (window drag, breakpoint) par realDelta maxFrameTime tak clamp
//  hota hai, aur ek frame me maxUpdatesPerFrame se zyada update nahi chalte.
// ============================================================
class GameLoop {
public:
    using UpdateCallback = std::function<void(float)>;   // fixed dt
    using RenderCallback = std::function<void(float)>;   // interpolation alpha

    explicit GameLoop(float fixedStep = 1.0f / 60.0f);

    void setFixedStep(float seconds);
    float fixedStep() const { return fixedStep_; }

    void setMaxFrameTime(float seconds);
    float maxFrameTime() const { return maxFrameTime_; }

    void setMaxUpdatesPerFrame(int count);
    int maxUpdatesPerFrame() const { return maxUpdatesPerFrame_; }

    void setUpdate(UpdateCallback callback);
    void setRender(RenderCallback callback);

    // ek frame: realDelta = pichhle frame se ab tak ka real time (seconds)
    // return: is frame me kitne fixed update chale
    int tick(float realDelta);

    // poora loop — stop() tak
    void run();                                        // steady_clock use karta hai
    void run(std::function<double()> clock, int maxFrames = -1);   // apni clock (seconds)
    void stop();
    void reset();

    float alpha() const { return alpha_; }          // 0..1 (accumulator / fixedStep)
    float frameTime() const { return frameTime_; }  // aakhri real delta
    float elapsed() const { return elapsed_; }      // total simulated time
    std::uint64_t frames() const { return frames_; }
    std::uint64_t updates() const { return updates_; }
    float fps() const { return fps_; }              // smoothed
    bool running() const { return running_; }

private:
    float fixedStep_ = 1.0f / 60.0f;
    float maxFrameTime_ = 0.25f;
    int maxUpdatesPerFrame_ = 8;
    float accumulator_ = 0.0f;
    float alpha_ = 0.0f;
    float frameTime_ = 0.0f;
    float elapsed_ = 0.0f;
    float fps_ = 0.0f;
    std::uint64_t frames_ = 0;
    std::uint64_t updates_ = 0;
    bool running_ = true;
    UpdateCallback update_;
    RenderCallback render_;
};

} // namespace nova
