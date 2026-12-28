# Game engine core

Header: `#include <nova/Game.hpp>` (ya alag-alag: `nova/Game/ECS.hpp`,
`nova/Game/GameLoop.hpp`, `nova/Game/Tween.hpp`, `nova/Game/Easing.hpp`,
`nova/Game/Scene.hpp`)

Game math ke upar chhota engine core: ECS, fixed-timestep game loop, tween /
easing / timer / cooldown, aur scene graph (parent-child transforms).

| Type | Header | Kya hai |
|---|---|---|
| `nova::Entity`, `nova::World` | `nova/Game/ECS.hpp` | ECS: entities, components, systems |
| `nova::GameLoop` | `nova/Game/GameLoop.hpp` | fixed timestep + delta time + interpolation alpha |
| `nova::Easing` | `nova/Game/Easing.hpp` | 23 easing functions + `byName()` |
| `nova::Tween`, `TweenVec2`, `TweenVec3` | `nova/Game/Tween.hpp` | value ko easing se from -> to le jaana |
| `nova::CountdownTimer`, `nova::Cooldown` | `nova/Game/Tween.hpp` | countdown timer (repeat bhi), cooldown |
| `nova::SceneNode` | `nova/Game/Scene.hpp` | scene graph: parent/child, world transform, JSON save/load |

## ECS — Entity / Component / System

```cpp
#include <nova/Game.hpp>

struct Position { float x = 0.0f, y = 0.0f; };
struct Velocity { float x = 0.0f, y = 0.0f; };

nova::World world;

nova::Entity player = world.create("player");   // naam optional hai
world.add<Position>(player, {0.0f, 0.0f});
world.add<Velocity>(player, {1.0f, 0.0f});

// ek system: har frame chalega
world.addSystem([](nova::World& w, float dt) {
    w.each<Position, Velocity>([dt](nova::Entity, Position& p, Velocity& v) {
        p.x += v.x * dt;
        p.y += v.y * dt;
    });
});

world.update(dt);                 // saare systems add order me
```

Entities:

```cpp
nova::Entity e = world.create();          // naya entity
world.create("enemy");                    // naam ke saath
world.alive(e);                           // bool
world.destroy(e);                         // components bhi hat jaate hain
world.entityCount();
world.entities();                         // vector<Entity>
world.find("enemy");                      // naam se, warna invalid Entity
world.name(e); world.setName(e, "boss");
world.clear();
```

Entity ka handle `id + generation` hai. Destroy hone ke baad purana handle
`alive()` par `false` deta hai, aur naya entity wahi slot le to bhi purana
handle naye entity ko nahi pakadta.

Components:

```cpp
world.add<Position>(e, Position{1.0f, 2.0f});   // ya add<Position>(e, {1, 2})
world.emplace<Velocity>(e, 1.0f, 2.0f);         // seedha constructor args
world.get<Position>(e);        // pointer ya nullptr
world.has<Position>(e);
world.remove<Position>(e);     // true = hataya
world.count<Position>();       // kitne entities par hai
```

Ek entity par ek type ka ek hi component — dobara `add()` karne par purana
replace ho jaata hai. Dead entity par `add()`/`emplace()` `std::invalid_argument`
phenkta hai.

Queries:

```cpp
world.view<Position>();                 // Position wale saare entities
world.view<Position, Velocity>();       // dono wale

world.each<Position, Velocity>([](nova::Entity e, Position& p, Velocity& v) { ... });
```

Systems: `addSystem(fn)` id deta hai, `removeSystem(id)`, `systemCount()`,
`clearSystems()`. System ke andar system add/remove karna safe hai (snapshot
par chalta hai).

## GameLoop — fixed timestep

```cpp
nova::GameLoop loop;                  // 60 Hz update (1/60 s)
loop.setFixedStep(1.0f / 50.0f);
loop.setMaxFrameTime(0.25f);          // bade pause par clamp (default 0.25 s)
loop.setMaxUpdatesPerFrame(8);        // ek frame me max fixed updates

loop.setUpdate([](float dt) { /* hamesha fixed dt */ });
loop.setRender([](float alpha) { /* alpha 0..1 — interpolate */ });

loop.tick(realDeltaSeconds);          // ek frame — kitne update chale, wo return
loop.run();                           // stop() tak (steady_clock)
loop.run(myClock, 100);               // apni clock (seconds) + maxFrames
```

