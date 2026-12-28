// ============================================================
//  nova::Game animation self-check — keyframes, clip, player, state machine
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <string>

using namespace nova;

namespace {
constexpr float kEps = 1e-4f;
}

NOVA_TEST_MAIN("nova::Game animation")

    // ---- KeyframeTrack<float> ----
    {
        KeyframeTrack<float> track;
        NOVA_CHECK_TRUE(track.empty());
        NOVA_CHECK_NEAR(track.sample(0.0f), 0.0f, kEps);        // khali track -> 0

        // ulte order me add -> sort ho jaata hai
        track.addKey(1.0f, 10.0f);
        track.addKey(0.0f, 0.0f);
        NOVA_CHECK_EQ(track.size(), 2u);
        NOVA_CHECK_NEAR(track.keys()[0].time, 0.0f, kEps);
        NOVA_CHECK_NEAR(track.keys()[1].time, 1.0f, kEps);

        NOVA_CHECK_NEAR(track.sample(0.5f), 5.0f, kEps);        // linear
        NOVA_CHECK_NEAR(track.sample(0.0f), 0.0f, kEps);
        NOVA_CHECK_NEAR(track.sample(1.0f), 10.0f, kEps);
        NOVA_CHECK_NEAR(track.sample(-5.0f), 0.0f, kEps);       // pehli key se pehle -> pehli value
        NOVA_CHECK_NEAR(track.sample(5.0f), 10.0f, kEps);       // aakhri key ke baad -> aakhri value
        NOVA_CHECK_NEAR(track.duration(), 1.0f, kEps);

        // same time par key -> replace
        track.addKey(0.5f, 100.0f);
        NOVA_CHECK_EQ(track.size(), 3u);
        NOVA_CHECK_NEAR(track.sample(0.5f), 100.0f, kEps);

        // step interpolation
        KeyframeTrack<float> step;
        step.addKey(0.0f, 0.0f).addKey(1.0f, 10.0f);
        step.setInterpolation(Interpolation::Step);
        NOVA_CHECK_NEAR(step.sample(0.5f), 0.0f, kEps);
        NOVA_CHECK_NEAR(step.sample(0.99f), 0.0f, kEps);
        NOVA_CHECK_NEAR(step.sample(1.0f), 10.0f, kEps);

        step.clear();
        NOVA_CHECK_TRUE(step.empty());
    }

    // ---- KeyframeTrack<Vec3> ----
    {
        KeyframeTrack<Vec3> track;
        track.addKey(0.0f, Vec3(0.0f, 0.0f, 0.0f));
        track.addKey(2.0f, Vec3(10.0f, 0.0f, 0.0f));

        const Vec3 mid = track.sample(1.0f);
        NOVA_CHECK_NEAR(mid.x, 5.0f, kEps);
        NOVA_CHECK_NEAR(mid.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(track.sample(2.0f).x, 10.0f, kEps);
    }

    // ---- AnimationClip ----
    {
        AnimationClip clip("walk", 1.0f, true);
        NOVA_CHECK_STR_EQ(clip.name(), "walk");
        NOVA_CHECK_NEAR(clip.duration(), 1.0f, kEps);
        NOVA_CHECK_TRUE(clip.loop());

        clip.floatTrack("opacity").addKey(0.0f, 1.0f).addKey(1.0f, 0.0f);
        clip.vec3Track("position").addKey(0.0f, Vec3::zero()).addKey(1.0f, Vec3(0.0f, 2.0f, 0.0f));

        NOVA_CHECK_NEAR(clip.sampleFloat("opacity", 0.5f), 0.5f, kEps);
        NOVA_CHECK_NEAR(clip.sampleFloat("opacity", 0.25f), 0.75f, kEps);
        NOVA_CHECK_NEAR(clip.sampleVec3("position", 0.5f).y, 1.0f, kEps);
        NOVA_CHECK_NEAR(clip.sampleFloat("nope", 0.5f, 7.0f), 7.0f, kEps);   // fallback
        NOVA_CHECK_TRUE(clip.sampleVec3("nope", 0.5f, Vec3(1.0f, 2.0f, 3.0f))
                            .approxEquals(Vec3(1.0f, 2.0f, 3.0f), kEps));

        NOVA_CHECK_EQ(clip.floatProperties().size(), 1u);
        NOVA_CHECK_EQ(clip.vec3Properties().size(), 1u);
        NOVA_CHECK_STR_EQ(clip.floatProperties()[0], "opacity");
        NOVA_CHECK_STR_EQ(clip.vec3Properties()[0], "position");
        NOVA_CHECK_TRUE(clip.findFloatTrack("opacity") != nullptr);
        NOVA_CHECK_TRUE(clip.findVec3Track("position") != nullptr);
        NOVA_CHECK_TRUE(clip.findFloatTrack("position") == nullptr);

        const AnimationPose pose = clip.sample(0.5f);
        NOVA_CHECK_NEAR(pose.floatValue("opacity"), 0.5f, kEps);
        NOVA_CHECK_NEAR(pose.vec3Value("position").y, 1.0f, kEps);
        NOVA_CHECK_NEAR(pose.floatValue("missing", 3.0f), 3.0f, kEps);
        NOVA_CHECK_TRUE(pose.hasFloat("opacity"));
        NOVA_CHECK_FALSE(pose.hasFloat("position"));
        NOVA_CHECK_TRUE(pose.hasVec3("position"));
        NOVA_CHECK_FALSE(pose.empty());

        // duration 0 -> tracks se
        AnimationClip autoDuration("auto", 0.0f);
        autoDuration.floatTrack("x").addKey(0.0f, 0.0f).addKey(2.5f, 1.0f);
        NOVA_CHECK_NEAR(autoDuration.duration(), 2.5f, kEps);
        NOVA_CHECK_TRUE(autoDuration.loop());   // default loop
        autoDuration.setLoop(false);
        NOVA_CHECK_FALSE(autoDuration.loop());
    }

    // ---- blendPoses ----
    {
        AnimationPose a;
        a.floats["opacity"] = 0.0f;
        a.vectors["position"] = Vec3(0.0f, 0.0f, 0.0f);
        a.floats["onlyA"] = 5.0f;

        AnimationPose b;
        b.floats["opacity"] = 1.0f;
        b.vectors["position"] = Vec3(10.0f, 0.0f, 0.0f);
        b.floats["onlyB"] = 9.0f;

        const AnimationPose start = blendPoses(a, b, 0.0f);
        NOVA_CHECK_NEAR(start.floatValue("opacity"), 0.0f, kEps);
        NOVA_CHECK_NEAR(start.vec3Value("position").x, 0.0f, kEps);
        NOVA_CHECK_NEAR(start.floatValue("onlyA"), 5.0f, kEps);
        NOVA_CHECK_NEAR(start.floatValue("onlyB"), 9.0f, kEps);

        const AnimationPose mid = blendPoses(a, b, 0.5f);
        NOVA_CHECK_NEAR(mid.floatValue("opacity"), 0.5f, kEps);
        NOVA_CHECK_NEAR(mid.vec3Value("position").x, 5.0f, kEps);

        const AnimationPose end = blendPoses(a, b, 1.0f);
        NOVA_CHECK_NEAR(end.floatValue("opacity"), 1.0f, kEps);
        NOVA_CHECK_NEAR(end.vec3Value("position").x, 10.0f, kEps);

        const AnimationPose clamped = blendPoses(a, b, 5.0f);   // 1 par clamp
        NOVA_CHECK_NEAR(clamped.floatValue("opacity"), 1.0f, kEps);
    }

    // ---- AnimationPlayer ----
    {
        AnimationClip clip("walk", 1.0f, true);
        clip.floatTrack("opacity").addKey(0.0f, 1.0f).addKey(1.0f, 0.0f);

        AnimationPlayer player;
        NOVA_CHECK_FALSE(player.playing());

        player.play(&clip);
        NOVA_CHECK_TRUE(player.playing());
        NOVA_CHECK_TRUE(player.clip() == &clip);
        NOVA_CHECK_NEAR(player.time(), 0.0f, kEps);

        player.update(0.5f);
        NOVA_CHECK_NEAR(player.time(), 0.5f, kEps);
        NOVA_CHECK_NEAR(player.floatValue("opacity"), 0.5f, kEps);
        NOVA_CHECK_NEAR(player.pose().floatValue("opacity"), 0.5f, kEps);
        NOVA_CHECK_FALSE(player.finished());

        // loop -> 1.25 -> 0.25
        player.update(0.75f);
        NOVA_CHECK_NEAR(player.time(), 0.25f, kEps);
        NOVA_CHECK_FALSE(player.finished());

        // speed
        player.setSpeed(2.0f);
        player.update(0.25f);                       // 0.25 + 0.5 = 0.75
        NOVA_CHECK_NEAR(player.time(), 0.75f, kEps);

        // non-loop clip -> end par finished
        AnimationClip once("once", 1.0f, false);
        once.floatTrack("x").addKey(0.0f, 0.0f).addKey(1.0f, 10.0f);

        AnimationPlayer single;
        single.play(&once);
        NOVA_CHECK_FALSE(single.loop());
        single.update(0.6f);
        NOVA_CHECK_FALSE(single.finished());
        single.update(0.6f);
        NOVA_CHECK_TRUE(single.finished());
        NOVA_CHECK_FALSE(single.playing());
        NOVA_CHECK_NEAR(single.time(), 1.0f, kEps);
        NOVA_CHECK_NEAR(single.floatValue("x"), 10.0f, kEps);
        single.update(1.0f);                        // finished ke baad kuch nahi
        NOVA_CHECK_NEAR(single.time(), 1.0f, kEps);

        // play(restart=false) time wahi rakhta hai
        single.play(&once, false);
        NOVA_CHECK_NEAR(single.time(), 1.0f, kEps);
        single.play(&once, true);
        NOVA_CHECK_NEAR(single.time(), 0.0f, kEps);

        single.stop();
        NOVA_CHECK_FALSE(single.playing());
        NOVA_CHECK_TRUE(single.clip() == nullptr);
        NOVA_CHECK_NEAR(single.floatValue("x", 42.0f), 42.0f, kEps);
    }

    // ---- AnimationStateMachine ----
    {
        AnimationClip idle("idle", 1.0f, true);
        idle.floatTrack("speed").addKey(0.0f, 0.0f).addKey(1.0f, 0.0f);

        AnimationClip walk("walk", 1.0f, true);
        walk.floatTrack("speed").addKey(0.0f, 1.0f).addKey(1.0f, 1.0f);

        AnimationStateMachine machine;
        machine.addState("idle", &idle);
        machine.addState("walk", &walk);
        NOVA_CHECK_TRUE(machine.hasState("idle"));
        NOVA_CHECK_TRUE(machine.hasState("walk"));
        NOVA_CHECK_FALSE(machine.hasState("run"));
        NOVA_CHECK_EQ(machine.states().size(), 2u);

        NOVA_CHECK_FALSE(machine.setState("run"));       // aisa state nahi
        NOVA_CHECK_TRUE(machine.currentState().empty());

        NOVA_CHECK_TRUE(machine.setState("idle"));
        NOVA_CHECK_STR_EQ(machine.currentState(), "idle");
        NOVA_CHECK_FALSE(machine.isTransitioning());
        NOVA_CHECK_NEAR(machine.blendProgress(), 1.0f, kEps);

        machine.update(0.5f);
        NOVA_CHECK_NEAR(machine.floatValue("speed"), 0.0f, kEps);

        // transition ka blend time
        machine.addTransition("idle", "walk", 1.0f);
        NOVA_CHECK_NEAR(machine.transitionBlend("idle", "walk"), 1.0f, kEps);
        NOVA_CHECK_NEAR(machine.transitionBlend("walk", "idle"), -1.0f, kEps);

        NOVA_CHECK_TRUE(machine.setState("walk"));       // 1.0s blend
        NOVA_CHECK_STR_EQ(machine.currentState(), "walk");
        NOVA_CHECK_TRUE(machine.isTransitioning());
        NOVA_CHECK_NEAR(machine.blendProgress(), 0.0f, kEps);

        machine.update(0.25f);                            // progress 0.25
        NOVA_CHECK_NEAR(machine.blendProgress(), 0.25f, kEps);
        NOVA_CHECK_NEAR(machine.floatValue("speed"), 0.25f, kEps);

        machine.update(0.25f);                            // progress 0.5
        NOVA_CHECK_NEAR(machine.blendProgress(), 0.5f, kEps);
        NOVA_CHECK_NEAR(machine.floatValue("speed"), 0.5f, kEps);

        machine.update(0.25f);                            // progress 0.75
        NOVA_CHECK_NEAR(machine.blendProgress(), 0.75f, kEps);
        NOVA_CHECK_NEAR(machine.floatValue("speed"), 0.75f, kEps);

        machine.update(0.25f);                            // blend poora -> walk
        NOVA_CHECK_FALSE(machine.isTransitioning());
        NOVA_CHECK_NEAR(machine.blendProgress(), 1.0f, kEps);
        NOVA_CHECK_NEAR(machine.floatValue("speed"), 1.0f, kEps);

        // transition na ho to turant switch
        NOVA_CHECK_TRUE(machine.setState("idle"));
        NOVA_CHECK_FALSE(machine.isTransitioning());
        NOVA_CHECK_STR_EQ(machine.currentState(), "idle");

        // wahi state -> kuch nahi badalta
        NOVA_CHECK_TRUE(machine.setState("idle"));
        NOVA_CHECK_FALSE(machine.isTransitioning());

        // explicit blend time
        NOVA_CHECK_TRUE(machine.setState("walk", 0.5f));
        NOVA_CHECK_TRUE(machine.isTransitioning());
        machine.update(0.5f);
        NOVA_CHECK_FALSE(machine.isTransitioning());
        NOVA_CHECK_NEAR(machine.floatValue("speed"), 1.0f, kEps);

        // speed
        machine.setSpeed(2.0f);
        NOVA_CHECK_NEAR(machine.speed(), 2.0f, kEps);
        machine.update(0.25f);                             // time 0.5 -> loop clip par wahi
        NOVA_CHECK_NEAR(machine.vec3Value("nope", Vec3(1.0f, 2.0f, 3.0f)).y, 2.0f, kEps);
    }

NOVA_TEST_END()
