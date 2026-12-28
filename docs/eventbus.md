# Game event bus

Header: `#include <nova/Game/EventBus.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

`nova::EventBus` — game ke andar ka **typed** event bus. Event ek plain struct
hai, koi string nahi, koi Json nahi:

```cpp
struct Damage { int amount = 0; };
struct PlayerDied { int score = 0; };
```

`nova::EventDispatcher` (`nova/Events/EventDispatcher.hpp`) app-level dispatcher
hai — string naam, `Json` payload, wildcard. `EventBus` usse alag, halka aur
type-safe hai: type hi event ka naam hai (`std::type_index`). Dono ek hi project
me saath chalta hain, koi clash nahi.

| Type | Kya hai |
|---|---|
| `nova::EventBus` | typed event bus — `on`/`once`/`off`/`emit`/`queue`/`dispatchQueued` |
| `nova::EventBus::ListenerId` | listener ki id (`std::uint64_t`), `kInvalidListener` = 0 |
| `nova::EventBus::AnyHandler` | "koi bhi event" hook (`onAny`) — debugging ke liye |

## Basic use

```cpp
nova::EventBus bus;

// sunna (listener id wapas)
auto id = bus.on<Damage>([](const Damage& e) {
    std::cout << "damage " << e.amount << "\n";
});

// ek hi baar
bus.once<PlayerDied>([](const PlayerDied& e) {
    std::cout << "game over, score " << e.score << "\n";
});

// turant bhejna — kitne listener chale, wo return
int called = bus.emit(Damage{10});

// hatana
bus.off(id);            // ek listener (kisi bhi type ka)
bus.off<Damage>();      // us type ke saare — kitne hate, wo return
bus.clear();            // sab listeners + queue
```

| Function | Matlab |
|---|---|
| `on<Event>(handler)` | listener lagao, `ListenerId` wapas |
| `once<Event>(handler)` | ek hi baar chalega, phir apne aap hat jayega |
| `emit<Event>(event)` | turant chalao — kitne handlers chale, wo return |
| `queue<Event>(event)` | abhi sirf queue, `dispatchQueued()` par chalega |
| `dispatchQueued()` | queued events FIFO order me chalao — kitne events chale, wo return |
| `off(id)` | ek listener hatao (`bool`) |
| `off<Event>()` | us type ke saare hatao (`int` = kitne hate) |
| `onAny(handler)` | har `emit` par ek call (`const std::type_index&`) |
| `listenerCount<Event>()` | us type par kitne listener hain |
| `hasListeners<Event>()` | us type par koi listener hai kya |
| `totalListeners()` | sab type + `onAny` milake |
| `queuedCount()` | queue me kitne events pade hain |
| `empty()` | koi listener nahi |
| `clear()` | sab listeners + queue saaf |
| `typeName<Event>()` | `typeid(Event).name()` — debug print ke liye |

Handler `const Event&` leta hai (by value bhi le sakta hai). Handler lambda,
function pointer, functor — kuch bhi chalega; `mutable` lambda bhi.

## Queued dispatch (frame ke ant me)

Frame ke andar turant sabko batana hamesha theek nahi hota — ECS list beech me
badal jaati hai, audio list me add/remove ho raha hota hai. Isliye `queue()`:

```cpp
// khel ke dauran, kahin bhi
bus.queue(Damage{7});
bus.queue(PlayerDied{120});

// frame ke ant me, ek jagah
bus.dispatchQueued();     // 2
```

- Order wahi rehta hai jisme queue kiya tha (FIFO).
- Jo event **isi** `dispatchQueued()` ke dauran queue hua, wo **agle**
  `dispatchQueued()` me chalta hai (isliye handler se infinite loop nahi banta).
- Queue me event pada rehta hai aur listener dispatch se pehle hat gaya to bas
  kuch nahi hota — crash nahi.

## Rules (jo test me check hote hain)

1. **Order** — listeners registration ke order me chalte hain.
2. **Dispatch ke waqt list ka snapshot** banta hai. Isliye handler ke andar:
   - naya listener add karo → wo **isi** emit me nahi chalega, agle emit me chalega;
   - kisi ko (ya khud ko) `off()` karo → wo **isi** emit me aage nahi chalega;
   - kuch bhi karo, iterator invalidate hoke crash nahi hoga.
3. **`once`** listener call hone se **pehle** list se hat jata hai. To uske handler
   ke andar ho raha nested `emit()` use dobara nahi chalata.
4. **Exception** — bus kharab nahi hota (snapshot pehle hi alag hai). Exception
   `emit()` se bahar aata hai (EventDispatcher jaisa hi): us emit ke baaki
   listeners skip ho jaate hain, par listener list waisi hi rehti hai aur agla
   emit normal chalta hai. `once` listener ne throw kiya to wo phir bhi hat chuka
   hota hai.
5. **Thread-safe nahi** — game loop ek hi thread par chalta hai, isliye koi lock
   nahi hai. Do threads se use karna ho to bahar se apna mutex lagao.
6. **Ids** — 1 se shuru, badhti hui, unique; `clear()` ke baad bhi purani id
   kisi naye listener se nahi milti (counter reset nahi hota).

## Nested emit

Handler ke andar `emit()` bilkul theek hai (snapshot har call par naya banta hai):

```cpp
bus.on<Damage>([&](const Damage& e) {
    if (e.amount > 0) bus.emit(Damage{e.amount - 1});   // chain
});
bus.emit(Damage{3});     // 3 -> 2 -> 1 -> 0, total 4 handler calls
```

## onAny — debugging hook

Kaunse events fire ho rahe hain, ye dekhne ke liye ek chhota hook:

```cpp
bus.onAny([](const std::type_index& type) {
    std::cout << "event: " << type.name() << "\n";
});
```

Har `emit()` par (typed listeners se **pehle**) ek baar chalta hai. Id wahi
`off(id)` se hatti hai.

## Game loop ke saath

```cpp
struct Collision { nova::Entity a; nova::Entity b; };

bus.on<Collision>([&](const Collision& e) {
    bus.queue(Damage{5});          // andar se deferred — safe
});

while (running) {
    world.update(dt);              // physics yahan Collision emit karta hai
    bus.dispatchQueued();          // frame ke ant me sab deferred events
    render();
}
```

## Tips

- Event struct chhota aur **value-type** rakho (`int`, `float`, `Entity`,
  `Vec3`) — pointer ya reference bhejne se deferred queue me dangling ho sakta hai
  (queued event copy hota hai, isliye value hi bhejo).
- Ek hi type ke event ko do jagah se emit karna ho to helper function banao,
  warna `emit<Damage>` vs `emit(Heal{...})` ka overload dhoondhna padta hai —
  `bus.emit(SomeEvent{...})` me type se hi template argument nikal aata hai.
- Bahut saare listeners ek hi type par hain aur performance matter karti hai to
  ek hi listener me switch karo — snapshot copy me har listener ka `std::function`
  copy hota hai.
- Debug me `typeName<Event>()` aur `onAny` kaafi hain; `totalListeners()` se
  check karo ki koi listener leak to nahi ho raha.
- `off(id)` ka return `bool` hai — do baar off karna error nahi deta, `false`
  deta hai.
