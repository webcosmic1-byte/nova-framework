#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::EventBus — TYPED game event bus (game loop ke liye)
//
//  Events naam ke nahi, TYPE ke hote hain. Event ek plain struct hai:
//
//      struct Damage { int amount = 0; };
//      struct PlayerDied { int score = 0; };
//
//      nova::EventBus bus;
//
//      // sunna (listener id wapas)
//      auto id = bus.on<Damage>([](const Damage& e) {
//          std::cout << "damage " << e.amount << "\n";
//      });
//
//      // ek hi baar
//      bus.once<PlayerDied>([](const PlayerDied& e) { ... });
//
//      // turant bhejna (immediate)
//      bus.emit(Damage{10});            // kitne listener chale, wo return
//
//      // frame ke ant me bhejna (deferred)
//      bus.queue(Damage{7});
//      bus.dispatchQueued();            // kitne queued events chale
//
//      // hatana
//      bus.off(id);                     // ek listener (kisi bhi type ka)
//      bus.off<Damage>();               // us type ke saare (kitne hate, wo return)
//      bus.clear();                     // sab + queue
//
//      // info
//      bus.listenerCount<Damage>();
//      bus.hasListeners<Damage>();
//      bus.totalListeners();
//      bus.queuedCount();
//
//  Ye nova::EventDispatcher (nova/Events/EventDispatcher.hpp) se alag hai:
//  wo string-naam + Json payload wala app-level dispatcher hai. EventBus
//  game ke andar ka typed layer hai — koi string, koi Json, koi allocation
//  per event nahi. Dono ek saath coexist karte hain, koi clash nahi.
//
//  Rules (jo test me bhi check hote hain):
//   * Listeners registration ke order me chalte hain.
//   * Dispatch ke waqt listener list ka SNAPSHOT banta hai, isliye handler
//     ke andar naya listener add karna ya kisi ko hatana safe hai:
//       - naya add kiya listener isi emit me nahi chalega (agle emit me chalega)
//       - hataya gaya listener (khud ko bhi) isi emit me aage nahi chalega
//   * once listener call hone se PEHLE list se hat jata hai, isliye handler
//     ke andar ho rahe nested emit me wo dobara nahi chalega.
//   * Handler ka exception bus ko kharab nahi karta: state (snapshot) pehle
//     hi alag hai, bus consistent rehta hai. Exception emit() se bahar
//     aata hai (EventDispatcher ki tarah) — us emit ke baaki listeners skip
//     ho jaate hain, par agla emit normal chalta hai.
//   * Thread-safe NAHI hai — game loop ek hi thread par chalta hai. Do
//     threads se use karna ho to bahar se mutex lagao.
// ============================================================
class EventBus {
public:
    using ListenerId = std::uint64_t;

    // koi bhi listener id 0 nahi hoti (0 = invalid / "nahi mila")
    static constexpr ListenerId kInvalidListener = 0;

    // "koi bhi event" — debugging / logging ke liye chhota hook.
    // Har emit() par (typed listeners se pehle) ek baar chalta hai.
    using AnyHandler = std::function<void(const std::type_index& type)>;

    EventBus() = default;

    // ---- register ----
    template <typename Event, typename Handler>
    ListenerId on(Handler&& handler)
    {
        return addListener(std::type_index(typeid(Event)), wrap<Event>(std::forward<Handler>(handler)),
                           false);
    }

    template <typename Event, typename Handler>
    ListenerId once(Handler&& handler)
    {
        return addListener(std::type_index(typeid(Event)), wrap<Event>(std::forward<Handler>(handler)),
                           true);
    }

    // koi bhi type — har emit par call hoga (type_index milta hai)
    ListenerId onAny(AnyHandler handler);

    // ---- remove ----
    bool off(ListenerId id);          // ek listener (typed ya onAny, dono)
    template <typename Event>
    int off()                         // us type ke saare — kitne hate, wo return
    {
        return removeType(std::type_index(typeid(Event)));
    }

