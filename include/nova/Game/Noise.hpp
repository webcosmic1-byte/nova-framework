#pragma once

#include <cstdint>

namespace nova {

// ============================================================
//  nova::PerlinNoise — Perlin gradient noise (2D + 3D) + fbm
//
//  Usage:
//      nova::PerlinNoise noise(42);          // seed
//      float h = noise.noise(3.5f, 7.2f);    // ~[-1, 1]
//      float f = noise.fbm(3.5f, 7.2f, 4);   // 4 octaves, ~[-1, 1]
//
//  Same seed -> same output (deterministic). Lattice points (integer x/y/z)
//  par Perlin noise 0 deta hai.
// ============================================================
class PerlinNoise {
public:
    explicit PerlinNoise(std::uint32_t seed = 0);

    float noise(float x, float y) const;             // ~[-1, 1]
    float noise(float x, float y, float z) const;    // ~[-1, 1]

    // fractal Brownian motion: kai octaves ka sum, ~[-1, 1]
    float fbm(float x, float y, int octaves = 4, float lacunarity = 2.0f, float gain = 0.5f) const;
    float fbm(float x, float y, float z, int octaves = 4,
              float lacunarity = 2.0f, float gain = 0.5f) const;

    // abs(noise) ka sum — clouds / ridges ke liye, [0, 1]
    float turbulence(float x, float y, int octaves = 4,
                     float lacunarity = 2.0f, float gain = 0.5f) const;

    std::uint32_t seed() const { return seed_; }

private:
    static float fade(float t);
    static float grad(int hash, float x, float y, float z);
    static float lerp(float a, float b, float t);

    std::uint32_t seed_ = 0;
    int perm_[512];
};

// ============================================================
//  nova::SimplexNoise — Simplex noise (2D + 3D) + fbm
//
//  Usage:
//      nova::SimplexNoise noise(42);
//      float v = noise.noise(3.5f, 7.2f);    // ~[-1, 1]
//      float f = noise.fbm(3.5f, 7.2f, 4);
//
//  Perlin se halka aur isotropic (kisi direction me banawati pattern nahi).
// ============================================================
class SimplexNoise {
public:
    explicit SimplexNoise(std::uint32_t seed = 0);

    float noise(float x, float y) const;             // ~[-1, 1]
    float noise(float x, float y, float z) const;    // ~[-1, 1]

    float fbm(float x, float y, int octaves = 4, float lacunarity = 2.0f, float gain = 0.5f) const;
    float fbm(float x, float y, float z, int octaves = 4,
              float lacunarity = 2.0f, float gain = 0.5f) const;

    std::uint32_t seed() const { return seed_; }

private:
    std::uint32_t seed_ = 0;
    int perm_[512];
};

} // namespace nova
