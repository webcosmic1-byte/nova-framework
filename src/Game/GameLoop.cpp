// ============================================================
//  nova::GameLoop — implementation
// ============================================================

#include <nova/Game/GameLoop.hpp>

#include <chrono>

namespace nova {

GameLoop::GameLoop(float fixedStep)
{
    setFixedStep(fixedStep);
}

void GameLoop::setFixedStep(float seconds)
{
    if (seconds > 0.0f) { fixedStep_ = seconds; }
}

void GameLoop::setMaxFrameTime(float seconds)
{
    if (seconds > 0.0f) { maxFrameTime_ = seconds; }
}

void GameLoop::setMaxUpdatesPerFrame(int count)
{
    if (count > 0) { maxUpdatesPerFrame_ = count; }
}

void GameLoop::setUpdate(UpdateCallback callback) { update_ = std::move(callback); }

void GameLoop::setRender(RenderCallback callback) { render_ = std::move(callback); }

int GameLoop::tick(float realDelta)
{
    if (realDelta < 0.0f) { realDelta = 0.0f; }
    if (realDelta > maxFrameTime_) { realDelta = maxFrameTime_; }

    frameTime_ = realDelta;
    accumulator_ += realDelta;

    int updates = 0;
    while (accumulator_ >= fixedStep_ && updates < maxUpdatesPerFrame_) {
        if (update_) { update_(fixedStep_); }
        accumulator_ -= fixedStep_;
        elapsed_ += fixedStep_;
        ++updates;
        ++updates_;
    }

    // bahut lamba frame — bacha hua time chhod do (spiral of death se bachne ke liye)
    if (updates == maxUpdatesPerFrame_ && accumulator_ >= fixedStep_) {
        accumulator_ = 0.0f;
    }

    alpha_ = fixedStep_ > 0.0f ? accumulator_ / fixedStep_ : 0.0f;
    if (render_) { render_(alpha_); }

    ++frames_;

    if (realDelta > 0.0f) {
        const float instant = 1.0f / realDelta;
        fps_ = fps_ <= 0.0f ? instant : fps_ * 0.9f + instant * 0.1f;
    }
    return updates;
}

void GameLoop::run()
{
    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();

    while (running_) {
        const auto now = Clock::now();
        const float delta = std::chrono::duration<float>(now - last).count();
        last = now;
        tick(delta);
    }
}

void GameLoop::run(std::function<double()> clock, int maxFrames)
{
    if (!clock) { return; }
    double last = clock();
    int frames = 0;
    while (running_ && (maxFrames < 0 || frames < maxFrames)) {
        const double now = clock();
        const float delta = static_cast<float>(now - last);
        last = now;
        tick(delta);
        ++frames;
    }
}

void GameLoop::stop() { running_ = false; }

void GameLoop::reset()
{
    accumulator_ = 0.0f;
    alpha_ = 0.0f;
    frameTime_ = 0.0f;
    elapsed_ = 0.0f;
    fps_ = 0.0f;
    frames_ = 0;
    updates_ = 0;
    running_ = true;
}

} // namespace nova
