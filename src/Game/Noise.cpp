// ============================================================
//  nova::PerlinNoise / nova::SimplexNoise — implementation
// ============================================================

#include <nova/Game/Noise.hpp>

#include <cmath>
#include <cstdint>

namespace nova {

namespace {

// Portable permutation table.
// Pehle std::mt19937 + std::shuffle tha, jo har standard library me alag
// shuffle karta hai (libstdc++ vs libc++/MSVC) — isliye same seed par
// different platforms par alag noise aata tha. Ab splitmix32 + apna
// Fisher-Yates hai: same seed -> har platform par bilkul same noise.
void fillPermutation(int perm[512], std::uint32_t seed)
{
    int table[256];
    for (int i = 0; i < 256; ++i) { table[i] = i; }

    std::uint32_t state = seed;
    auto nextRandom = [&state]() -> std::uint32_t {
        state += 0x9E3779B9u;
        std::uint32_t z = state;
        z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13)) * 0xC2B2AE35u;
        return z ^ (z >> 16);
    };

    for (int i = 255; i > 0; --i) {
        const int j = static_cast<int>(nextRandom() % static_cast<std::uint32_t>(i + 1));
        const int swap = table[i];
        table[i] = table[j];
        table[j] = swap;
    }

    for (int i = 0; i < 512; ++i) { perm[i] = table[i & 255]; }
}

float clampUnit(float value)
{
    if (value > 1.0f) { return 1.0f; }
    if (value < -1.0f) { return -1.0f; }
    return value;
}

// Simplex ke 12 gradient vectors
const float kGrad3[12][3] = {
    {1.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 0.0f}, {1.0f, -1.0f, 0.0f}, {-1.0f, -1.0f, 0.0f},
    {1.0f, 0.0f, 1.0f}, {-1.0f, 0.0f, 1.0f}, {1.0f, 0.0f, -1.0f}, {-1.0f, 0.0f, -1.0f},
    {0.0f, 1.0f, 1.0f}, {0.0f, -1.0f, 1.0f}, {0.0f, 1.0f, -1.0f}, {0.0f, -1.0f, -1.0f}
};

float gradDot(int gradient, float x, float y, float z)
{
    return kGrad3[gradient][0] * x + kGrad3[gradient][1] * y + kGrad3[gradient][2] * z;
}

} // namespace

// ============================================================
//  PerlinNoise
// ============================================================

PerlinNoise::PerlinNoise(std::uint32_t seed) : seed_(seed)
{
    fillPermutation(perm_, seed);
}

float PerlinNoise::fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

float PerlinNoise::lerp(float a, float b, float t) { return a + t * (b - a); }

float PerlinNoise::grad(int hash, float x, float y, float z)
{
    const int h = hash & 15;
    const float u = h < 8 ? x : y;
    const float v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
    return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
}

float PerlinNoise::noise(float x, float y) const
{
    const float floorX = std::floor(x);
    const float floorY = std::floor(y);
    const int xi = static_cast<int>(floorX) & 255;
    const int yi = static_cast<int>(floorY) & 255;
    const float xf = x - floorX;
    const float yf = y - floorY;

    const float u = fade(xf);
    const float v = fade(yf);

    const int aa = perm_[perm_[xi] + yi];
    const int ab = perm_[perm_[xi] + yi + 1];
    const int ba = perm_[perm_[xi + 1] + yi];
    const int bb = perm_[perm_[xi + 1] + yi + 1];

    const float bottom = lerp(grad(aa, xf, yf, 0.0f), grad(ba, xf - 1.0f, yf, 0.0f), u);
    const float top = lerp(grad(ab, xf, yf - 1.0f, 0.0f), grad(bb, xf - 1.0f, yf - 1.0f, 0.0f), u);
    // 2D Perlin ka max ~0.707 hota hai -> sqrt(2) se ~[-1, 1]
    return clampUnit(lerp(bottom, top, v) * 1.41421356f);
}

