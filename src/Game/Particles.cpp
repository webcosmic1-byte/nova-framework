// ============================================================
//  nova::Game particles — implementation
// ============================================================

#include <nova/Game/Particles.hpp>

#include <algorithm>
#include <cmath>

namespace nova {

namespace {

constexpr float kPi = 3.14159265358979323846f;

float clamp01(float value)
{
    if (value < 0.0f) { return 0.0f; }
    if (value > 1.0f) { return 1.0f; }
    return value;
}

// min / max ulta likh diye ho to bhi theek chale
void orderRange(float& low, float& high)
{
    if (low > high) { std::swap(low, high); }
}

} // namespace

// ============================================================
//  Particle
// ============================================================
float Particle::progress() const
{
    if (!(lifetime > 0.0f)) { return 1.0f; }
    return clamp01(age / lifetime);
}

// ============================================================
//  ParticleEmitter
// ============================================================
ParticleEmitter::ParticleEmitter()
    : rng_(EmitterConfig().seed)
{
}

ParticleEmitter::ParticleEmitter(const EmitterConfig& config)
    : config_(config),
      rng_(config.seed)
{
}

void ParticleEmitter::setConfig(const EmitterConfig& config)
{
    config_ = config;
}

void ParticleEmitter::setPosition(const Vec2& position)
{
    config_.position = position;
}

void ParticleEmitter::setSeed(std::uint64_t seed)
{
    config_.seed = seed;
    rng_.seed(seed);
}

void ParticleEmitter::reseed()
{
    rng_.reseed();
}

void ParticleEmitter::start()
{
    running_ = true;
    accumulator_ = 0.0f;
    if (config_.burstCount > 0) {
        emit(static_cast<std::size_t>(config_.burstCount));
    }
}

void ParticleEmitter::stop()
{
    running_ = false;
}

void ParticleEmitter::clear()
{
    particles_.clear();
    accumulator_ = 0.0f;
}

bool ParticleEmitter::emitOne()
{
    if (config_.maxParticles == 0 || particles_.size() >= config_.maxParticles) {
        return false;
    }

    // ---- lifetime ----
    float lifetimeLow = config_.lifetimeMin;
    float lifetimeHigh = config_.lifetimeMax;
    orderRange(lifetimeLow, lifetimeHigh);
    if (lifetimeLow < 1e-4f) { lifetimeLow = 1e-4f; }
    if (lifetimeHigh < lifetimeLow) { lifetimeHigh = lifetimeLow; }
    const float lifetime = static_cast<float>(rng_.uniform(lifetimeLow, lifetimeHigh));

    // ---- speed ----
    float speedLow = config_.speedMin;
    float speedHigh = config_.speedMax;
    orderRange(speedLow, speedHigh);
    if (speedLow < 0.0f) { speedLow = 0.0f; }
    if (speedHigh < speedLow) { speedHigh = speedLow; }
    const float speed = static_cast<float>(rng_.uniform(speedLow, speedHigh));

    // ---- direction: angleDegrees ke aas-paas spreadDegrees ka cone ----
    const float halfSpread = config_.spreadDegrees * 0.5f;
    const float offset = static_cast<float>(rng_.uniform(-halfSpread, halfSpread));
    const float radians = (config_.angleDegrees + offset) * (kPi / 180.0f);

    // ---- rotation speed ----
    float spinLow = config_.rotationSpeedMin;
    float spinHigh = config_.rotationSpeedMax;
    orderRange(spinLow, spinHigh);
    const float spin = static_cast<float>(rng_.uniform(spinLow, spinHigh));

    Particle particle;
    particle.position = config_.position;
    particle.velocity = Vec2::fromAngle(radians) * speed;
    particle.age = 0.0f;
    particle.lifetime = lifetime;
    particle.size = config_.startSize;
    particle.startSize = config_.startSize;
    particle.endSize = config_.endSize;
    particle.color = config_.startColor;
    particle.startColor = config_.startColor;
    particle.endColor = config_.endColor;
    particle.rotation = config_.startRotation;
    particle.angularVelocity = spin;
    particle.gravity = config_.gravity;

    particles_.push_back(particle);
    return true;
}

std::size_t ParticleEmitter::emit(std::size_t count)
{
    std::size_t spawned = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (!emitOne()) { break; }
        ++spawned;
    }
    return spawned;
}

void ParticleEmitter::advance(float dt)
{
    std::size_t write = 0;
    for (std::size_t read = 0; read < particles_.size(); ++read) {
        Particle& particle = particles_[read];

        particle.age += dt;
        if (!(particle.age < particle.lifetime)) { continue; }   // mar gaya -> hata do

        particle.velocity += particle.gravity * dt;
        particle.position += particle.velocity * dt;
        particle.rotation += particle.angularVelocity * dt;

        // life ke hisaab se size aur rang (start -> end)
        const float t = particle.progress();
        particle.size = particle.startSize + (particle.endSize - particle.startSize) * t;
        particle.color = particle.startColor.lerp(particle.endColor, t);

        if (write != read) { particles_[write] = particle; }
        ++write;
    }
    particles_.resize(write);
}

void ParticleEmitter::update(float dt)
{
    // zero / negative / NaN dt -> kuch nahi hota
    if (!(dt > 0.0f)) { return; }

    if (running_ && config_.spawnRate > 0.0f) {
        accumulator_ += config_.spawnRate * dt;

        // ek frame me zyada se zyada maxParticles baar koshish (budget)
        std::size_t budget = config_.maxParticles;
        while (accumulator_ >= 1.0f && budget > 0) {
            accumulator_ -= 1.0f;
            --budget;
            if (!emitOne()) { break; }          // jagah nahi -> bacha hua hissa clamp
        }
        // poora bhar chuka ho to accumulator bewajah badhta nahi rahe
        if (accumulator_ >= 1.0f) { accumulator_ = 1.0f; }
    }

    advance(dt);
}

} // namespace nova
