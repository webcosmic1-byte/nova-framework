// ============================================================
//  nova::Random self-check
// ============================================================

#include <nova/Random.hpp>
#include <nova/Test.hpp>

#include <set>
#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::Random")

    // ---- seed wala rng deterministic hota hai ----
    {
        Random a(12345);
        Random b(12345);
        NOVA_CHECK_EQ(a.next(), b.next());
        NOVA_CHECK_EQ(a.nextInt(1, 100), b.nextInt(1, 100));
        NOVA_CHECK_EQ(a.nextDouble(), b.nextDouble());
    }

    // ---- do alag seed -> alag output ----
    {
        Random a(1);
        Random b(2);
        NOVA_CHECK(a.next() != b.next());
    }

    // ---- nextInt range (dono taraf included) ----
    {
        Random rng(777);
        bool sawLow = false;
        bool sawHigh = false;
        bool inRange = true;
        for (int i = 0; i < 2000; ++i) {
            const std::int64_t v = rng.nextInt(1, 6);
            if (v < 1 || v > 6) inRange = false;
            if (v == 1) sawLow = true;
            if (v == 6) sawHigh = true;
        }
        NOVA_CHECK(inRange);
        NOVA_CHECK(sawLow);
        NOVA_CHECK(sawHigh);
    }

    // ---- nextInt(5, 5) always 5 ----
    {
        Random rng(3);
        NOVA_CHECK_EQ(rng.nextInt(5, 5), 5);
    }

    // ---- nextIntBelow ----
    {
        Random rng(99);
        bool ok = true;
        for (int i = 0; i < 500; ++i) {
            const std::int64_t v = rng.nextIntBelow(10);
            if (v < 0 || v >= 10) ok = false;
        }
        NOVA_CHECK(ok);
        NOVA_CHECK_THROWS(rng.nextIntBelow(0));
        NOVA_CHECK_THROWS(rng.nextInt(10, 1));
    }

    // ---- nextDouble [0, 1) ----
    {
        Random rng(5);
        bool ok = true;
        double sum = 0.0;
        for (int i = 0; i < 1000; ++i) {
            const double v = rng.nextDouble();
            if (v < 0.0 || v >= 1.0) ok = false;
            sum += v;
        }
        NOVA_CHECK(ok);
        NOVA_CHECK(sum / 1000.0 > 0.4 && sum / 1000.0 < 0.6);   // average ~0.5
    }

    // ---- uniform ----
    {
        Random rng(11);
        bool ok = true;
        for (int i = 0; i < 200; ++i) {
            const double v = rng.uniform(10.0, 20.0);
            if (v < 10.0 || v >= 20.0) ok = false;
        }
        NOVA_CHECK(ok);
    }

    // ---- nextBool / chance ----
    {
        Random rng(21);
        int trues = 0;
        for (int i = 0; i < 1000; ++i) {
            if (rng.nextBool()) ++trues;
        }
        NOVA_CHECK(trues > 400 && trues < 600);
        NOVA_CHECK_FALSE(rng.chance(0.0));
        NOVA_CHECK_TRUE(rng.chance(1.0));
    }

    // ---- bytes / hex / token ----
    {
        Random rng(31);
        const auto bytes = rng.bytes(16);
        NOVA_CHECK_EQ(bytes.size(), 16u);
        NOVA_CHECK_EQ(rng.hex(16).size(), 32u);
        NOVA_CHECK_EQ(rng.digits(6).size(), 6u);
        NOVA_CHECK_EQ(rng.token(10).size(), 10u);

        const std::string digits = rng.digits(20);
        bool allDigits = true;
        for (char c : digits) {
            if (c < '0' || c > '9') allDigits = false;
        }
        NOVA_CHECK(allDigits);
        NOVA_CHECK_THROWS(rng.token(5, ""));
    }

    // ---- choice / shuffle / sample ----
    {
        Random rng(41);
        const std::vector<std::string> names = {"a", "b", "c", "d", "e"};
        bool ok = true;
        for (int i = 0; i < 100; ++i) {
            const std::string picked = rng.choice(names);
            if (picked != "a" && picked != "b" && picked != "c" && picked != "d" && picked != "e") ok = false;
        }
        NOVA_CHECK(ok);

        std::vector<std::string> empty;
        NOVA_CHECK_THROWS(rng.choice(empty));

        std::vector<int> deck = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
        rng.shuffle(deck);
        std::set<int> unique(deck.begin(), deck.end());
        NOVA_CHECK_EQ(unique.size(), 10u);       // shuffle me kuch na khoye na badle
        NOVA_CHECK_EQ(deck.size(), 10u);

        const auto picked = rng.sample(names, 3);
        NOVA_CHECK_EQ(picked.size(), 3u);
        std::set<std::string> uniqPicked(picked.begin(), picked.end());
        NOVA_CHECK_EQ(uniqPicked.size(), 3u);    // 3 alag items
        NOVA_CHECK_THROWS(rng.sample(names, 99));
    }

    // ---- uuid v4 ----
    {
        Random rng(51);
        const Uuid id = rng.uuid();
        NOVA_CHECK(id.isV4());
        NOVA_CHECK(Uuid::isValid(id.toString()));
        NOVA_CHECK(rng.uuid().toString() != id.toString());
    }

    // ---- secureBytes: OS CSPRNG, har baar alag ----
    {
        const auto a = Random::secureBytes(32);
        const auto b = Random::secureBytes(32);
        NOVA_CHECK_EQ(a.size(), 32u);
        NOVA_CHECK(a != b);
        NOVA_CHECK(Random::defaultAlphabet().size() == 62u);
    }

NOVA_TEST_END()
