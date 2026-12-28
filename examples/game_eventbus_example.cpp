// ============================================================
//  nova::EventBus — chhota example
//  (typed events: on/once/off/emit, queued dispatch, dispatch ke beech
//   listener badalna, onAny debug hook)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_eventbus_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>
#include <vector>

namespace {

// events plain structs hote hain — koi base class, koi string, koi Json nahi
struct Damage {
    int amount = 0;
    std::string source;
};

struct Heal {
    int amount = 0;
};

struct PlayerDied {
    int score = 0;
};

struct Spawn {
    std::string name;
};

} // namespace

int main()
{
    nova::EventBus bus;

    // ---- 1. on + emit ----
    int health = 100;
    const nova::EventBus::ListenerId damageId = bus.on<Damage>([&health](const Damage& event) {
        health -= event.amount;
        std::cout << "  damage " << event.amount << " (" << event.source << ") -> health "
                  << health << "\n";
    });
    std::cout << "listener id      : " << damageId << "\n";

    // doosra listener, wahi event
    bus.on<Damage>([](const Damage& event) {
        if (event.amount >= 20) std::cout << "  !! bada hit: " << event.amount << "\n";
    });

    std::cout << "\n-- emit (immediate) --\n";
    const int called = bus.emit(Damage{15, "goblin"});
    std::cout << "handlers called  : " << called << "\n";
    bus.emit(Damage{25, "dragon"});

    // ---- 2. once — sirf ek baar ----
    std::cout << "\n-- once --\n";
    bus.once<PlayerDied>([](const PlayerDied& event) {
        std::cout << "  game over, score = " << event.score << "\n";
    });
    bus.emit(PlayerDied{120});
    const int again = bus.emit(PlayerDied{999});   // once hat chuka hai
    std::cout << "second emit      : " << again << " handlers\n";

    // ---- 3. off(id) / off<Event>() ----
    std::cout << "\n-- off --\n";
    std::cout << "off(damageId)    : " << bus.off(damageId) << "\n";
    std::cout << "damage handlers  : " << bus.listenerCount<Damage>() << "\n";
    bus.emit(Damage{10, "trap"});                  // ab sirf bada-hit listener bacha
    std::cout << "off<Damage>()    : " << bus.off<Damage>() << " hat gaye\n";
    std::cout << "hasListeners     : " << bus.hasListeners<Damage>() << "\n";

    // ---- 4. queue + dispatchQueued (frame ke ant me) ----
    std::cout << "\n-- queue (deferred) --\n";
    std::vector<int> healed;
    bus.on<Heal>([&healed](const Heal& event) { healed.push_back(event.amount); });

    bus.queue(Heal{5});
    bus.queue(Heal{10});
    bus.queue(Heal{20});
    std::cout << "queued           : " << bus.queuedCount() << " (abhi chala nahi)\n";
    const int dispatched = bus.dispatchQueued();
    std::cout << "dispatched       : " << dispatched << " ->";
    for (int amount : healed) std::cout << " " << amount;
    std::cout << "\n";

    // ---- 5. dispatch ke beech listener add/remove ----
    std::cout << "\n-- dispatch ke beech list badalna --\n";
    nova::EventBus safe;
    nova::EventBus::ListenerId lateId = nova::EventBus::kInvalidListener;
    safe.on<Spawn>([&](const Spawn& event) {
        std::cout << "  spawn: " << event.name << "\n";
        if (lateId == nova::EventBus::kInvalidListener) {
            lateId = safe.on<Spawn>([](const Spawn& late) {
                std::cout << "  (late listener) " << late.name << "\n";
            });
        }
    });
    std::cout << "pehla emit -> " << safe.emit(Spawn{"orc"}) << " handler (naya abhi nahi chala)\n";
    std::cout << "dusra emit -> " << safe.emit(Spawn{"troll"}) << " handler\n";

    // ---- 6. onAny — har event par ek nazar (debugging) ----
    std::cout << "\n-- onAny (debug hook) --\n";
    nova::EventBus watched;
    watched.onAny([](const std::type_index& type) {
        std::cout << "  event type: " << type.name() << "\n";
    });
    watched.on<Heal>([](const Heal&) {});
    watched.emit(Heal{3});
    watched.emit(Damage{1, "x"});

    // ---- 7. total / clear ----
    std::cout << "\ntotal listeners  : " << bus.totalListeners() << " (queued "
              << bus.queuedCount() << ")\n";
    bus.clear();
    std::cout << "after clear      : " << bus.totalListeners() << " listeners, empty = "
              << bus.empty() << "\n";

    return 0;
}
