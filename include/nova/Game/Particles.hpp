#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <nova/Game/Vec2.hpp>
#include <nova/Game/Vec4.hpp>
#include <nova/Random.hpp>

namespace nova {

// ============================================================
//  nova::Game particles — ek simple, deterministic particle system
//
//  Usage:
//      nova::EmitterConfig config;
//      config.position    = nova::Vec2(0.0f, 0.0f);
//      config.spawnRate   = 40.0f;                 // 40 particles / second
//      config.burstCount  = 20;                    // start() par ek dhamaka
//      config.lifetimeMin = 0.4f;
//      config.lifetimeMax = 1.2f;
//      config.speedMin    = 2.0f;
//      config.speedMax    = 5.0f;
//      config.angleDegrees  = 90.0f;               // upar ki taraf
//      config.spreadDegrees = 45.0f;               // +-22.5 degree ka cone
//      config.gravity     = nova::Vec2(0.0f, -9.8f);
//      config.startSize   = 8.0f;
//      config.endSize     = 0.0f;
//      config.startColor  = nova::Vec4::color(1.0f, 0.8f, 0.2f, 1.0f);
//      config.endColor    = nova::Vec4::color(1.0f, 0.2f, 0.0f, 0.0f);
//      config.maxParticles = 500;
//      config.seed        = 1234;                  // same seed -> same particles
//
//      nova::ParticleEmitter emitter(config);
//      emitter.start();                            // burst + spawnRate chalu
//      for (int i = 0; i < 60; ++i) {
//          emitter.update(1.0f / 60.0f);
//      }
//      for (const nova::Particle& p : emitter.particles()) { ... }
//
//  Particle apni life ke saath size aur rang badalta hai (start -> end),
//  gravity se neeche girta hai, rotation bhi ho sakta hai.
//  Emitter fixed cap (maxParticles) se zyada particle kabhi nahi banata.
//  Random `nova::Random` se aata hai aur seed diya ho to har baar bilkul
//  same particles bante hain (test / replay ke liye).
// ============================================================

// ek particle
struct Particle {
    Vec2 position;
    Vec2 velocity;

    float age = 0.0f;              // ab tak kitna jeeya
    float lifetime = 1.0f;         // total umar (age >= lifetime -> mar gaya)

    float size = 1.0f;             // abhi ka size (startSize -> endSize)
    float startSize = 1.0f;
    float endSize = 0.0f;

    Vec4 color = Vec4(1.0f, 1.0f, 1.0f, 1.0f);      // abhi ka rang (RGBA, w = alpha)
    Vec4 startColor = Vec4(1.0f, 1.0f, 1.0f, 1.0f);
    Vec4 endColor = Vec4(1.0f, 1.0f, 1.0f, 0.0f);

    float rotation = 0.0f;         // radians
    float angularVelocity = 0.0f;  // radians / second

    Vec2 gravity;                  // is particle par lagne wala acceleration

    float progress() const;        // 0..1 (age / lifetime, clamp)
    bool alive() const { return age < lifetime; }
};

// ============================================================
//  nova::EmitterConfig — emitter ki saari settings
// ============================================================
struct EmitterConfig {
    Vec2 position = Vec2(0.0f, 0.0f);

    float spawnRate = 10.0f;       // per second (0 = sirf burst)
    int burstCount = 0;            // start() par ek baar itne particle

    float lifetimeMin = 0.5f;      // seconds
    float lifetimeMax = 1.0f;

    float speedMin = 1.0f;         // world units / second
    float speedMax = 2.0f;

    float angleDegrees = 90.0f;    // emit ki direction (90 = upar)
    float spreadDegrees = 30.0f;   // poore cone ki chaudai (0 = ek hi line)

    Vec2 gravity = Vec2(0.0f, -9.8f);

    float startSize = 1.0f;
    float endSize = 0.0f;

    Vec4 startColor = Vec4(1.0f, 1.0f, 1.0f, 1.0f);
    Vec4 endColor = Vec4(1.0f, 1.0f, 1.0f, 0.0f);

    float startRotation = 0.0f;        // radians
    float rotationSpeedMin = 0.0f;     // radians / second
    float rotationSpeedMax = 0.0f;

    std::size_t maxParticles = 1000;   // hard cap — isse zyada kabhi nahi

    std::uint64_t seed = 1;            // same seed -> same particles
};

// ============================================================
//  nova::ParticleEmitter — spawn, update, cap
// ============================================================
class ParticleEmitter {
public:
    ParticleEmitter();
    explicit ParticleEmitter(const EmitterConfig& config);

    // ---- config ----
    EmitterConfig& config() { return config_; }
    const EmitterConfig& config() const { return config_; }
    void setConfig(const EmitterConfig& config);       // particles ko chhodta hai
    void setPosition(const Vec2& position);
    const Vec2& position() const { return config_.position; }

    // ---- seed (determinism) ----
    void setSeed(std::uint64_t seed);                  // rng phir se seed
    void reseed();                                     // naya OS seed (random)

    // ---- on / off ----
    void start();                                      // running = true + burst
    void stop();                                       // naye particle band
    bool isRunning() const { return running_; }

    // ---- spawn ----
    // turant count particle banata hai; return = kitne bane (cap ki wajah se kam ho sakte)
    std::size_t emit(std::size_t count);

    // ---- frame ----
    void update(float dt);                             // dt <= 0 -> kuch nahi hota
    void clear();                                      // saare particles hatao

    // ---- padhna ----
    const std::vector<Particle>& particles() const { return particles_; }
    std::size_t aliveCount() const { return particles_.size(); }
    std::size_t capacity() const { return config_.maxParticles; }
    float spawnAccumulator() const { return accumulator_; }

private:
    bool emitOne();                                    // ek particle (jagah na ho to false)
    void advance(float dt);                            // particles ko aage badhao + mare hue hatao

    EmitterConfig config_;
    Random rng_;
    std::vector<Particle> particles_;
    bool running_ = false;
    float accumulator_ = 0.0f;                         // spawnRate ka bacha hua hissa
};

} // namespace nova
