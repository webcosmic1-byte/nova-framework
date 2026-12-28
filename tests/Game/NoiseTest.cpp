// ============================================================
//  nova::Game noise self-check — PerlinNoise / SimplexNoise
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>

using namespace nova;

namespace {

// alag seed -> alag noise. Ek point par tie ho sakta hai (Perlin half-integer
// par 4 corner gradients ka average hota hai), isliye poore grid par sum dekhte hain.
float seedDifference(const PerlinNoise& a, const PerlinNoise& b)
{
    float total = 0.0f;
    for (int i = 0; i < 8; ++i) {
        for (int j = 0; j < 8; ++j) {
            const float x = i * 0.7f + 0.15f;
            const float y = j * 0.9f + 0.25f;
            total += std::fabs(a.noise(x, y) - b.noise(x, y));
        }
    }
    return total;
}

float seedDifference(const SimplexNoise& a, const SimplexNoise& b)
{
    float total = 0.0f;
    for (int i = 0; i < 8; ++i) {
        for (int j = 0; j < 8; ++j) {
            const float x = i * 0.7f + 0.15f;
            const float y = j * 0.9f + 0.25f;
            total += std::fabs(a.noise(x, y) - b.noise(x, y));
        }
    }
    return total;
}

} // namespace

NOVA_TEST_MAIN("nova::Game noise")

    // ---- PerlinNoise: deterministic + seed ----
    {
        const PerlinNoise a(42);
        const PerlinNoise b(42);
        const PerlinNoise other(43);

        NOVA_CHECK_NEAR(a.noise(1.5f, 2.5f), b.noise(1.5f, 2.5f), 1e-9f);
        NOVA_CHECK_NEAR(a.noise(1.5f, 2.5f, 3.5f), b.noise(1.5f, 2.5f, 3.5f), 1e-9f);
        NOVA_CHECK_TRUE(seedDifference(a, other) > 1e-3f);

        // lattice points par Perlin noise 0 deta hai
        NOVA_CHECK_NEAR(a.noise(0.0f, 0.0f), 0.0f, 1e-6f);
        NOVA_CHECK_NEAR(a.noise(1.0f, 2.0f), 0.0f, 1e-6f);
        NOVA_CHECK_NEAR(a.noise(-3.0f, 7.0f, 2.0f), 0.0f, 1e-6f);
        NOVA_CHECK_NEAR(a.noise(0.0f, 0.0f, 0.0f), 0.0f, 1e-6f);

        // range + continuity (2D + 3D)
        bool inRange = true;
        bool continuous = true;
        bool varies = false;
        for (int i = 0; i < 32; ++i) {
            for (int j = 0; j < 32; ++j) {
                const float x = i * 0.37f + 0.13f;
                const float y = j * 0.41f + 0.29f;
                const float value = a.noise(x, y);
                if (value < -1.0f || value > 1.0f) { inRange = false; }
                if (std::fabs(a.noise(x + 0.001f, y) - value) > 0.05f) { continuous = false; }
                if (std::fabs(value) > 0.05f) { varies = true; }

                const float value3 = a.noise(x, y, 0.7f);
                if (value3 < -1.0f || value3 > 1.0f) { inRange = false; }
            }
        }
        NOVA_CHECK_TRUE(inRange);
        NOVA_CHECK_TRUE(continuous);
        NOVA_CHECK_TRUE(varies);
    }

    // ---- PerlinNoise: fbm + turbulence ----
    {
        const PerlinNoise noise(7);
        NOVA_CHECK_NEAR(noise.fbm(1.3f, 2.7f, 0), 0.0f, 1e-9f);

        bool fbmInRange = true;
        bool fbmVaries = false;
        bool turbulenceInRange = true;
        for (int i = 0; i < 20; ++i) {
            const float x = i * 0.53f + 0.11f;
            const float y = i * 0.71f + 0.19f;
            const float value = noise.fbm(x, y, 4);
            if (value < -1.0f || value > 1.0f) { fbmInRange = false; }
            if (std::fabs(value) > 0.02f) { fbmVaries = true; }

            const float value3 = noise.fbm(x, y, 0.3f, 4);
            if (value3 < -1.0f || value3 > 1.0f) { fbmInRange = false; }

            const float turbulence = noise.turbulence(x, y, 4);
            if (turbulence < 0.0f || turbulence > 1.0f) { turbulenceInRange = false; }
        }
        NOVA_CHECK_TRUE(fbmInRange);
        NOVA_CHECK_TRUE(fbmVaries);
        NOVA_CHECK_TRUE(turbulenceInRange);
    }

    // ---- SimplexNoise ----
    {
        const SimplexNoise a(42);
        const SimplexNoise b(42);
        const SimplexNoise other(43);

        NOVA_CHECK_NEAR(a.noise(1.5f, 2.5f), b.noise(1.5f, 2.5f), 1e-9f);
        NOVA_CHECK_NEAR(a.noise(1.5f, 2.5f, 3.5f), b.noise(1.5f, 2.5f, 3.5f), 1e-9f);
        NOVA_CHECK_TRUE(seedDifference(a, other) > 1e-3f);

        bool inRange = true;
        bool continuous = true;
        bool varies = false;
        for (int i = 0; i < 32; ++i) {
            for (int j = 0; j < 32; ++j) {
                const float x = i * 0.37f + 0.13f;
                const float y = j * 0.41f + 0.29f;
                const float value = a.noise(x, y);
                if (value < -1.0f || value > 1.0f) { inRange = false; }
                if (std::fabs(a.noise(x + 0.001f, y) - value) > 0.05f) { continuous = false; }
                if (std::fabs(value) > 0.05f) { varies = true; }

                const float value3 = a.noise(x, y, 0.7f);
                if (value3 < -1.0f || value3 > 1.0f) { inRange = false; }
            }
        }
        NOVA_CHECK_TRUE(inRange);
        NOVA_CHECK_TRUE(continuous);
        NOVA_CHECK_TRUE(varies);

        bool fbmInRange = true;
        for (int i = 0; i < 20; ++i) {
            const float x = i * 0.53f + 0.11f;
            const float y = i * 0.71f + 0.19f;
            const float value = a.fbm(x, y, 4);
            if (value < -1.0f || value > 1.0f) { fbmInRange = false; }
            const float value3 = a.fbm(x, y, 0.3f, 4);
            if (value3 < -1.0f || value3 > 1.0f) { fbmInRange = false; }
        }
        NOVA_CHECK_TRUE(fbmInRange);
        NOVA_CHECK_NEAR(a.fbm(1.0f, 2.0f, 0), 0.0f, 1e-9f);
    }

NOVA_TEST_END()