float PerlinNoise::noise(float x, float y, float z) const
{
    const float floorX = std::floor(x);
    const float floorY = std::floor(y);
    const float floorZ = std::floor(z);
    const int xi = static_cast<int>(floorX) & 255;
    const int yi = static_cast<int>(floorY) & 255;
    const int zi = static_cast<int>(floorZ) & 255;
    const float xf = x - floorX;
    const float yf = y - floorY;
    const float zf = z - floorZ;

    const float u = fade(xf);
    const float v = fade(yf);
    const float w = fade(zf);

    // Perlin ke reference formula jaisa: +1 permutation INDEX par lagta hai
    // (p[A+1]), na ki result par — warna a+... 511 cross karke perm_[512] par
    // out-of-bounds read ho jaata tha. Ab har index <= 511 rehta hai.
    const int a = perm_[xi] + yi;
    const int aa = perm_[a] + zi;
    const int ab = perm_[a + 1] + zi;
    const int b = perm_[xi + 1] + yi;
    const int ba = perm_[b] + zi;
    const int bb = perm_[b + 1] + zi;

    const float x1 = lerp(grad(perm_[aa], xf, yf, zf),
                          grad(perm_[ba], xf - 1.0f, yf, zf), u);
    const float x2 = lerp(grad(perm_[ab], xf, yf - 1.0f, zf),
                          grad(perm_[bb], xf - 1.0f, yf - 1.0f, zf), u);
    const float y1 = lerp(x1, x2, v);

    const float x3 = lerp(grad(perm_[aa + 1], xf, yf, zf - 1.0f),
                          grad(perm_[ba + 1], xf - 1.0f, yf, zf - 1.0f), u);
    const float x4 = lerp(grad(perm_[ab + 1], xf, yf - 1.0f, zf - 1.0f),
                          grad(perm_[bb + 1], xf - 1.0f, yf - 1.0f, zf - 1.0f), u);
    const float y2 = lerp(x3, x4, v);

    return clampUnit(lerp(y1, y2, w) * 1.15470054f);
}

float PerlinNoise::fbm(float x, float y, int octaves, float lacunarity, float gain) const
{
    if (octaves < 1) { return 0.0f; }
    float sum = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * noise(x * frequency, y * frequency);
        total += amplitude;
        amplitude *= gain;
        frequency *= lacunarity;
    }
    if (total <= 0.0f) { return 0.0f; }
    return clampUnit(sum / total);
}

float PerlinNoise::fbm(float x, float y, float z, int octaves, float lacunarity, float gain) const
{
    if (octaves < 1) { return 0.0f; }
    float sum = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * noise(x * frequency, y * frequency, z * frequency);
        total += amplitude;
        amplitude *= gain;
        frequency *= lacunarity;
    }
    if (total <= 0.0f) { return 0.0f; }
    return clampUnit(sum / total);
}

float PerlinNoise::turbulence(float x, float y, int octaves, float lacunarity, float gain) const
{
    if (octaves < 1) { return 0.0f; }
    float sum = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * std::fabs(noise(x * frequency, y * frequency));
        total += amplitude;
        amplitude *= gain;
        frequency *= lacunarity;
    }
    if (total <= 0.0f) { return 0.0f; }
    return clampUnit(sum / total);
}

// ============================================================
//  SimplexNoise
// ============================================================

SimplexNoise::SimplexNoise(std::uint32_t seed) : seed_(seed)
{
    fillPermutation(perm_, seed);
}

float SimplexNoise::noise(float x, float y) const
{
    const float F2 = 0.3660254037844386f;    // 0.5 * (sqrt(3) - 1)
    const float G2 = 0.21132486540518713f;   // (3 - sqrt(3)) / 6

    const float s = (x + y) * F2;
    const int i = static_cast<int>(std::floor(x + s));
    const int j = static_cast<int>(std::floor(y + s));
    const float t = static_cast<float>(i + j) * G2;
    const float X0 = static_cast<float>(i) - t;
    const float Y0 = static_cast<float>(j) - t;
    const float x0 = x - X0;
    const float y0 = y - Y0;

    int i1 = 0;
    int j1 = 0;
    if (x0 > y0) { i1 = 1; j1 = 0; } else { i1 = 0; j1 = 1; }

    const float x1 = x0 - static_cast<float>(i1) + G2;
    const float y1 = y0 - static_cast<float>(j1) + G2;
    const float x2 = x0 - 1.0f + 2.0f * G2;
    const float y2 = y0 - 1.0f + 2.0f * G2;

    const int ii = i & 255;
    const int jj = j & 255;
    const int gi0 = perm_[ii + perm_[jj]] % 12;
    const int gi1 = perm_[ii + i1 + perm_[jj + j1]] % 12;
    const int gi2 = perm_[ii + 1 + perm_[jj + 1]] % 12;

    float n0 = 0.0f;
    float t0 = 0.5f - x0 * x0 - y0 * y0;
    if (t0 > 0.0f) { t0 *= t0; n0 = t0 * t0 * gradDot(gi0, x0, y0, 0.0f); }

    float n1 = 0.0f;
    float t1 = 0.5f - x1 * x1 - y1 * y1;
    if (t1 > 0.0f) { t1 *= t1; n1 = t1 * t1 * gradDot(gi1, x1, y1, 0.0f); }

    float n2 = 0.0f;
    float t2 = 0.5f - x2 * x2 - y2 * y2;
    if (t2 > 0.0f) { t2 *= t2; n2 = t2 * t2 * gradDot(gi2, x2, y2, 0.0f); }

    return clampUnit(70.0f * (n0 + n1 + n2));
}

