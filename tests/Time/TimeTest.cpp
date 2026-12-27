// ============================================================
//  nova::Duration / Timer / Clock / Timezone self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Time.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Time")

    // ---- Duration ----
    {
        const Duration d = Duration::seconds(90);
        NOVA_CHECK_NEAR(d.toMinutes(), 1.5, 1e-9);
        NOVA_CHECK_EQ(d.asNanoseconds(), 90LL * 1000000000LL);
        NOVA_CHECK_STR_EQ(d.toString(), "1m 30s");

        NOVA_CHECK_STR_EQ(Duration::milliseconds(500).toString(), "500ms");
        NOVA_CHECK_STR_EQ(Duration::nanoseconds(42).toString(), "42ns");
        NOVA_CHECK_STR_EQ(Duration().toString(), "0s");

        const Duration sum = Duration::seconds(1) + Duration::milliseconds(500);
        NOVA_CHECK_EQ(sum.asNanoseconds(), 1500000000LL);
        NOVA_CHECK(sum > Duration::seconds(1));
        NOVA_CHECK(Duration::seconds(1) < Duration::seconds(2));

        const Duration half = Duration::seconds(3) * 0.5;
        NOVA_CHECK_EQ(half.asNanoseconds(), 1500000000LL);

        const Duration parsed = Duration::parse("1h 30m");
        NOVA_CHECK_EQ(parsed.asNanoseconds(), 5400LL * 1000000000LL);
        NOVA_CHECK_EQ(Duration::parse("500ms").asNanoseconds(), 500000000LL);
        NOVA_CHECK_THROWS(Duration::parse("10 zz"));
        NOVA_CHECK_THROWS(Duration::parse(""));
    }

    // ---- Timer ----
    {
        Timer timer;
        NOVA_CHECK_TRUE(timer.isRunning());
        NOVA_CHECK_GE(timer.elapsedMillis(), 0);
        timer.stop();
        NOVA_CHECK_FALSE(timer.isRunning());
        timer.reset();
        NOVA_CHECK_TRUE(timer.isRunning());
        NOVA_CHECK_GE(timer.lap(), 0.0);
    }

    // ---- Clock ----
    {
        Clock real;
        NOVA_CHECK_FALSE(real.isMock());
        NOVA_CHECK_GT(real.nowMillis(), 1700000000000LL);   // 2023 se aage
        NOVA_CHECK_GT(real.monotonicMillis(), 0);

        Clock mock(true);
        NOVA_CHECK_TRUE(mock.isMock());
        NOVA_CHECK_EQ(mock.nowMillis(), 0);
        mock.advance(1000);
        NOVA_CHECK_EQ(mock.nowMillis(), 1000);
        mock.set(5000);
        NOVA_CHECK_EQ(mock.nowMillis(), 5000);
        NOVA_CHECK_EQ(mock.nowSeconds(), 5);

        // real clock pe advance ka koi asar nahi
        const std::int64_t before = real.nowMillis();
        real.advance(1000);
        NOVA_CHECK(real.nowMillis() >= before);
    }

    // ---- Timezone ----
    {
        const Timezone utc = Timezone::utc();
        NOVA_CHECK_EQ(utc.offsetSeconds(0), 0);
        NOVA_CHECK_STR_EQ(utc.name(), "UTC");

        const Timezone ist = Timezone::fixed(330, "IST");
        NOVA_CHECK_EQ(ist.offsetSeconds(0), 330 * 60);
        NOVA_CHECK_EQ(ist.offsetMinutes(0), 330);
        NOVA_CHECK_STR_EQ(ist.name(), "IST");
        NOVA_CHECK_EQ(ist.toLocal(0), 330 * 60);
        NOVA_CHECK_EQ(ist.toUtc(330 * 60), 0);

        const Timezone neg = Timezone::fixed(-300, "EST");
        NOVA_CHECK_EQ(neg.offsetSeconds(0), -300 * 60);
    }

    // IANA tzdata (agar system par ho)
    {
        try {
            const Timezone ist = Timezone::iana("Asia/Kolkata");
            NOVA_CHECK_EQ(ist.offsetSeconds(1700000000), 19800);   // +5:30 (koi DST nahi)
            NOVA_CHECK_STR_EQ(ist.name(), "Asia/Kolkata");

            const Timezone ny = Timezone::iana("America/New_York");
            NOVA_CHECK_EQ(ny.offsetSeconds(1700000000), -18000);   // UTC-5 (Dec = winter)
        } catch (const std::exception&) {
            NOVA_CHECK(true);   // tzdata nahi hai — skip
        }
    }

NOVA_TEST_END()
