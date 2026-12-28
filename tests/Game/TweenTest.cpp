// ============================================================
//  nova::Easing / Tween / Timer / Cooldown self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::Easing / Tween / Timer / Cooldown")

    // ---- Easing ----
    {
        NOVA_CHECK_NEAR(Easing::linear(0.5f), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(Easing::quadIn(0.5f), 0.25f, 1e-6f);
        NOVA_CHECK_NEAR(Easing::quadOut(0.5f), 0.75f, 1e-6f);
        NOVA_CHECK_NEAR(Easing::quadInOut(0.5f), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(Easing::cubicIn(0.5f), 0.125f, 1e-6f);
        NOVA_CHECK_NEAR(Easing::cubicOut(0.5f), 0.875f, 1e-6f);
        NOVA_CHECK_NEAR(Easing::sineInOut(0.5f), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(Easing::smoothstep(0.5f), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(Easing::smootherstep(0.5f), 0.5f, 1e-6f);

        // har easing: f(0) = 0 aur f(1) = 1
        bool endpointsOk = true;
        for (const std::string& name : Easing::names()) {
            const Easing::Function fn = Easing::byName(name);
            if (fn == nullptr) { endpointsOk = false; continue; }
            if (std::fabs(fn(0.0f)) > 1e-4f) { endpointsOk = false; }
            if (std::fabs(fn(1.0f) - 1.0f) > 1e-4f) { endpointsOk = false; }
        }
        NOVA_CHECK_TRUE(endpointsOk);

        NOVA_CHECK_TRUE(Easing::byName("cubicIn") == Easing::cubicIn);
        NOVA_CHECK_TRUE(Easing::byName("nope") == nullptr);
        NOVA_CHECK_TRUE(Easing::names().size() >= 20u);
    }

    // ---- Tween: linear + finish ----
    {
        Tween tween(0.0f, 10.0f, 1.0f);
        NOVA_CHECK_NEAR(tween.value(), 0.0f, 1e-6f);

        NOVA_CHECK_TRUE(tween.update(0.5f));
        NOVA_CHECK_NEAR(tween.progress(), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(tween.value(), 5.0f, 1e-6f);
        NOVA_CHECK_FALSE(tween.finished());

        NOVA_CHECK_FALSE(tween.update(0.5f));    // ab khatam
        NOVA_CHECK_TRUE(tween.finished());
        NOVA_CHECK_NEAR(tween.value(), 10.0f, 1e-6f);
        NOVA_CHECK_NEAR(tween.progress(), 1.0f, 1e-6f);

        NOVA_CHECK_FALSE(tween.update(1.0f));    // finished ke baad kuch nahi
        NOVA_CHECK_NEAR(tween.value(), 10.0f, 1e-6f);

        tween.restart();
        NOVA_CHECK_FALSE(tween.finished());
        NOVA_CHECK_NEAR(tween.value(), 0.0f, 1e-6f);
    }

    // ---- Tween: easing ----
    {
        Tween tween(0.0f, 1.0f, 1.0f, Easing::cubicIn);
        tween.update(0.5f);
        NOVA_CHECK_NEAR(tween.value(), 0.125f, 1e-6f);
        NOVA_CHECK_NEAR(tween.progress(), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(tween.easedProgress(), 0.125f, 1e-6f);

        tween.setEasing(Easing::cubicOut);
        NOVA_CHECK_NEAR(tween.value(), 0.875f, 1e-6f);
    }

    // ---- Tween: delay ----
    {
        Tween tween(0.0f, 10.0f, 1.0f);
        tween.setDelay(0.5f);

        NOVA_CHECK_TRUE(tween.update(0.25f));
        NOVA_CHECK_NEAR(tween.value(), 0.0f, 1e-6f);   // delay ke andar
        NOVA_CHECK_NEAR(tween.progress(), 0.0f, 1e-6f);

        NOVA_CHECK_TRUE(tween.update(0.5f));           // 0.75 total -> 0.25 active
        NOVA_CHECK_NEAR(tween.progress(), 0.25f, 1e-6f);
        NOVA_CHECK_NEAR(tween.value(), 2.5f, 1e-6f);

        NOVA_CHECK_TRUE(tween.update(0.25f));          // 0.5 active
        NOVA_CHECK_NEAR(tween.progress(), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(tween.value(), 5.0f, 1e-6f);

        NOVA_CHECK_FALSE(tween.update(0.5f));          // 1.0 active -> khatam
        NOVA_CHECK_NEAR(tween.value(), 10.0f, 1e-6f);
    }

    // ---- Tween: loop ----
    {
        Tween tween(0.0f, 1.0f, 1.0f);
        tween.setLoop(true);

        NOVA_CHECK_TRUE(tween.update(1.5f));
        NOVA_CHECK_NEAR(tween.progress(), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(tween.value(), 0.5f, 1e-6f);

        NOVA_CHECK_TRUE(tween.update(0.5f));           // 2.0 -> wapas 0
        NOVA_CHECK_NEAR(tween.progress(), 0.0f, 1e-6f);
        NOVA_CHECK_FALSE(tween.finished());
        NOVA_CHECK_TRUE(tween.isLooping());
    }

    // ---- Tween: pingPong ----
    {
        Tween tween(0.0f, 10.0f, 1.0f);
        tween.setPingPong(true);

        NOVA_CHECK_TRUE(tween.update(0.5f));
        NOVA_CHECK_NEAR(tween.value(), 5.0f, 1e-5f);

        NOVA_CHECK_TRUE(tween.update(1.0f));           // 1.5 -> wapas 0.5 par
        NOVA_CHECK_NEAR(tween.value(), 5.0f, 1e-5f);

        NOVA_CHECK_TRUE(tween.update(0.5f));           // 2.0 -> 0
        NOVA_CHECK_NEAR(tween.value(), 0.0f, 1e-5f);
    }

    // ---- Tween: finish / stop ----
    {
        Tween tween(0.0f, 10.0f, 10.0f);
        tween.finish();
        NOVA_CHECK_TRUE(tween.finished());
        NOVA_CHECK_NEAR(tween.value(), 10.0f, 1e-6f);

        Tween stopped(0.0f, 10.0f, 10.0f);
        stopped.update(1.0f);
        stopped.stop();
        NOVA_CHECK_TRUE(stopped.finished());
        NOVA_CHECK_FALSE(stopped.update(1.0f));
    }

    // ---- TweenVec3 ----
    {
        TweenVec3 move(Vec3::zero(), Vec3(10.0f, 20.0f, 30.0f), 2.0f);
        move.update(1.0f);
        const Vec3 mid = move.value();
        NOVA_CHECK_NEAR(mid.x, 5.0f, 1e-5f);
        NOVA_CHECK_NEAR(mid.y, 10.0f, 1e-5f);
        NOVA_CHECK_NEAR(mid.z, 15.0f, 1e-5f);

        move.finish();
        NOVA_CHECK_NEAR(move.value().z, 30.0f, 1e-5f);
    }

    // ---- Timer ----
    {
        CountdownTimer timer(1.0f);
        NOVA_CHECK_TRUE(timer.running());
        NOVA_CHECK_NEAR(timer.remaining(), 1.0f, 1e-6f);

        NOVA_CHECK_FALSE(timer.tick(0.5f));
        NOVA_CHECK_NEAR(timer.remaining(), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(timer.progress(), 0.5f, 1e-6f);

        NOVA_CHECK_TRUE(timer.tick(0.6f));
        NOVA_CHECK_TRUE(timer.finished());
        NOVA_CHECK_FALSE(timer.running());
        NOVA_CHECK_EQ(timer.fires(), 1);

        NOVA_CHECK_FALSE(timer.tick(1.0f));      // dobara fire nahi
        NOVA_CHECK_EQ(timer.fires(), 1);

        timer.reset();
        NOVA_CHECK_TRUE(timer.running());
        NOVA_CHECK_NEAR(timer.remaining(), 1.0f, 1e-6f);
    }

    // ---- Timer: repeat ----
    {
        CountdownTimer timer(0.5f, true);
        NOVA_CHECK_TRUE(timer.repeating());

        NOVA_CHECK_TRUE(timer.tick(0.6f));       // pehla fire
        NOVA_CHECK_EQ(timer.fires(), 1);
        NOVA_CHECK_TRUE(timer.running());

        NOVA_CHECK_FALSE(timer.tick(0.4f));
        NOVA_CHECK_TRUE(timer.tick(0.1f));       // dusra fire
        NOVA_CHECK_EQ(timer.fires(), 2);

        timer.stop();
        NOVA_CHECK_FALSE(timer.tick(1.0f));
    }

    // ---- Cooldown ----
    {
        Cooldown attack(1.0f);
        NOVA_CHECK_TRUE(attack.ready());
        NOVA_CHECK_NEAR(attack.progress(), 1.0f, 1e-6f);

        attack.trigger();
        NOVA_CHECK_FALSE(attack.ready());
        NOVA_CHECK_NEAR(attack.remaining(), 1.0f, 1e-6f);

        NOVA_CHECK_FALSE(attack.tick(0.5f));
        NOVA_CHECK_NEAR(attack.remaining(), 0.5f, 1e-6f);
        NOVA_CHECK_NEAR(attack.progress(), 0.5f, 1e-6f);

        NOVA_CHECK_TRUE(attack.tick(0.6f));      // is tick me ready hua
        NOVA_CHECK_TRUE(attack.ready());
        NOVA_CHECK_FALSE(attack.tick(0.1f));     // ab kuch nahi

        attack.trigger();
        attack.reset();
        NOVA_CHECK_TRUE(attack.ready());
    }

NOVA_TEST_END()