float SimplexNoise::noise(float x, float y, float z) const
{
    const float F3 = 1.0f / 3.0f;
    const float G3 = 1.0f / 6.0f;

    const float s = (x + y + z) * F3;
    const int i = static_cast<int>(std::floor(x + s));
    const int j = static_cast<int>(std::floor(y + s));
    const int k = static_cast<int>(std::floor(z + s));
    const float t = static_cast<float>(i + j + k) * G3;
    const float X0 = static_cast<float>(i) - t;
    const float Y0 = static_cast<float>(j) - t;
    const float Z0 = static_cast<float>(k) - t;
    const float x0 = x - X0;
    const float y0 = y - Y0;
    const float z0 = z - Z0;

    int i1 = 0;
    int j1 = 0;
    int k1 = 0;
    int i2 = 0;
    int j2 = 0;
    int k2 = 0;
    if (x0 >= y0) {
        if (y0 >= z0) { i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 1; k2 = 0; }
        else if (x0 >= z0) { i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 0; k2 = 1; }
        else { i1 = 0; j1 = 0; k1 = 1; i2 = 1; j2 = 0; k2 = 1; }
    } else {
        if (y0 < z0) { i1 = 0; j1 = 0; k1 = 1; i2 = 0; j2 = 1; k2 = 1; }
        else if (x0 < z0) { i1 = 0; j1 = 1; k1 = 0; i2 = 0; j2 = 1; k2 = 1; }
        else { i1 = 0; j1 = 1; k1 = 0; i2 = 1; j2 = 1; k2 = 0; }
    }

    const float x1 = x0 - static_cast<float>(i1) + G3;
    const float y1 = y0 - static_cast<float>(j1) + G3;
    const float z1 = z0 - static_cast<float>(k1) + G3;
    const float x2 = x0 - static_cast<float>(i2) + 2.0f * G3;
    const float y2 = y0 - static_cast<float>(j2) + 2.0f * G3;
    const float z2 = z0 - static_cast<float>(k2) + 2.0f * G3;
    const float x3 = x0 - 1.0f + 3.0f * G3;
    const float y3 = y0 - 1.0f + 3.0f * G3;
    const float z3 = z0 - 1.0f + 3.0f * G3;

    const int ii = i & 255;
    const int jj = j & 255;
    const int kk = k & 255;
    const int gi0 = perm_[ii + perm_[jj + perm_[kk]]] % 12;
    const int gi1 = perm_[ii + i1 + perm_[jj + j1 + perm_[kk + k1]]] % 12;
    const int gi2 = perm_[ii + i2 + perm_[jj + j2 + perm_[kk + k2]]] % 12;
    const int gi3 = perm_[ii + 1 + perm_[jj + 1 + perm_[kk + 1]]] % 12;

    float n0 = 0.0f;
    float t0 = 0.6f - x0 * x0 - y0 * y0 - z0 * z0;
    if (t0 > 0.0f) { t0 *= t0; n0 = t0 * t0 * gradDot(gi0, x0, y0, z0); }

    float n1 = 0.0f;
    float t1 = 0.6f - x1 * x1 - y1 * y1 - z1 * z1;
    if (t1 > 0.0f) { t1 *= t1; n1 = t1 * t1 * gradDot(gi1, x1, y1, z1); }

    float n2 = 0.0f;
    float t2 = 0.6f - x2 * x2 - y2 * y2 - z2 * z2;
    if (t2 > 0.0f) { t2 *= t2; n2 = t2 * t2 * gradDot(gi2, x2, y2, z2); }

    float n3 = 0.0f;
    float t3 = 0.6f - x3 * x3 - y3 * y3 - z3 * z3;
    if (t3 > 0.0f) { t3 *= t3; n3 = t3 * t3 * gradDot(gi3, x3, y3, z3); }

    return clampUnit(32.0f * (n0 + n1 + n2 + n3));
}

float SimplexNoise::fbm(float x, float y, int octaves, float lacunarity, float gain) const
{
    if (octaves < 1) { return 0.0f; }
    float sum = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * noise(x * frequency, y * frequency);
        total += amplitude;
        amplitude *= gain;
        frequency *= lacunarity;
    }
    if (total <= 0.0f) { return 0.0f; }
    return clampUnit(sum / total);
}

float SimplexNoise::fbm(float x, float y, float z, int octaves, float lacunarity, float gain) const
{
    if (octaves < 1) { return 0.0f; }
    float sum = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * noise(x * frequency, y * frequency, z * frequency);
        total += amplitude;
        amplitude *= gain;
        frequency *= lacunarity;
    }
    if (total <= 0.0f) { return 0.0f; }
    return clampUnit(sum / total);
}

} // namespace nova
