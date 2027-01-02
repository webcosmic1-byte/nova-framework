// ============================================================
//  nova::TickScheduler self-check
//  Sab kuch deterministic hai — koi wall-clock wait nahi, har tick me
//  dt haath se diya jaata hai.
// ============================================================

#include <nova/Test.hpp>
#include <nova/TickScheduler.hpp>
#include <nova/Game/GameLoop.hpp>
#include <nova/Config/Features.hpp>

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::TickScheduler")

    // ---- every(0.5) + tick(0.2) x N: sahi tick par hi chalta hai ----
    {
        TickScheduler scheduler;
        int runs = 0;

        const int id = scheduler.every(0.5, [&] { ++runs; }, "half");
        NOVA_CHECK_GE(id, 1);
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(1));

        scheduler.tick(0.2);                       // 0.2 -> abhi nahi
        NOVA_CHECK_EQ(runs, 0);
        scheduler.tick(0.2);                       // 0.4 -> abhi nahi
        NOVA_CHECK_EQ(runs, 0);
        scheduler.tick(0.2);                       // 0.6 -> pehla run
        NOVA_CHECK_EQ(runs, 1);

        scheduler.tick(0.2);                       // 0.8 -> nahi
        NOVA_CHECK_EQ(runs, 1);
        scheduler.tick(0.2);                       // 1.0 -> doosra run
        NOVA_CHECK_EQ(runs, 2);

        for (int i = 0; i < 10; ++i) { scheduler.tick(0.2); }   // 3.0 tak
        NOVA_CHECK_EQ(runs, 6);                    // 0.5, 1.0, 1.5, 2.0, 2.5, 3.0

        NOVA_CHECK_NEAR(scheduler.elapsed(), 3.0, 1e-9);
        NOVA_CHECK_EQ(scheduler.tickCount(), 15);
        NOVA_CHECK_NEAR(scheduler.dt(), 0.2, 1e-9);
        NOVA_CHECK_TRUE(scheduler.has(id));
    }

    // ---- one-shot: after() ek baar chalta hai, phir hat jaata hai ----
    {
        TickScheduler scheduler;
        int runs = 0;

        scheduler.after(0.3, [&] { ++runs; }, "once");
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(1));

        scheduler.tick(0.1);
        scheduler.tick(0.1);
        NOVA_CHECK_EQ(runs, 0);
        scheduler.tick(0.1);                       // 0.3 -> fire
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(0));

        scheduler.tick(0.1);
        scheduler.tick(1.0);
        NOVA_CHECK_EQ(runs, 1);                    // dobara nahi
    }

    // ---- after(0, ...) agle tick par chalta hai ----
    {
        TickScheduler scheduler;
        int runs = 0;

        scheduler.after(0.0, [&] { ++runs; }, "now");
        NOVA_CHECK_EQ(runs, 0);                    // register hote hi nahi
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(0));
    }

    // ---- everyFrame: har tick, dt bhi milta hai ----
    {
        TickScheduler scheduler;
        std::vector<double> deltas;

        scheduler.everyFrame([&](double dt) { deltas.push_back(dt); }, "frame");
        scheduler.tick(0.1);
        scheduler.tick(0.05);
        scheduler.tick(0.02);

        NOVA_CHECK_EQ(deltas.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_NEAR(deltas[0], 0.1, 1e-9);
        NOVA_CHECK_NEAR(deltas[1], 0.05, 1e-9);
        NOVA_CHECK_NEAR(deltas[2], 0.02, 1e-9);
    }

    // ---- priority: zyada pehle, barabar par id chhota pehle ----
    {
        TickScheduler scheduler;
        std::vector<int> order;

        const int low = scheduler.everyFrame([&] (double) { order.push_back(1); }, "low", 1);
        const int high = scheduler.everyFrame([&](double) { order.push_back(2); }, "high", 5);
        const int mid = scheduler.everyFrame([&](double) { order.push_back(3); }, "mid", 3);
        const int mid2 = scheduler.everyFrame([&](double) { order.push_back(4); }, "mid2", 3);
        NOVA_CHECK_GT(high, low);
        NOVA_CHECK_GT(mid2, mid);

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(order.size(), static_cast<std::size_t>(4));
        NOVA_CHECK_EQ(order[0], 2);                // priority 5
        NOVA_CHECK_EQ(order[1], 3);                // priority 3, chhota id
        NOVA_CHECK_EQ(order[2], 4);                // priority 3, bada id
        NOVA_CHECK_EQ(order[3], 1);                // priority 1

        // tasks() bhi isi order me aata hai
        const std::vector<TickTaskInfo> list = scheduler.tasks();
        NOVA_CHECK_EQ(list.size(), static_cast<std::size_t>(4));
        NOVA_CHECK_EQ(list[0].id, high);
        NOVA_CHECK_EQ(list[3].id, low);
        NOVA_CHECK_STR_EQ(list[0].name, "high");
        NOVA_CHECK_EQ(list[0].priority, 5);
        NOVA_CHECK_EQ(list[0].runs, static_cast<long long>(1));
    }

    // ---- pause / resume / isPaused ----
    {
        TickScheduler scheduler;
        int runs = 0;

        const int id = scheduler.every(0.5, [&] { ++runs; }, "pausable");
        scheduler.tick(0.2);
        scheduler.tick(0.2);
        scheduler.tick(0.2);                       // 0.6 -> run 1
        NOVA_CHECK_EQ(runs, 1);

        NOVA_CHECK_TRUE(scheduler.pause(id));
        NOVA_CHECK_TRUE(scheduler.isPaused(id));
        scheduler.tick(0.2);                       // 0.8 -> paused, nahi chalega
        scheduler.tick(0.2);                       // 1.0 -> nextRun 1.0 tha, phir bhi nahi
        NOVA_CHECK_EQ(runs, 1);

        NOVA_CHECK_TRUE(scheduler.resume(id));
        NOVA_CHECK_FALSE(scheduler.isPaused(id));
        scheduler.tick(0.2);                       // 1.2 -> ab chalega (nextRun 1.0 <= 1.2)
        NOVA_CHECK_EQ(runs, 2);

        scheduler.tick(0.2);                       // 1.4 -> nextRun 1.5 abhi nahi
        NOVA_CHECK_EQ(runs, 2);
        scheduler.tick(0.2);                       // 1.6 -> chalega
        NOVA_CHECK_EQ(runs, 3);

        NOVA_CHECK_FALSE(scheduler.pause(9999));
        NOVA_CHECK_FALSE(scheduler.resume(9999));
        NOVA_CHECK_FALSE(scheduler.isPaused(9999));
    }

    // ---- apne hi callback ke andar remove() ----
    {
        TickScheduler scheduler;
        int runs = 0;
        int selfId = 0;

        selfId = scheduler.everyFrame([&](double) {
            ++runs;
            NOVA_CHECK_TRUE(scheduler.remove(selfId));    // khud ko hatao
        }, "self-remove");

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(scheduler.has(selfId));

        scheduler.tick(0.016);
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 1);                    // hat gaya, dobara nahi
    }

    // ---- callback ke andar clear() bhi safe hai ----
    {
        TickScheduler scheduler;
        int runs = 0;
        int cleared = 0;

        scheduler.everyFrame([&](double) {
            ++runs;
            ++cleared;
            scheduler.clear();
        }, "clearer", 10);
        scheduler.everyFrame([&](double) { ++runs; }, "victim", 1);

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 1);                    // clearer chala, victim clear me ud gaya
        NOVA_CHECK_EQ(cleared, 1);
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(0));

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 1);
    }

    // ---- callback ke andar naya task: agle tick se ----
    {
        TickScheduler scheduler;
        int spawned = 0;

        scheduler.after(0.0, [&] {
            scheduler.everyFrame([&](double) { ++spawned; }, "child");
        }, "spawner");

        scheduler.tick(0.016);                     // spawner chala, child register hua
        NOVA_CHECK_EQ(spawned, 0);                 // par isi tick me nahi
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(1));

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(spawned, 1);
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(spawned, 2);
    }

    // ---- maxStepsPerTick ----
    {
        TickScheduler scheduler;
        scheduler.setMaxStepsPerTick(2);
        NOVA_CHECK_EQ(scheduler.maxStepsPerTick(), 2);

        int runs = 0;
        for (int i = 0; i < 5; ++i) {
            scheduler.everyFrame([&](double) { ++runs; }, "burst", i);
        }

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 2);                    // sirf 2 task-runs is tick me
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 4);
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 6);

        // 0 = unlimited
        scheduler.setMaxStepsPerTick(0);
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 11);
    }

    // ---- maxDelta clamp (spiral of death se bacho) ----
    {
        TickScheduler scheduler;
        NOVA_CHECK_NEAR(scheduler.maxDelta(), 0.25, 1e-9);   // default

        scheduler.setMaxDelta(0.1);
        int runs = 0;
        scheduler.everyFrame([&](double dt) { runs += static_cast<int>(dt * 1000.0 + 0.5); }, "clamp");

        scheduler.tick(5.0);                       // 5 second ka stall
        NOVA_CHECK_NEAR(scheduler.elapsed(), 0.1, 1e-9);      // 0.1 par clamp
        NOVA_CHECK_EQ(runs, 100);                  // dt bhi 0.1 hi mila

        scheduler.tick(0.05);
        NOVA_CHECK_NEAR(scheduler.elapsed(), 0.15, 1e-9);
    }

    // ---- timeScale: slow-mo / fast-forward ----
    {
        TickScheduler scheduler;
        scheduler.setTimeScale(2.0);
        NOVA_CHECK_NEAR(scheduler.timeScale(), 2.0, 1e-9);

        std::vector<double> deltas;
        scheduler.everyFrame([&](double dt) { deltas.push_back(dt); }, "scaled");

        scheduler.tick(0.1);
        NOVA_CHECK_NEAR(scheduler.elapsed(), 0.2, 1e-9);
        NOVA_CHECK_EQ(deltas.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_NEAR(deltas[0], 0.2, 1e-9);

        scheduler.setTimeScale(0.5);
        scheduler.tick(0.2);
        NOVA_CHECK_NEAR(scheduler.elapsed(), 0.3, 1e-9);
        NOVA_CHECK_NEAR(deltas[1], 0.1, 1e-9);

        // negative / NaN scale ignore
        scheduler.setTimeScale(-3.0);
        NOVA_CHECK_NEAR(scheduler.timeScale(), 0.5, 1e-9);
        scheduler.setTimeScale(std::numeric_limits<double>::quiet_NaN());
        NOVA_CHECK_NEAR(scheduler.timeScale(), 0.5, 1e-9);

        // 0 = time ruk jaata hai, par tick phir bhi hota hai
        scheduler.setTimeScale(0.0);
        scheduler.tick(0.2);
        NOVA_CHECK_NEAR(scheduler.elapsed(), 0.3, 1e-9);
        NOVA_CHECK_EQ(deltas.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_NEAR(deltas[2], 0.0, 1e-9);
    }

    // ---- missed runs: ek tick me sirf EK baar, chhoote hue ginne jaate hain ----
    {
        TickScheduler scheduler;
        scheduler.setMaxDelta(10.0);               // clamp raaste me na aaye

        int runs = 0;
        scheduler.every(0.5, [&] { ++runs; }, "slow");

        scheduler.tick(2.0);                       // 0.5, 1.0, 1.5, 2.0 -> 4 due
        NOVA_CHECK_EQ(runs, 1);                    // sirf ek baar
        NOVA_CHECK_EQ(scheduler.stats().missed, static_cast<long long>(3));

        scheduler.tick(0.25);                      // 2.25 -> nextRun 2.5 abhi nahi
        NOVA_CHECK_EQ(runs, 1);

        scheduler.tick(0.25);                      // 2.5 -> theek waqt par
        NOVA_CHECK_EQ(runs, 2);
        NOVA_CHECK_EQ(scheduler.stats().missed, static_cast<long long>(3));   // naya miss nahi

        scheduler.tick(1.6);                       // 4.1 -> 3.0, 3.5, 4.0 due
        NOVA_CHECK_EQ(runs, 3);
        NOVA_CHECK_EQ(scheduler.stats().missed, static_cast<long long>(5));   // 2 aur (3.5, 4.0)
        NOVA_CHECK_EQ(scheduler.stats().runs, static_cast<long long>(3));
    }

    // ---- callback throw kare to scheduler zinda rehta hai ----
    {
        TickScheduler scheduler;

        int bad = 0;
        int good = 0;
        scheduler.everyFrame([&](double) {
            ++bad;
            throw std::runtime_error("boom");
        }, "thrower", 10);
        scheduler.everyFrame([&](double) { ++good; }, "survivor", 1);

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(bad, 1);
        NOVA_CHECK_EQ(good, 1);                    // throw ke baad bhi chala
        NOVA_CHECK_EQ(scheduler.stats().failed, static_cast<long long>(1));
        NOVA_CHECK_STR_EQ(scheduler.lastError(), "boom");

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(bad, 2);
        NOVA_CHECK_EQ(good, 2);
        NOVA_CHECK_EQ(scheduler.stats().failed, static_cast<long long>(2));
        NOVA_CHECK_GE(scheduler.stats().busyMs, 0.0);
    }

    // ---- galat dt: negative / NaN / Inf / 0 -> poora tick ignore ----
    {
        TickScheduler scheduler;
        int runs = 0;
        scheduler.everyFrame([&](double) { ++runs; }, "any");

        scheduler.tick(-1.0);
        scheduler.tick(std::numeric_limits<double>::quiet_NaN());
        scheduler.tick(std::numeric_limits<double>::infinity());
        scheduler.tick(0.0);

        NOVA_CHECK_EQ(runs, 0);
        NOVA_CHECK_EQ(scheduler.tickCount(), static_cast<long long>(0));
        NOVA_CHECK_NEAR(scheduler.elapsed(), 0.0, 1e-9);

        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 1);
        NOVA_CHECK_EQ(scheduler.tickCount(), static_cast<long long>(1));
    }

    // ---- scheduler ko pause karo: kuch nahi hota ----
    {
        TickScheduler scheduler;
        int runs = 0;
        scheduler.everyFrame([&](double) { ++runs; }, "p");

        scheduler.setPaused(true);
        NOVA_CHECK_TRUE(scheduler.paused());
        scheduler.tick(0.016);
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 0);
        NOVA_CHECK_EQ(scheduler.tickCount(), static_cast<long long>(0));
        NOVA_CHECK_NEAR(scheduler.elapsed(), 0.0, 1e-9);

        scheduler.setPaused(false);
        NOVA_CHECK_FALSE(scheduler.paused());
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(runs, 1);
    }

    // ---- advance(): bade time ko fixed steps me todta hai ----
    {
        TickScheduler one;
        one.setMaxDelta(1.0);
        int runsOne = 0;
        one.every(0.25, [&] { ++runsOne; }, "one");
        one.advance(1.0, 0.0);                     // step 0 -> ek hi tick
        NOVA_CHECK_EQ(one.tickCount(), static_cast<long long>(1));
        NOVA_CHECK_EQ(runsOne, 1);                 // ek tick, ek hi run
        NOVA_CHECK_NEAR(one.elapsed(), 1.0, 1e-9);

        TickScheduler many;
        many.setMaxDelta(1.0);
        int runsMany = 0;
        many.every(0.25, [&] { ++runsMany; }, "many");
        many.advance(1.0, 0.125);                  // 8 steps
        NOVA_CHECK_EQ(many.tickCount(), static_cast<long long>(8));
        NOVA_CHECK_EQ(runsMany, 4);                // 0.25, 0.5, 0.75, 1.0
        NOVA_CHECK_NEAR(many.elapsed(), 1.0, 1e-9);

        // bacha hua hissa bhi ek chhote tick me chalta hai
        TickScheduler odd;
        odd.setMaxDelta(1.0);
        odd.advance(1.0, 0.3);                     // 0.3 + 0.3 + 0.3 + 0.1
        NOVA_CHECK_EQ(odd.tickCount(), static_cast<long long>(4));
        NOVA_CHECK_NEAR(odd.elapsed(), 1.0, 1e-9);

        // galat input -> kuch nahi
        odd.advance(-1.0, 0.1);
        odd.advance(std::numeric_limits<double>::quiet_NaN(), 0.1);
        NOVA_CHECK_EQ(odd.tickCount(), static_cast<long long>(4));
    }

    // ---- add(): poora control (delay + repeating + paused + priority) ----
    {
        TickScheduler scheduler;
        scheduler.setMaxDelta(10.0);               // clamp raaste me na aaye
        int runs = 0;

        TickTask task;
        task.name = "custom";
        task.interval = 1.0;
        task.delay = 0.5;
        task.repeating = true;
        task.priority = 7;
        task.paused = false;
        task.fn = [&](double) { ++runs; };
        const int id = scheduler.add(task);
        NOVA_CHECK_GE(id, 1);

        scheduler.tick(0.2);
        scheduler.tick(0.2);
        NOVA_CHECK_EQ(runs, 0);                    // 0.4 < 0.5 delay
        scheduler.tick(0.2);                       // 0.6 -> pehla run
        NOVA_CHECK_EQ(runs, 1);
        scheduler.tick(0.8);                       // 1.4 -> nextRun 1.5 abhi nahi
        NOVA_CHECK_EQ(runs, 1);
        scheduler.tick(0.2);                       // 1.6 -> doosra run
        NOVA_CHECK_EQ(runs, 2);

        // paused ke saath add
        TickTask sleepy;
        sleepy.name = "sleepy";
        sleepy.interval = 0.1;
        sleepy.delay = 0.0;
        sleepy.paused = true;
        sleepy.fn = [&](double) { ++runs; };
        const int sleepyId = scheduler.add(sleepy);
        NOVA_CHECK_TRUE(scheduler.isPaused(sleepyId));
        scheduler.tick(0.2);
        NOVA_CHECK_EQ(runs, 2);                    // paused hai, nahi chala

        NOVA_CHECK_TRUE(scheduler.remove(sleepyId));
        NOVA_CHECK_FALSE(scheduler.remove(sleepyId));
        NOVA_CHECK_FALSE(scheduler.has(sleepyId));
        NOVA_CHECK_TRUE(scheduler.has(id));

        // interval <= 0 / NaN -> har tick (everyFrame jaisa)
        int ticky = 0;
        scheduler.every(0.0, [&] { ++ticky; }, "zero");
        scheduler.tick(0.016);
        scheduler.tick(0.016);
        NOVA_CHECK_EQ(ticky, 2);

        // null fn -> crash nahi, bas kuch nahi hota
        const int emptyId = scheduler.add(TickTask{});
        NOVA_CHECK_GE(emptyId, 1);
        NOVA_CHECK_NO_THROW(scheduler.tick(0.016));
        NOVA_CHECK_TRUE(scheduler.has(emptyId));
    }

    // ---- stats() / resetStats() / describe() ----
    {
        TickScheduler scheduler;
        int runs = 0;
        scheduler.every(0.5, [&] { ++runs; }, "spawn");
        scheduler.everyFrame([&](double) { ++runs; }, "frame");

        scheduler.tick(0.2);
        scheduler.tick(0.2);
        scheduler.tick(0.2);                       // spawn ek baar + frame teen baar

        const TickScheduler::Stats s = scheduler.stats();
        NOVA_CHECK_EQ(s.ticks, static_cast<long long>(3));
        NOVA_CHECK_EQ(s.runs, static_cast<long long>(4));
        NOVA_CHECK_EQ(s.missed, static_cast<long long>(0));
        NOVA_CHECK_EQ(s.failed, static_cast<long long>(0));
        NOVA_CHECK_GE(s.busyMs, 0.0);

        const std::string text = scheduler.describe();
        NOVA_CHECK(text.find("2 task(s)") != std::string::npos);
        NOVA_CHECK(text.find("spawn") != std::string::npos);
        NOVA_CHECK(text.find("frame") != std::string::npos);
        NOVA_CHECK(text.find("repeating") != std::string::npos);

        scheduler.resetStats();
        NOVA_CHECK_EQ(scheduler.stats().runs, static_cast<long long>(0));
        NOVA_CHECK_EQ(scheduler.stats().ticks, static_cast<long long>(0));
        NOVA_CHECK_EQ(scheduler.tickCount(), static_cast<long long>(0));
        NOVA_CHECK_NEAR(scheduler.elapsed(), 0.6, 1e-9);   // elapsed nahi bhoolta
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(2));   // tasks bhi nahi
    }

    // ---- clear() + dobara register: id kabhi reuse nahi hota ----
    {
        TickScheduler scheduler;
        const int first = scheduler.everyFrame([](double) {}, "a");
        scheduler.clear();
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(scheduler.has(first));

        const int second = scheduler.everyFrame([](double) {}, "b");
        NOVA_CHECK_GT(second, first);
        NOVA_CHECK_EQ(scheduler.size(), static_cast<std::size_t>(1));
    }

    // ---- attach(GameLoop): GameLoop ke fixed-step update se hi tick hota hai ----
    {
        TickScheduler scheduler;
        scheduler.setMaxDelta(1.0);                // GameLoop ka fixed dt clamp na ho

        GameLoop loop(0.5f);                       // 2 Hz fixed update
        loop.setMaxFrameTime(2.0f);

        int runs = 0;
        scheduler.every(0.5, [&] { ++runs; }, "attached");
        scheduler.attach(loop);

        const int updates = loop.tick(1.0f);       // do fixed update -> do tick
        NOVA_CHECK_EQ(updates, 2);
        NOVA_CHECK_EQ(scheduler.tickCount(), static_cast<long long>(2));
        NOVA_CHECK_NEAR(scheduler.elapsed(), 1.0, 1e-6);
        NOVA_CHECK_EQ(runs, 2);                    // 0.5 aur 1.0 par

        loop.tick(0.5f);
        NOVA_CHECK_EQ(runs, 3);
        NOVA_CHECK_EQ(loop.updates(), static_cast<std::uint64_t>(3));
    }

    // ---- Features: halka header, expected naam, macro se match ----
    {
        const std::vector<std::string> enabled = nova::features();
        NOVA_CHECK(!enabled.empty());

        const auto contains = [&enabled](const std::string& name) {
            for (const std::string& item : enabled) {
                if (item == name) { return true; }
            }
            return false;
        };

        NOVA_CHECK_TRUE(contains("core"));         // core kabhi band nahi
        NOVA_CHECK_TRUE(nova::featureEnabled("core"));
        NOVA_CHECK_FALSE(nova::featureEnabled("kuch-bhi-nahi"));

        // har flag table me hai aur macro se match karta hai
        NOVA_CHECK_EQ(nova::featureEnabled("http3"), NOVA_FEATURE_HTTP3 != 0);
        NOVA_CHECK_EQ(nova::featureEnabled("tls"), NOVA_FEATURE_TLS != 0);
        NOVA_CHECK_EQ(nova::featureEnabled("ai"), NOVA_FEATURE_AI != 0);
        NOVA_CHECK_EQ(nova::featureEnabled("game"), NOVA_FEATURE_GAME != 0);
        NOVA_CHECK_EQ(nova::featureEnabled("database"), NOVA_FEATURE_DATABASE != 0);
        NOVA_CHECK_EQ(nova::featureEnabled("ffmpeg"), NOVA_FEATURE_FFMPEG != 0);

        NOVA_CHECK_EQ(contains("ai"), NOVA_FEATURE_AI != 0);
        NOVA_CHECK_EQ(nova::features().size() + nova::disabledFeatures().size(),
                      nova::featureCount());

        // table index se bhi milta hai
        NOVA_CHECK_STR_EQ(std::string(nova::featureAt(0).name), "core");
        NOVA_CHECK_TRUE(nova::featureAt(0).enabled);
        NOVA_CHECK_FALSE(nova::featureAt(nova::featureCount()).enabled);
    }

NOVA_TEST_END();
