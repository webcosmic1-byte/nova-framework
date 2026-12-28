# Game particles

Header: `#include <nova/Game/Particles.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

2D particle system: ek emitter jo time ke saath particles banata hai, unhe gravity
se girata hai, size/colour/alpha start se end tak badalta hai aur fixed cap ke andar
rakhta hai. Koi external library nahi — sirf `nova::Random` se randomness aati hai.

| Type | Kya hai |
|---|---|
| `nova::Particle` | ek particle: position, velocity, age, lifetime, size, colour, rotation |
| `nova::EmitterConfig` | emitter ki saari settings (rate, burst, lifetime, speed, cone, gravity, cap, seed) |
| `nova::ParticleEmitter` | spawn + `update(dt)` + `particles()` + `aliveCount()` + `clear()` |

## Jaldi shuru

```cpp
#include <nova/Game.hpp>

nova::EmitterConfig config;
config.position      = nova::Vec2(0.0f, 0.0f);
config.spawnRate     = 40.0f;                       // 40 particle / second
config.burstCount    = 20;                          // start() par ek dhamaka
config.lifetimeMin   = 0.4f;
config.lifetimeMax   = 1.2f;
config.speedMin      = 2.0f;
config.speedMax      = 5.0f;
config.angleDegrees  = 90.0f;                       // upar
config.spreadDegrees = 45.0f;                       // poore 45 degree ka cone
config.gravity       = nova::Vec2(0.0f, -9.8f);
config.startSize     = 8.0f;
config.endSize       = 0.0f;
config.startColor    = nova::Vec4::color(1.0f, 0.8f, 0.2f, 1.0f);   // r, g, b, a
config.endColor      = nova::Vec4::color(1.0f, 0.2f, 0.0f, 0.0f);
config.maxParticles  = 500;
config.seed          = 1234;

nova::ParticleEmitter emitter(config);
emitter.start();                                    // burst + spawnRate chalu

for (int i = 0; i < 60; ++i) {
    emitter.update(1.0f / 60.0f);                   // ek frame
}

for (const nova::Particle& p : emitter.particles()) {
    // p.position, p.size, p.color (RGBA, w = alpha), p.rotation
}
emitter.aliveCount();
```

## Config ki fields

| Field | Matlab |
|---|---|
| `position` | kahan se particles nikalte hain |
| `spawnRate` | per second kitne (0 = sirf burst) |
| `burstCount` | `start()` par ek baar kitne |
| `lifetimeMin` / `lifetimeMax` | ek particle kitni der jeeta hai (seconds) |
| `speedMin` / `speedMax` | shuruaati speed (world units / second) |
| `angleDegrees` | emit ki direction (90 = upar, 0 = right) |
| `spreadDegrees` | cone ki total chaudai (`angleDegrees` ke aas-paas +-aadha) |
| `gravity` | har particle par acceleration |
| `startSize` / `endSize` | size life ke saath start se end tak |
| `startColor` / `endColor` | rang + alpha (Vec4, `w` = alpha) |
| `startRotation` / `rotationSpeedMin` / `rotationSpeedMax` | rotation (radians) aur spin |
| `maxParticles` | hard cap — isse zyada particle kabhi nahi |
| `seed` | random seed — same seed = same particles |

`lifetimeMin > lifetimeMax` ya `speedMin > speedMax` likh diya ho to emitter khud
ulta-seedha theek kar leta hai.

## Emitter ka API

```cpp
emitter.start();                 // running = true + burstCount particles
emitter.stop();                  // naye particle band (purane chalte rehte hain)
emitter.isRunning();

emitter.emit(10);                // turant 10 (return = kitne bane)
emitter.update(1.0f / 60.0f);    // spawn (spawnRate) + sab particles aage
emitter.clear();                 // saare particles + accumulator saaf

emitter.setPosition(nova::Vec2(100.0f, 0.0f));
emitter.setSeed(1234);           // rng phir se seed
emitter.reseed();                // naya OS seed (random)

emitter.particles();             // const std::vector<nova::Particle>&
emitter.aliveCount();
emitter.capacity();              // maxParticles
emitter.spawnAccumulator();      // spawnRate ka bacha hua hissa (0..1)
```

`update(dt)`:

1. `dt <= 0` (zero, negative ya NaN) -> kuch nahi hota.
2. running ho aur `spawnRate > 0` ho to `accumulator += spawnRate * dt`;
   har poore 1 par ek particle. Frame me zyada se zyada `maxParticles` koshish.
3. Sab particles: `age += dt`, `velocity += gravity * dt`, `position += velocity * dt`,
   `rotation += angularVelocity * dt`, phir size aur colour `progress()` se lerp.
4. `age >= lifetime` wale particle hata diye jaate hain.

## Particle

```cpp
p.position; p.velocity;
p.age; p.lifetime; p.alive(); p.progress();     // progress 0..1 (clamp)
p.size; p.startSize; p.endSize;
p.color; p.startColor; p.endColor;              // Vec4 — w hi alpha hai
p.rotation; p.angularVelocity;
p.gravity;
```

## Cap (maxParticles)

Emitter fixed capacity rakhta hai — vector bewajah bada nahi hota:

```cpp
config.maxParticles = 5;
emitter.emit(20);          // return 5 — sirf 5 bane
emitter.emit(20);          // return 0 — jagah nahi
```

Bhar jane par `spawnAccumulator()` 1.0 par ruk jaata hai (jama nahi hota), aur
particles marne ke baad phir se spawn shuru ho jaata hai. `maxParticles == 0` ka
matlab hai emitter kuch bhi nahi banata.

## Determinism (seed)

Random `nova::Random` se aata hai, aur seed config me hota hai — isliye:

```cpp
nova::ParticleEmitter a(config);      // config.seed = 4242
nova::ParticleEmitter b(config);
a.start(); b.start();
for (int i = 0; i < 40; ++i) { a.update(1.0f / 60.0f); b.update(1.0f / 60.0f); }
// a aur b ke particles bilkul same hain (same position, same lifetime, same velocity)
```

Yahi cheez test aur game replay ke liye kaam aati hai. `reseed()` se OS se naya
seed aa jaata hai (non-deterministic).

## Example

`examples/game_particles_example.cpp` — fountain, smoke aur fire ka chalne wala demo.
