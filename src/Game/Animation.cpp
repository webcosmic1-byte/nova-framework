// ============================================================
//  nova::Game animation — implementation
// ============================================================

#include <nova/Game/Animation.hpp>

#include <algorithm>
#include <cmath>

namespace nova {

namespace {

float clampUnit(float value)
{
    if (value < 0.0f) { return 0.0f; }
    if (value > 1.0f) { return 1.0f; }
    return value;
}

float wrapTime(float time, float duration)
{
    if (duration <= 0.0f) { return 0.0f; }
    float wrapped = std::fmod(time, duration);
    if (wrapped < 0.0f) { wrapped += duration; }
    return wrapped;
}

} // namespace

// ============================================================
//  AnimationPose
// ============================================================

float AnimationPose::floatValue(const std::string& property, float fallback) const
{
    const auto it = floats.find(property);
    return it == floats.end() ? fallback : it->second;
}

Vec3 AnimationPose::vec3Value(const std::string& property, const Vec3& fallback) const
{
    const auto it = vectors.find(property);
    return it == vectors.end() ? fallback : it->second;
}

AnimationPose blendPoses(const AnimationPose& a, const AnimationPose& b, float t)
{
    const float blend = clampUnit(t);
    AnimationPose result;

    for (const auto& entry : a.floats) {
        const auto other = b.floats.find(entry.first);
        const float to = other == b.floats.end() ? entry.second : other->second;
        result.floats[entry.first] = entry.second + (to - entry.second) * blend;
    }
    for (const auto& entry : b.floats) {
        if (a.floats.find(entry.first) == a.floats.end()) { result.floats[entry.first] = entry.second; }
    }

    for (const auto& entry : a.vectors) {
        const auto other = b.vectors.find(entry.first);
        const Vec3 to = other == b.vectors.end() ? entry.second : other->second;
        result.vectors[entry.first] = entry.second.lerp(to, blend);
    }
    for (const auto& entry : b.vectors) {
        if (a.vectors.find(entry.first) == a.vectors.end()) { result.vectors[entry.first] = entry.second; }
    }
    return result;
}

// ============================================================
//  AnimationClip
// ============================================================

AnimationClip::AnimationClip(const std::string& name, float duration, bool loop)
    : name_(name), duration_(duration), loop_(loop)
{
}

float AnimationClip::duration() const
{
    if (duration_ > 0.0f) { return duration_; }
    float longest = 0.0f;
    for (const auto& track : floatTracks_) { longest = std::max(longest, track.second.endTime()); }
    for (const auto& track : vec3Tracks_) { longest = std::max(longest, track.second.endTime()); }
    return longest;
}

KeyframeTrack<float>& AnimationClip::floatTrack(const std::string& property)
{
    for (auto& entry : floatTracks_) {
        if (entry.first == property) { return entry.second; }
    }
    floatTracks_.emplace_back(property, KeyframeTrack<float>{});
    return floatTracks_.back().second;
}

KeyframeTrack<Vec3>& AnimationClip::vec3Track(const std::string& property)
{
    for (auto& entry : vec3Tracks_) {
        if (entry.first == property) { return entry.second; }
    }
    vec3Tracks_.emplace_back(property, KeyframeTrack<Vec3>{});
    return vec3Tracks_.back().second;
}

const KeyframeTrack<float>* AnimationClip::findFloatTrack(const std::string& property) const
{
    for (const auto& entry : floatTracks_) {
        if (entry.first == property) { return &entry.second; }
    }
    return nullptr;
}

const KeyframeTrack<Vec3>* AnimationClip::findVec3Track(const std::string& property) const
{
    for (const auto& entry : vec3Tracks_) {
        if (entry.first == property) { return &entry.second; }
    }
    return nullptr;
}

std::vector<std::string> AnimationClip::floatProperties() const
{
    std::vector<std::string> names;
    for (const auto& entry : floatTracks_) { names.push_back(entry.first); }
    return names;
}

std::vector<std::string> AnimationClip::vec3Properties() const
{
    std::vector<std::string> names;
    for (const auto& entry : vec3Tracks_) { names.push_back(entry.first); }
    return names;
}

float AnimationClip::sampleFloat(const std::string& property, float time, float fallback) const
{
    const KeyframeTrack<float>* track = findFloatTrack(property);
    return track == nullptr ? fallback : track->sample(time);
}

Vec3 AnimationClip::sampleVec3(const std::string& property, float time, const Vec3& fallback) const
{
    const KeyframeTrack<Vec3>* track = findVec3Track(property);
    return track == nullptr ? fallback : track->sample(time);
}

AnimationPose AnimationClip::sample(float time) const
{
    AnimationPose pose;
    for (const auto& entry : floatTracks_) { pose.floats[entry.first] = entry.second.sample(time); }
    for (const auto& entry : vec3Tracks_) { pose.vectors[entry.first] = entry.second.sample(time); }
    return pose;
}

// ============================================================
//  AnimationPlayer
// ============================================================

void AnimationPlayer::play(const AnimationClip* clip, bool restart)
{
    clip_ = clip;
    if (clip_ == nullptr) {
        finished_ = false;
        time_ = 0.0f;
        return;
    }
    loop_ = clip_->loop();
    if (restart) {
        time_ = 0.0f;
        finished_ = false;
    }
}

void AnimationPlayer::stop()
{
    clip_ = nullptr;
    time_ = 0.0f;
    finished_ = false;
}

void AnimationPlayer::update(float dt)
{
    if (clip_ == nullptr || finished_) { return; }

    const float duration = clip_->duration();
    time_ += dt * speed_;

    if (duration <= 0.0f) {
        time_ = 0.0f;
        if (!loop_) { finished_ = true; }
        return;
    }

    if (loop_) {
        time_ = wrapTime(time_, duration);
    } else if (time_ >= duration) {
        time_ = duration;
        finished_ = true;
    } else if (time_ < 0.0f) {
        time_ = 0.0f;
    }
}

AnimationPose AnimationPlayer::pose() const
{
    return clip_ == nullptr ? AnimationPose{} : clip_->sample(time_);
}

float AnimationPlayer::floatValue(const std::string& property, float fallback) const
{
    return clip_ == nullptr ? fallback : clip_->sampleFloat(property, time_, fallback);
}

Vec3 AnimationPlayer::vec3Value(const std::string& property, const Vec3& fallback) const
{
    return clip_ == nullptr ? fallback : clip_->sampleVec3(property, time_, fallback);
}

// ============================================================
//  AnimationStateMachine
// ============================================================

const AnimationClip* AnimationStateMachine::findState(const std::string& state) const
{
    for (const auto& entry : states_) {
        if (entry.first == state) { return entry.second; }
    }
    return nullptr;
}

void AnimationStateMachine::addState(const std::string& state, const AnimationClip* clip)
{
    for (auto& entry : states_) {
        if (entry.first == state) {
            entry.second = clip;
            if (state == state_) { clip_ = clip; }
            return;
        }
    }
    states_.emplace_back(state, clip);
}

bool AnimationStateMachine::hasState(const std::string& state) const
{
    return findState(state) != nullptr;
}

std::vector<std::string> AnimationStateMachine::states() const
{
    std::vector<std::string> names;
    for (const auto& entry : states_) { names.push_back(entry.first); }
    return names;
}

void AnimationStateMachine::addTransition(const std::string& from, const std::string& to,
                                          float blendTime)
{
    const float blend = blendTime > 0.0f ? blendTime : 0.0f;
    for (auto& entry : transitions_) {
        if (entry.first.first == from && entry.first.second == to) {
            entry.second = blend;
            return;
        }
    }
    transitions_.push_back({{from, to}, blend});
}

float AnimationStateMachine::transitionBlend(const std::string& from, const std::string& to) const
{
    for (const auto& entry : transitions_) {
        if (entry.first.first == from && entry.first.second == to) { return entry.second; }
    }
    return -1.0f;
}

bool AnimationStateMachine::setState(const std::string& state)
{
    const float blend = transitionBlend(state_, state);
    return setState(state, blend > 0.0f ? blend : 0.0f);
}

bool AnimationStateMachine::setState(const std::string& state, float blendTime)
{
    const AnimationClip* clip = findState(state);
    if (clip == nullptr) { return false; }
    if (state == state_ && clip_ == clip) { return true; }

    if (clip_ != nullptr && blendTime > 0.0f) {
        previousClip_ = clip_;
        previousTime_ = time_;
        blendDuration_ = blendTime;
        blendRemaining_ = blendTime;
        blending_ = true;
    } else {
        previousClip_ = nullptr;
        blending_ = false;
        blendDuration_ = 0.0f;
        blendRemaining_ = 0.0f;
    }

    state_ = state;
    clip_ = clip;
    time_ = 0.0f;
    return true;
}

float AnimationStateMachine::blendProgress() const
{
    if (!blending_ || blendDuration_ <= 0.0f) { return 1.0f; }
    return clampUnit(1.0f - blendRemaining_ / blendDuration_);
}

void AnimationStateMachine::update(float dt)
{
    if (clip_ == nullptr) {
        pose_.clear();
        return;
    }

    const float duration = clip_->duration();
    time_ += dt * speed_;
    if (duration <= 0.0f) {
        time_ = 0.0f;
    } else if (clip_->loop()) {
        time_ = wrapTime(time_, duration);
    } else if (time_ > duration) {
        time_ = duration;
    } else if (time_ < 0.0f) {
        time_ = 0.0f;
    }

    const AnimationPose current = clip_->sample(time_);

    if (blending_ && previousClip_ != nullptr) {
        const float previousDuration = previousClip_->duration();
        previousTime_ += dt * speed_;
        if (previousDuration <= 0.0f) {
            previousTime_ = 0.0f;
        } else if (previousClip_->loop()) {
            previousTime_ = wrapTime(previousTime_, previousDuration);
        } else if (previousTime_ > previousDuration) {
            previousTime_ = previousDuration;
        }

        // pehle time kam karo, phir blend factor — taaki pose aur
        // blendProgress() (jo update ke baad padha jaata hai) ek hi baat kahen
        blendRemaining_ -= dt;
        pose_ = blendPoses(previousClip_->sample(previousTime_), current, blendProgress());

        if (blendRemaining_ <= 0.0f) {
            blending_ = false;
            previousClip_ = nullptr;
            blendRemaining_ = 0.0f;
            pose_ = current;
        }
    } else {
        pose_ = current;
    }
}

float AnimationStateMachine::floatValue(const std::string& property, float fallback) const
{
    return pose_.floatValue(property, fallback);
}

Vec3 AnimationStateMachine::vec3Value(const std::string& property, const Vec3& fallback) const
{
    return pose_.vec3Value(property, fallback);
}

} // namespace nova
