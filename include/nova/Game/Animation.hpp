#pragma once

#include <cstddef>
#include <deque>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nova/Game/Vec3.hpp>

namespace nova {

// ============================================================
//  nova::Game animation — keyframes, clips, player, state machine
//
//  Usage:
//      nova::AnimationClip walk("walk", 1.0f, true);     // naam, length, loop
//      walk.floatTrack("opacity").addKey(0.0f, 1.0f).addKey(1.0f, 0.4f);
//      walk.vec3Track("position").addKey(0.0f, nova::Vec3(0, 0, 0))
//                                .addKey(1.0f, nova::Vec3(0, 1, 0));
//
//      nova::AnimationPlayer player;
//      player.play(&walk);
//      player.update(dt);
//      player.floatValue("opacity");
//      player.vec3Value("position");
//
//      nova::AnimationStateMachine machine;
//      machine.addState("idle", &idleClip);
//      machine.addState("walk", &walkClip);
//      machine.addTransition("idle", "walk", 0.2f);      // blend time
//      machine.setState("walk");
//      machine.update(dt);
//      machine.floatValue("opacity");
//
//  Pose = named values (float aur Vec3). Blend do poses ko mix karta hai.
//  Track ka time clamp hota hai: pehle key se pehle pehli value, aakhri ke
//  baad aakhri value. Keyframe ka time sorted rehta hai (addKey sort kar deta hai).
// ============================================================

enum class Interpolation {
    Linear,
    Step        // key se agli key tak value badalti nahi
};

template <typename T>
struct Keyframe {
    float time = 0.0f;
    T value{};
};

template <typename T>
class KeyframeTrack {
public:
    KeyframeTrack& addKey(float time, const T& value);
    void clear() { keys_.clear(); }
    void setInterpolation(Interpolation mode) { interpolation_ = mode; }
    Interpolation interpolation() const { return interpolation_; }

    bool empty() const { return keys_.empty(); }
    std::size_t size() const { return keys_.size(); }
    const std::vector<Keyframe<T>>& keys() const { return keys_; }

    float startTime() const { return keys_.empty() ? 0.0f : keys_.front().time; }
    float endTime() const { return keys_.empty() ? 0.0f : keys_.back().time; }
    float duration() const { return keys_.empty() ? 0.0f : endTime() - startTime(); }

    T sample(float time) const;

private:
    std::vector<Keyframe<T>> keys_;
    Interpolation interpolation_ = Interpolation::Linear;
};

template <typename T>
KeyframeTrack<T>& KeyframeTrack<T>::addKey(float time, const T& value)
{
    for (Keyframe<T>& key : keys_) {
        if (key.time == time) {
            key.value = value;
            return *this;
        }
    }
    keys_.push_back(Keyframe<T>{time, value});
    for (std::size_t i = keys_.size() - 1; i > 0 && keys_[i].time < keys_[i - 1].time; --i) {
        std::swap(keys_[i], keys_[i - 1]);
    }
    return *this;
}

template <typename T>
T KeyframeTrack<T>::sample(float time) const
{
    if (keys_.empty()) { return T{}; }
    if (time <= keys_.front().time) { return keys_.front().value; }
    if (time >= keys_.back().time) { return keys_.back().value; }

    for (std::size_t i = 1; i < keys_.size(); ++i) {
        if (time <= keys_[i].time) {
            const Keyframe<T>& a = keys_[i - 1];
            const Keyframe<T>& b = keys_[i];
            if (interpolation_ == Interpolation::Step || b.time <= a.time) { return a.value; }
            const float t = (time - a.time) / (b.time - a.time);
            return a.value + (b.value - a.value) * t;
        }
    }
    return keys_.back().value;
}

// ============================================================
//  AnimationPose — named values (float + Vec3)
// ============================================================
struct AnimationPose {
    std::unordered_map<std::string, float> floats;
    std::unordered_map<std::string, Vec3> vectors;

    bool empty() const { return floats.empty() && vectors.empty(); }
    void clear()
    {
        floats.clear();
        vectors.clear();
    }

    bool hasFloat(const std::string& property) const { return floats.find(property) != floats.end(); }
    bool hasVec3(const std::string& property) const { return vectors.find(property) != vectors.end(); }

    float floatValue(const std::string& property, float fallback = 0.0f) const;
    Vec3 vec3Value(const std::string& property, const Vec3& fallback = Vec3::zero()) const;
};

// do poses ka blend: t = 0 -> a, t = 1 -> b (beech me lerp)
AnimationPose blendPoses(const AnimationPose& a, const AnimationPose& b, float t);

// ============================================================
//  AnimationClip — keyframe tracks ka set
// ============================================================
class AnimationClip {
public:
    AnimationClip() = default;
    explicit AnimationClip(const std::string& name, float duration = 0.0f, bool loop = true);

