// ============================================================
//  nova::Game animation — chhota example
//  keyframes, clip, player, pose blend, state machine
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_animation_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>

int main()
{
    // ---- clip: keyframes ----
    nova::AnimationClip idle("idle", 1.0f, true);
    idle.floatTrack("speed").addKey(0.0f, 0.0f).addKey(1.0f, 0.0f);

    nova::AnimationClip walk("walk", 1.0f, true);
    walk.floatTrack("speed").addKey(0.0f, 1.0f).addKey(1.0f, 1.0f);
    walk.floatTrack("opacity").addKey(0.0f, 1.0f).addKey(1.0f, 0.4f);
    walk.vec3Track("position").addKey(0.0f, nova::Vec3::zero())
                              .addKey(1.0f, nova::Vec3(0.0f, 1.0f, 0.0f));

    std::cout << "Walk length   : " << walk.duration() << "s, loop=" << (walk.loop() ? "yes" : "no") << "\n";
    std::cout << "opacity @0.5  : " << walk.sampleFloat("opacity", 0.5f) << "\n";
    std::cout << "position @0.5 : " << walk.sampleVec3("position", 0.5f).toString() << "\n";

    // ---- player ----
    nova::AnimationPlayer player;
    player.play(&walk);
    player.setSpeed(1.0f);
    for (int i = 0; i < 30; ++i) { player.update(1.0f / 60.0f); }
    std::cout << "Player @0.5s  : time=" << player.time()
              << " opacity=" << player.floatValue("opacity")
              << " position=" << player.vec3Value("position").toString() << "\n";

    // ---- pose blend ----
    const nova::AnimationPose a = idle.sample(0.0f);
    const nova::AnimationPose b = walk.sample(0.5f);
    const nova::AnimationPose mixed = nova::blendPoses(a, b, 0.5f);
    std::cout << "Blend 50%     : speed=" << mixed.floatValue("speed")
              << " opacity=" << mixed.floatValue("opacity") << "\n";

    // ---- state machine ----
    nova::AnimationStateMachine machine;
    machine.addState("idle", &idle);
    machine.addState("walk", &walk);
    machine.addTransition("idle", "walk", 1.0f);     // 1 second blend

    machine.setState("idle");
    machine.update(0.1f);
    std::cout << "State         : " << machine.currentState()
              << " speed=" << machine.floatValue("speed") << "\n";

    machine.setState("walk");                         // transition ki blend time
    std::cout << "Switching     : transitioning=" << (machine.isTransitioning() ? "yes" : "no")
              << " progress=" << machine.blendProgress() << "\n";

    for (int i = 0; i < 4; ++i) {
        machine.update(0.25f);
        std::cout << "  blend " << machine.blendProgress()
                  << " -> speed " << machine.floatValue("speed") << "\n";
    }
    std::cout << "After blend   : state=" << machine.currentState()
              << " transitioning=" << (machine.isTransitioning() ? "yes" : "no")
              << " speed=" << machine.floatValue("speed") << "\n";

    // states list + unknown state
    std::cout << "States        : ";
    for (const std::string& state : machine.states()) { std::cout << state << " "; }
    std::cout << "\n";
    std::cout << "Unknown state : " << (machine.setState("run") ? "ok (bad!)" : "rejected") << "\n";
    return 0;
}
