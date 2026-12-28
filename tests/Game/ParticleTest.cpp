// ============================================================
//  nova::Game particles self-check — emit, update, cap, determinism
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>
#include <vector>

using namespace nova;

namespace {
constexpr float kEps = 1e-4f;

// gravity zero + ek hi direction/speed — hisaab seedha rehta hai
EmitterConfig straightConfig()
{
    EmitterConfig config;
    config.position = Vec2(0.0f, 0.0f);
    config.spawnRate = 0.0f;
    config.burstCount = 0;
    config.lifetimeMin = 1.0f;
    config.lifetimeMax = 1.0f;
    config.speedMin = 10.0f;
    config.speedMax = 10.0f;
    config.angleDegrees = 0.0f;         // right
    config.spreadDegrees = 0.0f;
    config.gravity = Vec2::zero();
    config.startSize = 4.0f;
    config.endSize = 0.0f;
    config.startColor = Vec4(1.0f, 0.0f, 0.0f, 1.0f);
    config.endColor = Vec4(0.0f, 0.0f, 0.0f, 0.0f);
    config.startRotation = 0.0f;
    config.rotationSpeedMin = 0.0f;
    config.rotationSpeedMax = 0.0f;
    config.maxParticles = 100;
    config.seed = 7;
    return config;
}
} // namespace

