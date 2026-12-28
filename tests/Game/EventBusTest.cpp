// ============================================================
//  nova::EventBus self-check — typed game event bus
//
//  Plain structs par test hota hai: on/once/off/emit/queue, dispatch ke
//  waqt list badalna (add/remove), once ka nested emit, exception safety,
//  queued order, onAny hook.
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <stdexcept>
#include <string>
#include <typeindex>
#include <vector>

using namespace nova;

namespace {

struct Damage {
    int amount = 0;
};

struct Heal {
    int amount = 0;
};

struct PlayerDied {
    int score = 0;
};

struct Move {
    float x = 0.0f;
    float y = 0.0f;
};

struct Boom {
    bool big = false;
};

// helper: ek plain function listener (lambda ke saath bhi test hota hai)
struct Counter {
    int calls = 0;
    int lastAmount = 0;

    void operator()(const Damage& event)
    {
        ++calls;
        lastAmount = event.amount;
    }
};

} // namespace

NOVA_TEST_MAIN("eventbus")

    // ============================================================
    //  khaali bus — koi listener nahi
    // ============================================================
    {
        EventBus bus;
        NOVA_CHECK_EQ(bus.totalListeners(), 0);
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 0);
        NOVA_CHECK_FALSE(bus.hasListeners<Damage>());
        NOVA_CHECK_TRUE(bus.empty());
        NOVA_CHECK_EQ(bus.queuedCount(), 0);
        NOVA_CHECK_EQ(bus.emit(Damage{5}), 0);          // koi nahi -> 0
        NOVA_CHECK_EQ(bus.dispatchQueued(), 0);         // queue khaali -> 0
        NOVA_CHECK_EQ(EventBus::kInvalidListener, 0);
    }

    // ============================================================
    //  on + emit — payload theek pahunche
    // ============================================================
    {
        EventBus bus;
        int got = 0;
        const EventBus::ListenerId id = bus.on<Damage>([&got](const Damage& event) {
            got = event.amount;
        });

        NOVA_CHECK_NE(id, EventBus::kInvalidListener);
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 1);
        NOVA_CHECK_TRUE(bus.hasListeners<Damage>());
        NOVA_CHECK_FALSE(bus.hasListeners<Heal>());     // dusre type par kuch nahi
        NOVA_CHECK_EQ(bus.totalListeners(), 1);
        NOVA_CHECK_FALSE(bus.empty());

        NOVA_CHECK_EQ(bus.emit(Damage{42}), 1);         // ek listener chala
        NOVA_CHECK_EQ(got, 42);

        NOVA_CHECK_EQ(bus.emit(Damage{-7}), 1);
        NOVA_CHECK_EQ(got, -7);

        // dusre type ka emit is listener ko nahi chalata
        NOVA_CHECK_EQ(bus.emit(Heal{1}), 0);
        NOVA_CHECK_EQ(got, -7);
    }

    // ============================================================
    //  registration order me listeners chalte hain
    // ============================================================
    {
        EventBus bus;
        std::vector<int> order;
        bus.on<Damage>([&order](const Damage&) { order.push_back(1); });
        bus.on<Damage>([&order](const Damage&) { order.push_back(2); });
        bus.on<Damage>([&order](const Damage&) { order.push_back(3); });

        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 3);
        NOVA_CHECK_EQ(bus.emit(Damage{1}), 3);
        NOVA_CHECK_EQ(order.size(), 3);
        NOVA_CHECK_EQ(order[0], 1);
        NOVA_CHECK_EQ(order[1], 2);
        NOVA_CHECK_EQ(order[2], 3);
    }

    // ============================================================
    //  ek hi type par kai listeners, alag-alag types alag-alag
    // ============================================================
    {
        EventBus bus;
        int damageCalls = 0;
        int healCalls = 0;
        int diedCalls = 0;

        bus.on<Damage>([&damageCalls](const Damage&) { ++damageCalls; });
        bus.on<Damage>([&damageCalls](const Damage&) { ++damageCalls; });
        bus.on<Heal>([&healCalls](const Heal&) { ++healCalls; });
        bus.on<PlayerDied>([&diedCalls](const PlayerDied&) { ++diedCalls; });

        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 2);
        NOVA_CHECK_EQ(bus.listenerCount<Heal>(), 1);
        NOVA_CHECK_EQ(bus.listenerCount<PlayerDied>(), 1);
        NOVA_CHECK_EQ(bus.totalListeners(), 4);

        NOVA_CHECK_EQ(bus.emit(Damage{3}), 2);
        NOVA_CHECK_EQ(damageCalls, 2);
        NOVA_CHECK_EQ(healCalls, 0);

        NOVA_CHECK_EQ(bus.emit(Heal{3}), 1);
        NOVA_CHECK_EQ(healCalls, 1);
        NOVA_CHECK_EQ(damageCalls, 2);

        NOVA_CHECK_EQ(bus.emit(PlayerDied{100}), 1);
        NOVA_CHECK_EQ(diedCalls, 1);
    }

    // ============================================================
    //  once — sirf ek baar, phir list se hat jata hai
    // ============================================================
    {
        EventBus bus;
        int calls = 0;
        int lastScore = 0;
        const EventBus::ListenerId id = bus.once<PlayerDied>([&](const PlayerDied& event) {
            ++calls;
            lastScore = event.score;
        });
        NOVA_CHECK_NE(id, EventBus::kInvalidListener);
        NOVA_CHECK_EQ(bus.listenerCount<PlayerDied>(), 1);

        NOVA_CHECK_EQ(bus.emit(PlayerDied{10}), 1);
        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_EQ(lastScore, 10);
        NOVA_CHECK_EQ(bus.listenerCount<PlayerDied>(), 0);   // hat gaya
        NOVA_CHECK_FALSE(bus.hasListeners<PlayerDied>());

        NOVA_CHECK_EQ(bus.emit(PlayerDied{20}), 0);          // dobara nahi
        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_EQ(lastScore, 10);

        // already-hati id par off() -> false
        NOVA_CHECK_FALSE(bus.off(id));
    }

    // ============================================================
    //  once ke andar nested emit — once listener dobara nahi chalta
    // ============================================================
    {
        EventBus bus;
        int onceCalls = 0;
        int damageCalls = 0;
        bus.on<Damage>([&damageCalls](const Damage&) { ++damageCalls; });
        bus.once<Damage>([&](const Damage&) {
            ++onceCalls;
            bus.emit(Damage{99});     // nested emit
        });

        NOVA_CHECK_EQ(bus.emit(Damage{1}), 2);   // dono (once + normal) chale
        NOVA_CHECK_EQ(onceCalls, 1);             // nested emit me once nahi chala
        NOVA_CHECK_EQ(damageCalls, 2);           // normal listener nested me bhi chala
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 1);   // sirf normal bacha

        NOVA_CHECK_EQ(bus.emit(Damage{2}), 1);
        NOVA_CHECK_EQ(onceCalls, 1);
        NOVA_CHECK_EQ(damageCalls, 3);
    }

    // ============================================================
    //  off(id) — ek listener hatao
    // ============================================================
    {
        EventBus bus;
        int a = 0;
        int b = 0;
        const EventBus::ListenerId idA = bus.on<Damage>([&a](const Damage&) { ++a; });
        const EventBus::ListenerId idB = bus.on<Damage>([&b](const Damage&) { ++b; });
        NOVA_CHECK_NE(idA, idB);

        NOVA_CHECK_TRUE(bus.off(idA));
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 1);
        NOVA_CHECK_EQ(bus.emit(Damage{1}), 1);
        NOVA_CHECK_EQ(a, 0);
        NOVA_CHECK_EQ(b, 1);

        NOVA_CHECK_FALSE(bus.off(idA));          // dobara -> false
        NOVA_CHECK_FALSE(bus.off(999999));       // aisi id kabhi thi hi nahi
        NOVA_CHECK_FALSE(bus.off(EventBus::kInvalidListener));   // 0 -> false
        NOVA_CHECK_TRUE(bus.off(idB));
        NOVA_CHECK_EQ(bus.totalListeners(), 0);
        NOVA_CHECK_EQ(bus.emit(Damage{1}), 0);
    }

    // ============================================================
    //  off<Event>() — us type ke saare, dusre type ko chhue bina
    // ============================================================
    {
        EventBus bus;
        int damageCalls = 0;
        int healCalls = 0;
        bus.on<Damage>([&damageCalls](const Damage&) { ++damageCalls; });
        bus.on<Damage>([&damageCalls](const Damage&) { ++damageCalls; });
        bus.on<Damage>([&damageCalls](const Damage&) { ++damageCalls; });
        bus.on<Heal>([&healCalls](const Heal&) { ++healCalls; });

        NOVA_CHECK_EQ(bus.off<Damage>(), 3);
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 0);
        NOVA_CHECK_EQ(bus.listenerCount<Heal>(), 1);
        NOVA_CHECK_EQ(bus.off<Damage>(), 0);          // ab kuch nahi
        NOVA_CHECK_EQ(bus.off<Boom>(), 0);            // kabhi tha hi nahi

        NOVA_CHECK_EQ(bus.emit(Damage{1}), 0);
        NOVA_CHECK_EQ(damageCalls, 0);
        NOVA_CHECK_EQ(bus.emit(Heal{1}), 1);
        NOVA_CHECK_EQ(healCalls, 1);
    }

    // ============================================================
    //  listener ids — 0 nahi, badhte hue, unique
    // ============================================================
    {
        EventBus bus;
        const EventBus::ListenerId first = bus.on<Damage>([](const Damage&) {});
        const EventBus::ListenerId second = bus.on<Heal>([](const Heal&) {});
        const EventBus::ListenerId third = bus.onAny([](const std::type_index&) {});
        NOVA_CHECK_GT(first, 0u);
        NOVA_CHECK_GT(second, first);
        NOVA_CHECK_GT(third, second);
        NOVA_CHECK_NE(first, second);
        NOVA_CHECK_NE(second, third);
    }

    // ============================================================
    //  dispatch ke beech listener hatana — hataya hua aage nahi chalta
    // ============================================================
    {
        EventBus bus;
        int a = 0;
        int b = 0;
        EventBus::ListenerId idB = EventBus::kInvalidListener;
        bus.on<Damage>([&](const Damage&) {
            ++a;
            bus.off(idB);          // pehla listener dusre ko hata deta hai
        });
        idB = bus.on<Damage>([&b](const Damage&) { ++b; });

        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 2);
        NOVA_CHECK_EQ(bus.emit(Damage{1}), 1);   // sirf pehla chala
        NOVA_CHECK_EQ(a, 1);
        NOVA_CHECK_EQ(b, 0);
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 1);

        NOVA_CHECK_EQ(bus.emit(Damage{2}), 1);
        NOVA_CHECK_EQ(a, 2);
        NOVA_CHECK_EQ(b, 0);
    }

    // ============================================================
    //  khud ko apne callback ke andar hatana — allowed, crash nahi
    // ============================================================
    {
        EventBus bus;
        int selfCalls = 0;
        int otherCalls = 0;
        EventBus::ListenerId selfId = EventBus::kInvalidListener;
        selfId = bus.on<Damage>([&](const Damage&) {
            ++selfCalls;
            bus.off(selfId);
        });
        bus.on<Damage>([&otherCalls](const Damage&) { ++otherCalls; });

        NOVA_CHECK_EQ(bus.emit(Damage{1}), 2);   // dono chale (self apne baad hat gaya)
        NOVA_CHECK_EQ(selfCalls, 1);
        NOVA_CHECK_EQ(otherCalls, 1);
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 1);

        NOVA_CHECK_EQ(bus.emit(Damage{2}), 1);
        NOVA_CHECK_EQ(selfCalls, 1);
        NOVA_CHECK_EQ(otherCalls, 2);
    }

    // ============================================================
    //  dispatch ke beech naya listener — isi emit me nahi, agle me
    // ============================================================
    {
        EventBus bus;
        int lateCalls = 0;
        bool added = false;
        bus.on<Damage>([&](const Damage&) {
            if (added) return;
            added = true;
            bus.on<Damage>([&lateCalls](const Damage&) { ++lateCalls; });
        });

        NOVA_CHECK_EQ(bus.emit(Damage{1}), 1);   // naya listener is emit me nahi chala
        NOVA_CHECK_EQ(lateCalls, 0);
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 2);

        NOVA_CHECK_EQ(bus.emit(Damage{2}), 2);
        NOVA_CHECK_EQ(lateCalls, 1);
    }

    // ============================================================
    //  nested emit — reentrancy safe
    // ============================================================
    {
        EventBus bus;
        int depth = 0;
        int outerCalls = 0;
        bus.on<Damage>([&](const Damage& event) {
            ++outerCalls;
            if (event.amount > 0) {
                bus.emit(Damage{event.amount - 1});   // chain
            }
            ++depth;
        });

        NOVA_CHECK_EQ(bus.emit(Damage{3}), 1);   // ek listener (har level par ek)
        NOVA_CHECK_EQ(outerCalls, 4);            // 3 -> 2 -> 1 -> 0
        NOVA_CHECK_EQ(depth, 4);
    }

    // ============================================================
    //  handler ka exception — bus kharab nahi hota
    // ============================================================
    {
        EventBus bus;
        int goodCalls = 0;
        int badCalls = 0;
        bus.on<Boom>([](const Boom&) { throw std::runtime_error("boom handler"); });
        bus.on<Boom>([&goodCalls](const Boom&) { ++goodCalls; });

        const Boom loud{true};
        NOVA_CHECK_THROWS(bus.emit(loud));       // exception bahar aata hai
        NOVA_CHECK_EQ(goodCalls, 0);             // baaki listener skip hue

        // bus consistent hai: listener list wahi, exception ke baad bhi emit chalta hai
        NOVA_CHECK_EQ(bus.listenerCount<Boom>(), 2);
        NOVA_CHECK_THROWS(bus.emit(loud));

        // throw karne wala hata do -> normal emit wapas kaam karta hai
        bus.on<Boom>([&badCalls](const Boom&) { ++badCalls; });
        NOVA_CHECK_THROWS(bus.emit(loud));
        NOVA_CHECK_EQ(bus.listenerCount<Boom>(), 3);
        NOVA_CHECK_EQ(bus.off<Boom>(), 3);
        bus.on<Boom>([&goodCalls](const Boom&) { ++goodCalls; });
        NOVA_CHECK_EQ(bus.emit(loud), 1);
        NOVA_CHECK_EQ(goodCalls, 1);
        NOVA_CHECK_EQ(badCalls, 0);
    }

    // ============================================================
    //  once + exception: once listener exception ke baad bhi hat chuka hota hai
    // ============================================================
    {
        EventBus bus;
        int calls = 0;
        bus.once<Boom>([&calls](const Boom&) {
            ++calls;
            throw std::runtime_error("once boom");
        });
        const Boom loud{false};
        NOVA_CHECK_THROWS(bus.emit(loud));
        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_EQ(bus.listenerCount<Boom>(), 0);   // dobara nahi chalega
        NOVA_CHECK_EQ(bus.emit(loud), 0);
        NOVA_CHECK_EQ(calls, 1);
    }

    // ============================================================
    //  queue + dispatchQueued — FIFO order, tab tak kuch nahi chalta
    // ============================================================
    {
        EventBus bus;
        std::vector<int> order;
        bus.on<Damage>([&order](const Damage& event) { order.push_back(event.amount); });

        bus.queue(Damage{1});
        bus.queue(Damage{2});
        bus.queue(Damage{3});
        NOVA_CHECK_EQ(bus.queuedCount(), 3);
        NOVA_CHECK_EQ(order.size(), 0);           // abhi kuch nahi chala

        NOVA_CHECK_EQ(bus.dispatchQueued(), 3);   // teeno events
        NOVA_CHECK_EQ(bus.queuedCount(), 0);
        NOVA_CHECK_EQ(order.size(), 3);
        NOVA_CHECK_EQ(order[0], 1);               // FIFO
        NOVA_CHECK_EQ(order[1], 2);
        NOVA_CHECK_EQ(order[2], 3);

        NOVA_CHECK_EQ(bus.dispatchQueued(), 0);   // khaali queue
    }

    // ============================================================
    //  queue me alag-alag types, aur queue ka emit() se mel
    // ============================================================
    {
        EventBus bus;
        int damage = 0;
        int heal = 0;
        bus.on<Damage>([&damage](const Damage& event) { damage += event.amount; });
        bus.on<Heal>([&heal](const Heal& event) { heal += event.amount; });

        bus.emit(Damage{5});          // immediate
        NOVA_CHECK_EQ(damage, 5);

        bus.queue(Damage{1});
        bus.queue(Heal{10});
        bus.queue(Damage{2});
        NOVA_CHECK_EQ(damage, 5);     // queue abhi chala nahi
        NOVA_CHECK_EQ(heal, 0);

        NOVA_CHECK_EQ(bus.dispatchQueued(), 3);
        NOVA_CHECK_EQ(damage, 8);     // 5 + 1 + 2
        NOVA_CHECK_EQ(heal, 10);
    }

    // ============================================================
    //  dispatch ke dauran queue hua event — agle dispatchQueued() me
    // ============================================================
    {
        EventBus bus;
        int calls = 0;
        int secondCalls = 0;
        bus.on<Damage>([&](const Damage& event) {
            ++calls;
            if (event.amount == 1) bus.queue(Damage{2});   // isi dispatch me queue
        });
        bus.on<Damage>([&secondCalls](const Damage& event) {
            if (event.amount == 2) ++secondCalls;
        });

        bus.queue(Damage{1});
        NOVA_CHECK_EQ(bus.dispatchQueued(), 1);       // sirf pehla
        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_EQ(secondCalls, 0);
        NOVA_CHECK_EQ(bus.queuedCount(), 1);          // naya event bacha hai

        NOVA_CHECK_EQ(bus.dispatchQueued(), 1);       // ab dusra
        NOVA_CHECK_EQ(calls, 2);
        NOVA_CHECK_EQ(secondCalls, 1);
        NOVA_CHECK_EQ(bus.queuedCount(), 0);
    }

    // ============================================================
    //  queued event ka listener dispatch se pehle hat gaya — crash nahi
    // ============================================================
    {
        EventBus bus;
        int calls = 0;
        const EventBus::ListenerId id = bus.on<Damage>([&calls](const Damage&) { ++calls; });
        bus.queue(Damage{1});
        bus.queue(Damage{2});
        NOVA_CHECK_TRUE(bus.off(id));

        NOVA_CHECK_EQ(bus.dispatchQueued(), 2);   // events chale, par listener nahi
        NOVA_CHECK_EQ(calls, 0);
        NOVA_CHECK_EQ(bus.queuedCount(), 0);
    }

    // ============================================================
    //  onAny — har emit par hook (debugging)
    // ============================================================
    {
        EventBus bus;
        std::vector<std::type_index> seen;
        const EventBus::ListenerId anyId = bus.onAny([&seen](const std::type_index& type) {
            seen.push_back(type);
        });
        NOVA_CHECK_NE(anyId, EventBus::kInvalidListener);
        NOVA_CHECK_EQ(bus.totalListeners(), 1);

        bus.emit(Damage{1});
        bus.emit(Heal{2});
        bus.emit(Damage{3});
        NOVA_CHECK_EQ(seen.size(), 3);
        NOVA_CHECK_TRUE(seen[0] == std::type_index(typeid(Damage)));
        NOVA_CHECK_TRUE(seen[1] == std::type_index(typeid(Heal)));
        NOVA_CHECK_TRUE(seen[2] == std::type_index(typeid(Damage)));

        NOVA_CHECK_TRUE(bus.off(anyId));
        NOVA_CHECK_EQ(bus.totalListeners(), 0);
        bus.emit(Damage{4});
        NOVA_CHECK_EQ(seen.size(), 3);            // hook hat gaya
    }

    // ============================================================
    //  onAny handler khud ko hata de — safe
    // ============================================================
    {
        EventBus bus;
        int calls = 0;
        EventBus::ListenerId anyId = EventBus::kInvalidListener;
        anyId = bus.onAny([&](const std::type_index&) {
            ++calls;
            bus.off(anyId);
        });
        bus.emit(Damage{1});
        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_EQ(bus.totalListeners(), 0);
        bus.emit(Damage{2});
        NOVA_CHECK_EQ(calls, 1);
    }

    // ============================================================
    //  clear() — sab listeners + queue, purani ids invalid
    // ============================================================
    {
        EventBus bus;
        int calls = 0;
        const EventBus::ListenerId id = bus.on<Damage>([&calls](const Damage&) { ++calls; });
        bus.on<Heal>([](const Heal&) {});
        bus.onAny([](const std::type_index&) {});
        bus.queue(Damage{1});
        NOVA_CHECK_EQ(bus.totalListeners(), 3);
        NOVA_CHECK_EQ(bus.queuedCount(), 1);

        bus.clear();
        NOVA_CHECK_EQ(bus.totalListeners(), 0);
        NOVA_CHECK_EQ(bus.queuedCount(), 0);
        NOVA_CHECK_TRUE(bus.empty());
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 0);
        NOVA_CHECK_FALSE(bus.off(id));            // purani id kuch nahi karti
        NOVA_CHECK_EQ(bus.emit(Damage{1}), 0);
        NOVA_CHECK_EQ(bus.dispatchQueued(), 0);
        NOVA_CHECK_EQ(calls, 0);

        // clear ke baad dobara add karna normal chalta hai, id naya milta hai
        const EventBus::ListenerId again = bus.on<Damage>([&calls](const Damage&) { ++calls; });
        NOVA_CHECK_GT(again, id);
        NOVA_CHECK_EQ(bus.emit(Damage{5}), 1);
        NOVA_CHECK_EQ(calls, 1);
    }

    // ============================================================
    //  function object listener (lambda ke alawa) + captured state
    // ============================================================
    {
        EventBus bus;
        Counter counter;
        bus.on<Damage>(counter);          // copy andar chali jaati hai
        bus.on<Damage>(counter);
        NOVA_CHECK_EQ(bus.listenerCount<Damage>(), 2);
        NOVA_CHECK_EQ(bus.emit(Damage{11}), 2);
        NOVA_CHECK_EQ(counter.calls, 0);  // bahar wala copy nahi chala
    }

    // ============================================================
    //  typeName() — debug ke liye khaali nahi
    // ============================================================
    {
        const std::string damageName = EventBus::typeName<Damage>();
        const std::string healName = EventBus::typeName<Heal>();
        NOVA_CHECK_FALSE(damageName.empty());
        NOVA_CHECK_FALSE(healName.empty());
        NOVA_CHECK_STR_NE(damageName, healName);
    }

    // ============================================================
    //  do alag bus ek dusre ko affect nahi karte
    // ============================================================
    {
        EventBus a;
        EventBus b;
        int aCalls = 0;
        int bCalls = 0;
        a.on<Damage>([&aCalls](const Damage&) { ++aCalls; });
        b.on<Damage>([&bCalls](const Damage&) { ++bCalls; });

        NOVA_CHECK_EQ(a.emit(Damage{1}), 1);
        NOVA_CHECK_EQ(aCalls, 1);
        NOVA_CHECK_EQ(bCalls, 0);
        NOVA_CHECK_EQ(b.totalListeners(), 1);

        a.clear();
        NOVA_CHECK_EQ(b.totalListeners(), 1);
        NOVA_CHECK_EQ(b.emit(Damage{1}), 1);
        NOVA_CHECK_EQ(bCalls, 1);
    }

    // ============================================================
    //  Move struct (do float) — payload value theek
    // ============================================================
    {
        EventBus bus;
        Move got;
        bus.on<Move>([&got](const Move& event) { got = event; });
        const Move target{1.5f, -2.25f};
        NOVA_CHECK_EQ(bus.emit(target), 1);
        NOVA_CHECK_NEAR(got.x, 1.5, 1e-6);
        NOVA_CHECK_NEAR(got.y, -2.25, 1e-6);
    }

NOVA_TEST_END()