`alpha = accumulator / fixedStep` — render me `lerp(prev, curr, alpha)` karo.
Agar frame bahut lamba ho to accumulator reset ho jaata hai (spiral of death se
bachne ke liye). Stats: `elapsed()`, `frames()`, `updates()`, `fps()`,
`frameTime()`, `alpha()`.

## Easing + Tween

```cpp
nova::Easing::linear(0.5f);        // 0.5
nova::Easing::cubicInOut(0.5f);    // 0.5
nova::Easing::bounceOut(0.25f);
nova::Easing::byName("sineOut");   // nullptr = nahi mila
nova::Easing::names();             // saare naam
```

Naam: `linear`, `quadIn/Out/InOut`, `cubicIn/Out/InOut`, `sineIn/Out/InOut`,
`expoIn/Out/InOut`, `backIn/Out/InOut`, `elasticIn/Out`, `bounceIn/Out/InOut`,
`smoothstep`, `smootherstep`.

```cpp
nova::Tween fade(0.0f, 1.0f, 0.5f, nova::Easing::cubicOut);
fade.setDelay(0.2f);
fade.setLoop(false);
fade.setPingPong(false);

fade.update(dt);        // true = chal raha hai, false = khatam
fade.value();           // current value
fade.progress();        // raw 0..1 (easing se pehle)
fade.easedProgress();
fade.finished();
fade.restart(); fade.finish(); fade.stop();

nova::TweenVec3 move(nova::Vec3::zero(), nova::Vec3(10, 0, 0), 2.0f);
move.setPingPong(true);        // aage-piche, kabhi khatam nahi
```

`Tween` = `TweenT<float>`, `TweenVec2` = `TweenT<Vec2>`, `TweenVec3` =
`TweenT<Vec3>`. `loop` ya `pingPong` wale tween kabhi `finished()` nahi hote.

## CountdownTimer / Cooldown

```cpp
nova::CountdownTimer timer(1.5f);       // ek baar fire
timer.tick(dt);                         // true = is tick me fire hua
timer.remaining(); timer.progress();

nova::CountdownTimer spawn(2.0f, true); // har 2 second repeat
spawn.fires();                          // kitni baar fire hua

nova::Cooldown attack(0.5f);
if (attack.ready()) { attack.trigger(); /* fire */ }
attack.tick(dt);                        // true = is tick me ready hua
attack.remaining(); attack.progress();
```

`nova::Timer` (Time module) stopwatch hai — ye `CountdownTimer` ulta ginta hai.

## Scene graph

```cpp
nova::SceneNode root("world");
root.local().position = nova::Vec3(10.0f, 0.0f, 0.0f);

nova::SceneNode& player = root.createChild("player");
player.local().position = nova::Vec3(0.0f, 5.0f, 0.0f);

nova::SceneNode& hand = player.createChild("hand");
hand.local().position = nova::Vec3(1.0f, 0.0f, 0.0f);

hand.worldPosition();       // parent + grandparent ke saath
hand.worldTransform();      // poora Transform
hand.worldMatrix();         // Mat4

root.find("hand");          // DFS, nullptr = nahi mila
root.nodeCount();           // subtree ke nodes (khud bhi)
root.traverse([](nova::SceneNode& node) { ... });

std::unique_ptr<nova::SceneNode> taken = root.detachChild(&player);  // ownership wapas
root.removeChild(&player);                                            // destroy
```

Save / load (JSON):

```cpp
nova::Json saved = root.toJson();
std::string text = root.toJsonString();              // pretty, 2-space indent

std::unique_ptr<nova::SceneNode> loaded = nova::SceneNode::fromJson(saved);
std::unique_ptr<nova::SceneNode> fromText = nova::SceneNode::fromJsonString(text);
```

JSON shape: `{ "name", "position": [x,y,z], "rotation": [x,y,z,w],
"scale": [x,y,z], "children": [ ... ] }`. Missing field default rehta hai.

## Example

`examples/game_engine_example.cpp` — ECS + game loop + tween + scene graph ka
chalne wala demo.

```bash
cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
cmake --build build --target example_game_engine_example
./build/example_game_engine_example
```