    // ---- fire ----
    template <typename Event>
    int emit(const Event& event)
    {
        const std::type_index type(typeid(Event));
        // snapshot PEHLE: onAny handler ke andar add hua listener isi emit me
        // nahi chalega (rule yahi hai). any handlers phir bhi typed listeners se
        // pehle chalte hain.
        std::vector<Entry> snapshot = takeSnapshot(type);
        int called = 0;
        std::size_t index = 0;
        try {
            fireAny(type);
            for (; index < snapshot.size(); ++index) {
                Entry& entry = snapshot[index];
                // dispatch ke beech off() hua (once bhi) -> mat chalao
                if (!isAlive(entry.id)) continue;
                entry.fn(static_cast<const void*>(&event));
                ++called;
                // once listener ab list se hat gaya (use fir kabhi nahi chalega)
                if (entry.once) off(entry.id);
            }
        } catch (...) {
            // handler ne throw kiya: bache hue once entries ko bhi bucket se hatao,
            // warna wo consumed=true ke saath hamesha ke liye pada reh jaate the
            for (std::size_t k = index; k < snapshot.size(); ++k) {
                if (snapshot[k].once) off(snapshot[k].id);
            }
            throw;
        }
        return called;
    }

    // deferred: abhi sirf queue, dispatchQueued() par chalega
    template <typename Event>
    void queue(const Event& event)
    {
        queue_.push_back([this, event]() { emit<Event>(event); });
    }

    // jo abhi tak queue me pada tha, wo FIFO order me chalao.
    // Jo events isi dispatch ke dauran queue hue, wo agle dispatchQueued() me.
    // Return: kitne queued events chale.
    int dispatchQueued();

    // ---- info ----
    template <typename Event>
    std::size_t listenerCount() const
    {
        return countOf(std::type_index(typeid(Event)));
    }

    template <typename Event>
    bool hasListeners() const
    {
        return countOf(std::type_index(typeid(Event))) > 0;
    }

    std::size_t totalListeners() const;
    std::size_t queuedCount() const;
    bool empty() const { return totalListeners() == 0; }

    // sab listeners + queue saaf. Purani listener ids kabhi dobara nahi milti
    // (counter monotonic rehta hai), isliye purani id se off() safe hai.
    void clear();

    // event type ka naam (debug printing ke liye) — typeid(Event).name()
    template <typename Event>
    static const char* typeName()
    {
        return typeid(Event).name();
    }

private:
    struct Entry {
        ListenerId id = kInvalidListener;
        std::function<void(const void*)> fn;
        bool once = false;
        // once listener snapshot me aane par "le liya gaya" mark hota hai taaki
        // nested emit use dobara na chalaye; alive_ me wo tab tak rehta hai
        // jab tak asli me fire na ho (ya off na ho jaye) — isse dispatch ke beech
        // off() use rok deta hai.
        bool consumed = false;
    };

    // type-erased wrapper: `const Event&` ko `const void*` se nikaalta hai
    template <typename Event, typename Handler>
    static std::function<void(const void*)> wrap(Handler&& handler)
    {
        using Stored = typename std::decay<Handler>::type;
        Stored stored(std::forward<Handler>(handler));
        // mutable: handler ka non-const operator() / mutable lambda bhi chale
        return [stored](const void* raw) mutable { stored(*static_cast<const Event*>(raw)); };
    }

    ListenerId addListener(const std::type_index& type, std::function<void(const void*)> fn, bool once);
    int removeType(const std::type_index& type);
    std::size_t countOf(const std::type_index& type) const;

    // snapshot + once entries ko turant list se hata deta hai
    std::vector<Entry> takeSnapshot(const std::type_index& type);
    bool isAlive(ListenerId id) const;
    void fireAny(const std::type_index& type);

    std::unordered_map<std::type_index, std::vector<Entry>> buckets_;
    std::unordered_set<ListenerId> alive_;
    std::vector<std::pair<ListenerId, AnyHandler>> anyHandlers_;
    std::deque<std::function<void()>> queue_;
    ListenerId nextId_ = 1;
};

} // namespace nova