    const std::string& name() const { return name_; }
    float duration() const;            // duration_ <= 0 ho to tracks se nikalta hai
    bool loop() const { return loop_; }
    void setLoop(bool loop) { loop_ = loop; }

    // property ka track (na ho to bana deta hai)
    KeyframeTrack<float>& floatTrack(const std::string& property);
    KeyframeTrack<Vec3>& vec3Track(const std::string& property);

    const KeyframeTrack<float>* findFloatTrack(const std::string& property) const;
    const KeyframeTrack<Vec3>* findVec3Track(const std::string& property) const;

    std::vector<std::string> floatProperties() const;
    std::vector<std::string> vec3Properties() const;

    float sampleFloat(const std::string& property, float time, float fallback = 0.0f) const;
    Vec3 sampleVec3(const std::string& property, float time,
                    const Vec3& fallback = Vec3::zero()) const;

    // is time par poori pose
    AnimationPose sample(float time) const;

private:
    std::string name_;
    float duration_ = 0.0f;
    bool loop_ = true;
    // deque (vector nahi): floatTrack()/vec3Track() ek reference lauta te hain aur
    // vector push_back par reallocate ho jata tha -> pehle mila reference dangling
    // (use-after-free). deque ke push_back se references stable rehte hain.
    std::deque<std::pair<std::string, KeyframeTrack<float>>> floatTracks_;
    std::deque<std::pair<std::string, KeyframeTrack<Vec3>>> vec3Tracks_;
};

// ============================================================
//  AnimationPlayer — ek clip ka time aage badhata hai
// ============================================================
class AnimationPlayer {
public:
    void play(const AnimationClip* clip, bool restart = true);
    void stop();
    bool playing() const { return clip_ != nullptr && !finished_; }
    const AnimationClip* clip() const { return clip_; }

    void setSpeed(float speed) { speed_ = speed; }
    float speed() const { return speed_; }
    void setLoop(bool loop) { loop_ = loop; }
    bool loop() const { return loop_; }

    void setTime(float seconds) { time_ = seconds; }
    float time() const { return time_; }
    bool finished() const { return finished_; }

    void update(float dt);
    AnimationPose pose() const;

    float floatValue(const std::string& property, float fallback = 0.0f) const;
    Vec3 vec3Value(const std::string& property, const Vec3& fallback = Vec3::zero()) const;

private:
    const AnimationClip* clip_ = nullptr;
    float time_ = 0.0f;
    float speed_ = 1.0f;
    bool loop_ = true;
    bool finished_ = false;
};

// ============================================================
//  AnimationStateMachine — states + transitions + blend
//
//  States clips ko point karte hain (clip zinda rakhna aapki zimmedari).
//  setState("walk") -> transition ki blend time ke saath purane pose se naye
//  pose me blend ho jaata hai. Transition na ho to turant switch.
// ============================================================
class AnimationStateMachine {
public:
    void addState(const std::string& state, const AnimationClip* clip);
    bool hasState(const std::string& state) const;
    std::vector<std::string> states() const;

    void addTransition(const std::string& from, const std::string& to, float blendTime = 0.0f);
    float transitionBlend(const std::string& from, const std::string& to) const;   // -1 = nahi hai

    bool setState(const std::string& state);            // transition ki blend time use karta hai
    bool setState(const std::string& state, float blendTime);
    const std::string& currentState() const { return state_; }
    bool isTransitioning() const { return blending_; }
    float blendProgress() const;                        // 0..1 (1 = koi blend nahi)

    void setSpeed(float speed) { speed_ = speed; }
    float speed() const { return speed_; }

    void update(float dt);
    const AnimationPose& pose() const { return pose_; }

    float floatValue(const std::string& property, float fallback = 0.0f) const;
    Vec3 vec3Value(const std::string& property, const Vec3& fallback = Vec3::zero()) const;

private:
    const AnimationClip* findState(const std::string& state) const;

    std::vector<std::pair<std::string, const AnimationClip*>> states_;
    std::vector<std::pair<std::pair<std::string, std::string>, float>> transitions_;

    std::string state_;
    const AnimationClip* clip_ = nullptr;
    float time_ = 0.0f;

    const AnimationClip* previousClip_ = nullptr;
    float previousTime_ = 0.0f;
    float blendDuration_ = 0.0f;
    float blendRemaining_ = 0.0f;
    bool blending_ = false;

    float speed_ = 1.0f;
    AnimationPose pose_;
};

} // namespace nova
