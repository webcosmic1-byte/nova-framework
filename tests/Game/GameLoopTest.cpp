// ============================================================
//  nova::GameLoop self-check — fixed timestep, alpha, clamping
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::GameLoop")

    // ---- fixed timestep ----
    {
        GameLoop loop(0.5f);
        loop.setMaxFrameTime(2.0f);
        NOVA_CHECK_NEAR(loop.fixedStep(), 0.5f, 1e-6f);

        std::vector<float> deltas;
        loop.setUpdate([&](float dt) { deltas.push_back(dt); });

        const int updates = loop.tick(1.0f);
        NOVA_CHECK_EQ(updates, 2);
        NOVA_CHECK_EQ(deltas.size(), 2u);
        NOVA_CHECK_NEAR(deltas[0], 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(deltas[1], 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(loop.elapsed(), 1.0f, 1e-6f);
        NOVA_CHECK_EQ(loop.updates(), 2u);
        NOVA_CHECK_EQ(loop.frames(), 1u);
    }

    // ---- alpha + accumulator ----
    {
        GameLoop loop(0.5f);
        loop.setMaxFrameTime(2.0f);
        loop.tick(0.25f);                       // 0 update, aadha accumulator
        NOVA_CHECK_EQ(loop.updates(), 0u);
        NOVA_CHECK_NEAR(loop.alpha(), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(loop.frameTime(), 0.25f, 1e-6f);

        loop.tick(0.3f);                        // 0.55 -> 1 update, 0.05 bacha
        NOVA_CHECK_EQ(loop.updates(), 1u);
        NOVA_CHECK_NEAR(loop.alpha(), 0.1f, 1e-5f);
    }

    // ---- render callback ko alpha milta hai ----
    {
        GameLoop loop(0.5f);
        float seenAlpha = -1.0f;
        int renders = 0;
        loop.setRender([&](float alpha) {
            seenAlpha = alpha;
            ++renders;
        });

        loop.tick(0.25f);
        NOVA_CHECK_EQ(renders, 1);
        NOVA_CHECK_NEAR(seenAlpha, 0.5f, 1e-6f);

        loop.tick(0.25f);
        NOVA_CHECK_EQ(renders, 2);
        NOVA_CHECK_NEAR(seenAlpha, 0.0f, 1e-6f);   // 0.5 exactly -> update ho gaya, accumulator 0
    }

    // ---- bada pause: maxFrameTime tak clamp ----
    {
        GameLoop loop(0.1f);
        NOVA_CHECK_NEAR(loop.maxFrameTime(), 0.25f, 1e-6f);   // default
        loop.setMaxFrameTime(0.25f);
        NOVA_CHECK_NEAR(loop.maxFrameTime(), 0.25f, 1e-6f);

        const int updates = loop.tick(100.0f);   // 0.25 tak clamp
        NOVA_CHECK_EQ(updates, 2);               // 0.2 = 2 updates, 0.05 bacha
        NOVA_CHECK_NEAR(loop.frameTime(), 0.25f, 1e-6f);
        NOVA_CHECK_NEAR(loop.alpha(), 0.5f, 1e-5f);
    }

    // ---- maxUpdatesPerFrame ----
    {
        GameLoop loop(0.1f);
        loop.setMaxFrameTime(1.0f);
        loop.setMaxUpdatesPerFrame(3);

        const int updates = loop.tick(1.0f);     // 10 chahiye the, sirf 3 chale
        NOVA_CHECK_EQ(updates, 3);
        NOVA_CHECK_EQ(loop.updates(), 3u);
        NOVA_CHECK_NEAR(loop.alpha(), 0.0f, 1e-6f);   // bacha hua time chhod diya
    }

    // ---- negative delta ----
    {
        GameLoop loop(0.5f);
        NOVA_CHECK_EQ(loop.tick(-1.0f), 0);
        NOVA_CHECK_NEAR(loop.elapsed(), 0.0f, 1e-6f);
    }

    // ---- fps ----
    {
        GameLoop loop(0.5f);
        loop.tick(0.01f);                        // 100 fps
        NOVA_CHECK_NEAR(loop.fps(), 100.0f, 1e-3f);
    }

    // ---- run(clock) — apni clock ----
    {
        GameLoop loop(0.1f);
        int updates = 0;
        loop.setUpdate([&](float) { ++updates; });

        double now = 0.0;
        auto clock = [&now]() {
            now += 0.1;                          // har call par 0.1 second
            return now;
        };

        loop.run(clock, 5);                      // 5 frames
        NOVA_CHECK_EQ(loop.frames(), 5u);
        NOVA_CHECK_EQ(updates, 5);
        NOVA_CHECK_NEAR(loop.elapsed(), 0.5f, 1e-4f);
    }

    // ---- stop() update ke andar se ----
    {
        GameLoop loop(0.1f);
        loop.setUpdate([&](float) {
            if (loop.frames() >= 3) { loop.stop(); }
        });

        double now = 0.0;
        loop.run([&now]() { now += 0.1; return now; }, 100);

        NOVA_CHECK_FALSE(loop.running());
        NOVA_CHECK_TRUE(loop.frames() <= 5u);
    }

    // ---- reset ----
    {
        GameLoop loop(0.1f);
        loop.tick(0.2f);
        loop.reset();
        NOVA_CHECK_EQ(loop.frames(), 0u);
        NOVA_CHECK_EQ(loop.updates(), 0u);
        NOVA_CHECK_NEAR(loop.elapsed(), 0.0f, 1e-6f);
        NOVA_CHECK_TRUE(loop.running());
    }

NOVA_TEST_END()
