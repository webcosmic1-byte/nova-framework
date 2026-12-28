// ============================================================
//  nova::Game particles — chhota example (fountain, smoke, fire)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_particles_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>

int main()
{
    // ---- Fountain: upar phenkta hai, gravity se neeche girta hai ----
    nova::EmitterConfig fountain;
    fountain.position = nova::Vec2(0.0f, 0.0f);
    fountain.spawnRate = 60.0f;                  // 60 particles / second
    fountain.burstCount = 15;                    // start() par ek dhamaka
    fountain.lifetimeMin = 0.5f;
    fountain.lifetimeMax = 1.0f;
    fountain.speedMin = 4.0f;
    fountain.speedMax = 8.0f;
    fountain.angleDegrees = 90.0f;               // upar
    fountain.spreadDegrees = 35.0f;              // thoda faila hua
    fountain.gravity = nova::Vec2(0.0f, -9.8f);
    fountain.startSize = 6.0f;
    fountain.endSize = 1.0f;
    fountain.startColor = nova::Vec4::color(0.4f, 0.7f, 1.0f, 1.0f);
    fountain.endColor = nova::Vec4::color(0.1f, 0.2f, 0.6f, 0.0f);
    fountain.maxParticles = 300;
    fountain.seed = 1234;

    nova::ParticleEmitter water(fountain);
    water.start();

    for (int frame = 0; frame < 60; ++frame) {
        water.update(1.0f / 60.0f);
    }
    std::cout << "Fountain      : alive=" << water.aliveCount()
              << " / cap " << water.capacity() << "\n";
    if (water.aliveCount() > 0) {
        const nova::Particle& p = water.particles()[0];
        std::cout << "  pehla particle : pos=" << p.position.toString()
                  << " size=" << p.size
                  << " alpha=" << p.color.w
                  << " age=" << p.age << "/" << p.lifetime << "\n";
    }

    // ---- Smoke: dheema, spin ke saath, rang halka ----
    nova::EmitterConfig smoke;
    smoke.position = nova::Vec2(2.0f, 1.0f);
    smoke.spawnRate = 12.0f;
    smoke.lifetimeMin = 1.5f;
    smoke.lifetimeMax = 2.5f;
    smoke.speedMin = 0.3f;
    smoke.speedMax = 0.8f;
    smoke.angleDegrees = 90.0f;
    smoke.spreadDegrees = 20.0f;
    smoke.gravity = nova::Vec2(0.2f, 0.5f);      // halka upar uthta hai
    smoke.startSize = 4.0f;
    smoke.endSize = 18.0f;                       // phailta hua
    smoke.startColor = nova::Vec4::color(0.6f, 0.6f, 0.6f, 0.7f);
    smoke.endColor = nova::Vec4::color(0.3f, 0.3f, 0.3f, 0.0f);
    smoke.startRotation = 0.0f;
    smoke.rotationSpeedMin = -1.0f;
    smoke.rotationSpeedMax = 1.0f;
    smoke.maxParticles = 120;
    smoke.seed = 77;

    nova::ParticleEmitter fumes(smoke);
    fumes.start();
    for (int frame = 0; frame < 180; ++frame) {
        fumes.update(1.0f / 60.0f);
    }
    std::cout << "Smoke         : alive=" << fumes.aliveCount()
              << " / cap " << fumes.capacity() << "\n";

    // ---- Fire: tez burst, chhota lifetime, cap ke andar ----
    nova::EmitterConfig fire;
    fire.position = nova::Vec2(-3.0f, 0.0f);
    fire.spawnRate = 200.0f;
    fire.burstCount = 40;
    fire.lifetimeMin = 0.2f;
    fire.lifetimeMax = 0.5f;
    fire.speedMin = 1.0f;
    fire.speedMax = 3.0f;
    fire.spreadDegrees = 60.0f;
    fire.gravity = nova::Vec2(0.0f, 2.0f);
    fire.startSize = 10.0f;
    fire.endSize = 0.0f;
    fire.startColor = nova::Vec4::color(1.0f, 0.85f, 0.2f, 1.0f);
    fire.endColor = nova::Vec4::color(1.0f, 0.1f, 0.0f, 0.0f);
    fire.maxParticles = 60;                      // cap — 200/s ke baad bhi 60 se zyada nahi
    fire.seed = 5;

    nova::ParticleEmitter flame(fire);
    flame.start();
    for (int frame = 0; frame < 120; ++frame) {
        flame.update(1.0f / 60.0f);
    }
    std::cout << "Fire          : alive=" << flame.aliveCount()
              << " / cap " << flame.capacity() << "\n";

    // ---- emit() se turant particles (bina running ke) ----
    nova::EmitterConfig burst = fire;
    burst.spawnRate = 0.0f;
    burst.burstCount = 0;
    nova::ParticleEmitter pop(burst);
    const std::size_t made = pop.emit(100);
    std::cout << "emit(100)     : bane=" << made << " (cap " << pop.capacity() << ")\n";

    // ---- Determinism: same seed -> same particles ----
    nova::ParticleEmitter a(fountain);
    nova::ParticleEmitter b(fountain);
    a.start();
    b.start();
    for (int frame = 0; frame < 30; ++frame) {
        a.update(1.0f / 60.0f);
        b.update(1.0f / 60.0f);
    }
    bool same = a.aliveCount() == b.aliveCount();
    for (std::size_t i = 0; same && i < a.aliveCount(); ++i) {
        same = a.particles()[i].position.approxEquals(b.particles()[i].position, 1e-6f);
    }
    std::cout << "Same seed     : " << (same ? "bilkul same" : "alag") << "\n";

    // ---- stop() ke baad naye particle nahi, purane mar jaate hain ----
    water.stop();
    const std::size_t before = water.aliveCount();
    water.update(1.0f / 60.0f);
    std::cout << "stop()        : pehle " << before << " -> ab " << water.aliveCount()
              << " (naya koi nahi)\n";
    water.clear();
    std::cout << "clear()       : alive=" << water.aliveCount() << "\n";
    return 0;
}