NOVA_TEST_MAIN("nova::Game particles")

    // ---- default emitter ----
    {
        ParticleEmitter emitter;
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
        NOVA_CHECK_EQ(emitter.capacity(), 1000);
        NOVA_CHECK_FALSE(emitter.isRunning());
        NOVA_CHECK_TRUE(emitter.particles().empty());
        NOVA_CHECK_NEAR(emitter.spawnAccumulator(), 0.0f, kEps);
        NOVA_CHECK_NEAR(emitter.position().x, 0.0f, kEps);
        NOVA_CHECK_NEAR(emitter.config().spawnRate, 10.0f, kEps);

        emitter.update(1.0f / 60.0f);       // running nahi -> kuch spawn nahi
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
        emitter.start();                    // burstCount 0 -> phir bhi khali
        NOVA_CHECK_TRUE(emitter.isRunning());
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
    }

    // ---- emit() bina start() ke ----
    {
        const EmitterConfig config = straightConfig();
        ParticleEmitter emitter(config);

        NOVA_CHECK_EQ(emitter.emit(5), 5);
        NOVA_CHECK_EQ(emitter.aliveCount(), 5);
        NOVA_CHECK_FALSE(emitter.isRunning());
        NOVA_CHECK_EQ(emitter.particles().size(), 5);

        // zero / negative dt -> kuch nahi badalta
        const float ageBefore = emitter.particles()[0].age;
        emitter.update(0.0f);
        NOVA_CHECK_NEAR(emitter.particles()[0].age, ageBefore, kEps);
        emitter.update(-0.5f);
        NOVA_CHECK_NEAR(emitter.particles()[0].age, ageBefore, kEps);
        NOVA_CHECK_EQ(emitter.aliveCount(), 5);
    }

    // ---- naye particle ki properties ----
    {
        EmitterConfig config = straightConfig();
        config.position = Vec2(3.0f, 4.0f);
        config.startRotation = 0.25f;
        ParticleEmitter emitter(config);
        NOVA_CHECK_EQ(emitter.emit(3), 3);

        const Particle& p = emitter.particles()[0];
        NOVA_CHECK_NEAR(p.position.x, 3.0f, kEps);
        NOVA_CHECK_NEAR(p.position.y, 4.0f, kEps);
        NOVA_CHECK_NEAR(p.velocity.x, 10.0f, kEps);
        NOVA_CHECK_NEAR(p.velocity.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(p.age, 0.0f, kEps);
        NOVA_CHECK_NEAR(p.lifetime, 1.0f, kEps);
        NOVA_CHECK_NEAR(p.size, 4.0f, kEps);
        NOVA_CHECK_NEAR(p.startSize, 4.0f, kEps);
        NOVA_CHECK_NEAR(p.endSize, 0.0f, kEps);
        NOVA_CHECK_NEAR(p.color.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(p.color.w, 1.0f, kEps);
        NOVA_CHECK_NEAR(p.rotation, 0.25f, kEps);
        NOVA_CHECK_TRUE(p.alive());
        NOVA_CHECK_NEAR(p.progress(), 0.0f, kEps);
    }

    // ---- update: velocity + position + age ----
    {
        ParticleEmitter emitter(straightConfig());
        emitter.emit(1);

        emitter.update(0.5f);
        NOVA_CHECK_EQ(emitter.aliveCount(), 1);
        const Particle& p = emitter.particles()[0];
        NOVA_CHECK_NEAR(p.age, 0.5f, kEps);
        NOVA_CHECK_NEAR(p.position.x, 5.0f, kEps);     // 10 * 0.5
        NOVA_CHECK_NEAR(p.position.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(p.velocity.x, 10.0f, kEps);
        NOVA_CHECK_NEAR(p.progress(), 0.5f, kEps);

        emitter.update(0.25f);
        NOVA_CHECK_NEAR(emitter.particles()[0].age, 0.75f, kEps);
        NOVA_CHECK_NEAR(emitter.particles()[0].position.x, 7.5f, kEps);

        // lifetime 1.0 — 0.3 aur chalao to mar jayega
        emitter.update(0.3f);
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
    }

    // ---- gravity ----
    {
        EmitterConfig config = straightConfig();
        config.speedMin = 0.0f;
        config.speedMax = 0.0f;
        config.gravity = Vec2(0.0f, -10.0f);
        config.lifetimeMin = 5.0f;              // 1 second ke baad bhi zinda rahe
        config.lifetimeMax = 5.0f;
        ParticleEmitter emitter(config);
        emitter.emit(1);

        emitter.update(1.0f);
        NOVA_CHECK_EQ(emitter.aliveCount(), 1);
        const Particle& p = emitter.particles()[0];
        NOVA_CHECK_NEAR(p.velocity.y, -10.0f, kEps);
        NOVA_CHECK_NEAR(p.position.y, -10.0f, kEps);    // velocity pehle, phir position
        NOVA_CHECK_NEAR(p.position.x, 0.0f, kEps);
    }

    // ---- size aur rang life ke saath badalte hain ----
    {
        ParticleEmitter emitter(straightConfig());
        emitter.emit(1);

        emitter.update(0.5f);
        const Particle& p = emitter.particles()[0];
        NOVA_CHECK_NEAR(p.size, 2.0f, kEps);            // 4 -> 0 ka aadha
        NOVA_CHECK_NEAR(p.color.x, 0.5f, kEps);         // 1 -> 0 ka aadha
        NOVA_CHECK_NEAR(p.color.w, 0.5f, kEps);         // alpha bhi aadha

        emitter.update(0.25f);
        NOVA_CHECK_NEAR(emitter.particles()[0].size, 1.0f, kEps);
        NOVA_CHECK_NEAR(emitter.particles()[0].color.w, 0.25f, kEps);
    }

    // ---- rotation / angularVelocity ----
    {
        EmitterConfig config = straightConfig();
        config.startRotation = 0.5f;
        config.rotationSpeedMin = 2.0f;
        config.rotationSpeedMax = 2.0f;
        config.lifetimeMin = 5.0f;
        config.lifetimeMax = 5.0f;
        ParticleEmitter emitter(config);
        emitter.emit(1);

        emitter.update(0.5f);
        const Particle& p = emitter.particles()[0];
        NOVA_CHECK_NEAR(p.angularVelocity, 2.0f, kEps);
        NOVA_CHECK_NEAR(p.rotation, 1.5f, kEps);        // 0.5 + 2 * 0.5
    }

    // ---- angle + spread ----
    {
        EmitterConfig config = straightConfig();
        config.angleDegrees = 90.0f;                    // upar
        config.spreadDegrees = 0.0f;
        config.speedMin = 3.0f;
        config.speedMax = 3.0f;
        ParticleEmitter emitter(config);
        emitter.emit(1);
        NOVA_CHECK_NEAR(emitter.particles()[0].velocity.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(emitter.particles()[0].velocity.y, 3.0f, kEps);

        // spread ke andar hi rehta hai (90 +- 30 = 60..120 degree -> y positive)
        config.spreadDegrees = 60.0f;
        ParticleEmitter wide(config);
        wide.emit(30);
        bool allUp = true;
        for (const Particle& p : wide.particles()) {
            if (p.velocity.y <= 0.0f) { allUp = false; }
        }
        NOVA_CHECK_TRUE(allUp);
        NOVA_CHECK_EQ(wide.aliveCount(), 30);
    }

    // ---- lifetime range + ulte min/max ----
    {
        EmitterConfig config = straightConfig();
        config.lifetimeMin = 0.5f;
        config.lifetimeMax = 2.0f;
        ParticleEmitter emitter(config);
        emitter.emit(40);
        bool inRange = true;
        for (const Particle& p : emitter.particles()) {
            if (p.lifetime < 0.5f - kEps || p.lifetime > 2.0f + kEps) { inRange = false; }
        }
        NOVA_CHECK_TRUE(inRange);

        // min > max likh diya -> bhi theek (swap ho jata hai)
        EmitterConfig swapped = straightConfig();
        swapped.lifetimeMin = 3.0f;
        swapped.lifetimeMax = 1.0f;
        ParticleEmitter reverse(swapped);
        reverse.emit(20);
        bool swappedOk = true;
        for (const Particle& p : reverse.particles()) {
            if (p.lifetime < 1.0f - kEps || p.lifetime > 3.0f + kEps) { swappedOk = false; }
        }
        NOVA_CHECK_TRUE(swappedOk);
    }

    // ---- speed range ----
    {
        EmitterConfig config = straightConfig();
        config.speedMin = 2.0f;
        config.speedMax = 6.0f;
        config.spreadDegrees = 360.0f;
        ParticleEmitter emitter(config);
        emitter.emit(50);
        bool inRange = true;
        for (const Particle& p : emitter.particles()) {
            const float speed = p.velocity.length();
            if (speed < 2.0f - kEps || speed > 6.0f + kEps) { inRange = false; }
        }
        NOVA_CHECK_TRUE(inRange);
        NOVA_CHECK_EQ(emitter.aliveCount(), 50);
    }

    // ---- spawnRate: accumulator se ----
    {
        EmitterConfig config = straightConfig();
        config.spawnRate = 10.0f;              // 10 / second
        config.burstCount = 0;
        config.lifetimeMin = 10.0f;
        config.lifetimeMax = 10.0f;
        ParticleEmitter emitter(config);
        emitter.start();
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);

        emitter.update(0.05f);                 // 0.5 particle -> abhi koi nahi
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
        NOVA_CHECK_NEAR(emitter.spawnAccumulator(), 0.5f, kEps);

        emitter.update(0.05f);                 // 0.5 + 0.5 = 1 -> ek particle
        NOVA_CHECK_EQ(emitter.aliveCount(), 1);

        for (int i = 0; i < 10; ++i) { emitter.update(0.1f); }   // 1 second aur
        NOVA_CHECK_GE(emitter.aliveCount(), 10);
        NOVA_CHECK_LE(emitter.aliveCount(), 12);
    }

    // ---- start() ka burst ----
    {
        EmitterConfig config = straightConfig();
        config.burstCount = 8;
        config.spawnRate = 0.0f;
        config.lifetimeMin = 5.0f;
        config.lifetimeMax = 5.0f;
        ParticleEmitter emitter(config);

        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
        emitter.start();
        NOVA_CHECK_TRUE(emitter.isRunning());
        NOVA_CHECK_EQ(emitter.aliveCount(), 8);
        emitter.update(0.1f);
        NOVA_CHECK_EQ(emitter.aliveCount(), 8);
    }

    // ---- stop(): naye particle band, purane chalte rehte hain ----
    {
        EmitterConfig config = straightConfig();
        config.spawnRate = 100.0f;
        config.lifetimeMin = 5.0f;
        config.lifetimeMax = 5.0f;
        ParticleEmitter emitter(config);
        emitter.start();
        emitter.update(0.1f);
        const std::size_t spawned = emitter.aliveCount();
        NOVA_CHECK_GE(spawned, 10);

        emitter.stop();
        NOVA_CHECK_FALSE(emitter.isRunning());
        emitter.update(0.1f);
        NOVA_CHECK_EQ(emitter.aliveCount(), spawned);   // koi naya nahi

        // purane particle abhi bhi chal rahe hain (age badha)
        NOVA_CHECK_GT(emitter.particles()[0].age, 0.1f);
    }

    // ---- maxParticles ka cap ----
    {
        EmitterConfig config = straightConfig();
        config.maxParticles = 5;
        config.spawnRate = 1000.0f;
        config.lifetimeMin = 10.0f;
        config.lifetimeMax = 10.0f;
        ParticleEmitter emitter(config);

        NOVA_CHECK_EQ(emitter.capacity(), 5);
        NOVA_CHECK_EQ(emitter.emit(20), 5);            // sirf 5 bane
        NOVA_CHECK_EQ(emitter.aliveCount(), 5);
        NOVA_CHECK_EQ(emitter.emit(20), 0);            // ab jagah nahi

        emitter.start();                               // spawnRate 1000, phir bhi 5
        for (int i = 0; i < 30; ++i) { emitter.update(1.0f / 30.0f); }
        NOVA_CHECK_EQ(emitter.aliveCount(), 5);
        NOVA_CHECK_LE(emitter.spawnAccumulator(), 1.0f);    // accumulator jama nahi hota

        // particles marne ke baad phir se jagah ban jaati hai
        emitter.update(20.0f);
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
        NOVA_CHECK_EQ(emitter.emit(3), 3);
        NOVA_CHECK_EQ(emitter.aliveCount(), 3);
    }

    // ---- maxParticles == 0 ----
    {
        EmitterConfig config = straightConfig();
        config.maxParticles = 0;
        config.spawnRate = 50.0f;
        config.burstCount = 4;
        ParticleEmitter emitter(config);
        emitter.start();
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
        NOVA_CHECK_EQ(emitter.emit(10), 0);
        emitter.update(0.5f);
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
        NOVA_CHECK_LE(emitter.spawnAccumulator(), 1.0f);
        NOVA_CHECK_EQ(emitter.particles().size(), 0);
    }

    // ---- clear() ----
    {
        ParticleEmitter emitter(straightConfig());
        emitter.emit(6);
        NOVA_CHECK_EQ(emitter.aliveCount(), 6);
        emitter.clear();
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
        NOVA_CHECK_TRUE(emitter.particles().empty());
        NOVA_CHECK_NEAR(emitter.spawnAccumulator(), 0.0f, kEps);
    }

    // ---- setPosition: naye particle nayi jagah par ----
    {
        ParticleEmitter emitter(straightConfig());
        emitter.emit(1);
        NOVA_CHECK_NEAR(emitter.particles()[0].position.x, 0.0f, kEps);

        emitter.setPosition(Vec2(20.0f, -5.0f));
        NOVA_CHECK_NEAR(emitter.position().x, 20.0f, kEps);
        emitter.emit(1);
        NOVA_CHECK_EQ(emitter.aliveCount(), 2);
        NOVA_CHECK_NEAR(emitter.particles()[1].position.x, 20.0f, kEps);
        NOVA_CHECK_NEAR(emitter.particles()[1].position.y, -5.0f, kEps);
        NOVA_CHECK_NEAR(emitter.particles()[0].position.x, 0.0f, kEps);   // purana wahi
    }

    // ---- determinism: same seed -> bilkul same particles ----
    {
        EmitterConfig config;
        config.seed = 4242;
        config.spawnRate = 30.0f;
        config.burstCount = 12;
        config.spreadDegrees = 90.0f;
        config.speedMin = 1.0f;
        config.speedMax = 8.0f;
        config.lifetimeMin = 0.3f;
        config.lifetimeMax = 1.5f;
        config.maxParticles = 500;

        ParticleEmitter a(config);
        ParticleEmitter b(config);
        a.start();
        b.start();
        for (int i = 0; i < 40; ++i) {
            a.update(1.0f / 60.0f);
            b.update(1.0f / 60.0f);
        }

        NOVA_CHECK_EQ(a.aliveCount(), b.aliveCount());
        NOVA_CHECK_GT(a.aliveCount(), 0);
        const std::size_t count = a.aliveCount() < b.aliveCount() ? a.aliveCount() : b.aliveCount();
        for (std::size_t i = 0; i < count; ++i) {
            NOVA_CHECK_NEAR(a.particles()[i].position.x, b.particles()[i].position.x, 1e-6f);
            NOVA_CHECK_NEAR(a.particles()[i].position.y, b.particles()[i].position.y, 1e-6f);
            NOVA_CHECK_NEAR(a.particles()[i].lifetime, b.particles()[i].lifetime, 1e-6f);
            NOVA_CHECK_NEAR(a.particles()[i].velocity.x, b.particles()[i].velocity.x, 1e-6f);
        }
    }

    // ---- alag seed -> alag particles ----
    {
        EmitterConfig config = straightConfig();
        config.speedMin = 1.0f;
        config.speedMax = 8.0f;
        config.spreadDegrees = 360.0f;
        config.seed = 1;
        ParticleEmitter a(config);
        config.seed = 2;
        ParticleEmitter b(config);
        a.emit(10);
        b.emit(10);

        bool different = false;
        for (std::size_t i = 0; i < 10; ++i) {
            if (std::fabs(a.particles()[i].velocity.x - b.particles()[i].velocity.x) > 1e-4f ||
                std::fabs(a.particles()[i].lifetime - b.particles()[i].lifetime) > 1e-4f) {
                different = true;
            }
        }
        NOVA_CHECK_TRUE(different);
    }

    // ---- setSeed() se wahi stream milta hai ----
    {
        EmitterConfig config = straightConfig();
        config.speedMin = 1.0f;
        config.speedMax = 9.0f;
        config.spreadDegrees = 360.0f;
        ParticleEmitter a(config);
        ParticleEmitter b(config);
        b.setSeed(config.seed);            // wahi seed
        a.emit(8);
        b.emit(8);
        bool same = true;
        for (std::size_t i = 0; i < 8; ++i) {
            if (std::fabs(a.particles()[i].velocity.y - b.particles()[i].velocity.y) > 1e-6f) { same = false; }
        }
        NOVA_CHECK_TRUE(same);
        NOVA_CHECK_NEAR(b.config().seed, static_cast<float>(config.seed), 1.0f);

        b.setSeed(99);
        b.emit(1);
        NOVA_CHECK_EQ(b.aliveCount(), 9);   // seed badalne se particles nahi udte
    }

    // ---- Particle::progress() / alive() ----
    {
        Particle p;
        p.age = 0.25f;
        p.lifetime = 0.5f;
        NOVA_CHECK_NEAR(p.progress(), 0.5f, kEps);
        NOVA_CHECK_TRUE(p.alive());

        p.age = 0.75f;
        NOVA_CHECK_NEAR(p.progress(), 1.0f, kEps);     // clamp
        NOVA_CHECK_FALSE(p.alive());

        p.lifetime = 0.0f;                              // galat lifetime -> 1
        NOVA_CHECK_NEAR(p.progress(), 1.0f, kEps);
        p.lifetime = -1.0f;
        NOVA_CHECK_NEAR(p.progress(), 1.0f, kEps);
        NOVA_CHECK_FALSE(p.alive());
    }

    // ---- lifetime 0 / NaN jaisa galat config ----
    {
        EmitterConfig config = straightConfig();
        config.lifetimeMin = 0.0f;
        config.lifetimeMax = 0.0f;
        ParticleEmitter emitter(config);
        NOVA_CHECK_EQ(emitter.emit(3), 3);
        bool positive = true;
        for (const Particle& p : emitter.particles()) {
            if (!(p.lifetime > 0.0f)) { positive = false; }
        }
        NOVA_CHECK_TRUE(positive);
        emitter.update(0.001f);
        NOVA_CHECK_EQ(emitter.aliveCount(), 0);
    }

    // ---- bahut lamba update: ek hi frame me kai particles, cap ke andar ----
    {
        EmitterConfig config = straightConfig();
        config.spawnRate = 100.0f;
        config.lifetimeMin = 0.05f;
        config.lifetimeMax = 0.05f;
        config.maxParticles = 50;
        ParticleEmitter emitter(config);
        emitter.start();
        emitter.update(1.0f);
        NOVA_CHECK_LE(emitter.aliveCount(), 50);
        emitter.update(1.0f);           // purane mar gaye, naye cap ke andar
        NOVA_CHECK_LE(emitter.aliveCount(), 50);
        NOVA_CHECK_GE(emitter.aliveCount(), 0);
    }

    // ---- particles() const access ----
    {
        ParticleEmitter emitter(straightConfig());
        emitter.emit(4);
        const ParticleEmitter& view = emitter;
        NOVA_CHECK_EQ(view.particles().size(), 4);
        NOVA_CHECK_EQ(view.aliveCount(), 4);
        NOVA_CHECK_TRUE(view.particles()[0].alive());
    }

NOVA_TEST_END()
