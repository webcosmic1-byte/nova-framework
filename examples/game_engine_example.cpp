// ============================================================
//  nova::Game engine core — chhota example
//  ECS (World), GameLoop, Tween/Easing, CountdownTimer, SceneNode
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_engine_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>

struct Position {
    float x = 0.0f;
    float y = 0.0f;
};

struct Velocity {
    float x = 0.0f;
    float y = 0.0f;
};

int main()
{
    // ---- ECS ----
    nova::World world;
    const nova::Entity player = world.create("player");
    const nova::Entity enemy = world.create("enemy");

    world.add<Position>(player, Position{0.0f, 0.0f});
    world.add<Velocity>(player, Velocity{2.0f, 0.0f});
    world.add<Position>(enemy, Position{10.0f, 5.0f});

    world.addSystem([](nova::World& w, float dt) {
        w.each<Position, Velocity>([dt](nova::Entity, Position& p, Velocity& v) {
            p.x += v.x * dt;
            p.y += v.y * dt;
        });
    });

    std::cout << "Entities      : " << world.entityCount() << "\n";
    std::cout << "Find player   : " << (world.find("player") == player ? "yes" : "no") << "\n";

    // ---- GameLoop: 60 Hz fixed update, 10 frames ----
    nova::GameLoop loop(1.0f / 60.0f);
    loop.setUpdate([&](float dt) { world.update(dt); });

    int frames = 0;
    loop.setRender([&](float) { ++frames; });

    for (int i = 0; i < 10; ++i) { loop.tick(1.0f / 60.0f); }

    const Position* pos = world.get<Position>(player);
    std::cout << "After 10 ticks: updates=" << loop.updates() << " elapsed=" << loop.elapsed()
              << "s player.x=" << pos->x << "\n";
    std::cout << "Frames        : " << frames << " (fps " << loop.fps() << ")\n";

    // ---- Tween + Easing ----
    nova::Tween fade(0.0f, 1.0f, 0.5f, nova::Easing::cubicOut);
    fade.update(0.25f);
    std::cout << "Tween value   : " << fade.value() << " (progress " << fade.progress() << ")\n";

    nova::TweenVec3 slide(nova::Vec3::zero(), nova::Vec3(5.0f, 0.0f, 0.0f), 2.0f);
    slide.setPingPong(true);
    slide.update(3.0f);   // 2.0 par pahunche, ab wapas 1.0
    std::cout << "Slide (ping)  : " << slide.value().toString() << "\n";
    std::cout << "Easing names  : " << nova::Easing::names().size() << "\n";

    // ---- CountdownTimer / Cooldown ----
    nova::CountdownTimer spawn(1.0f, true);
    int spawns = 0;
    for (int i = 0; i < 25; ++i) {
        if (spawn.tick(0.1f)) { ++spawns; }
    }
    std::cout << "Spawn fires   : " << spawns << " in 2.5s\n";

    nova::Cooldown attack(0.5f);
    if (attack.ready()) {
        attack.trigger();
        std::cout << "Attack fired  : ready=" << (attack.ready() ? "yes" : "no") << "\n";
    }
    attack.tick(0.6f);
    std::cout << "After 0.6s    : ready=" << (attack.ready() ? "yes" : "no") << "\n";

    // ---- Scene graph ----
    nova::SceneNode root("world");
    root.local().position = nova::Vec3(10.0f, 0.0f, 0.0f);

    nova::SceneNode& hand = root.createChild("player").createChild("hand");
    hand.local().position = nova::Vec3(0.0f, 5.0f, 0.0f);

    std::cout << "Hand world pos: " << hand.worldPosition().toString() << "\n";
    std::cout << "Scene nodes   : " << root.nodeCount() << "\n";

    const nova::Json saved = root.toJson();
    const std::unique_ptr<nova::SceneNode> loaded = nova::SceneNode::fromJson(saved);
    std::cout << "Reloaded nodes: " << loaded->nodeCount() << ", hand pos "
              << loaded->find("hand")->worldPosition().toString() << "\n";

    // ---- destroy ----
    world.destroy(enemy);
    std::cout << "After destroy : " << world.entityCount() << " entities\n";
    return 0;
}
