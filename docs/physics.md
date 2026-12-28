# Game physics

Header: `#include <nova/Game/Physics.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

2D rigid-body physics: circle aur AABB box bodies, gravity, collision detect +
resolve (restitution / friction), swept (continuous) collision aur raycast.
Koi external physics library nahi — poora Nova ke andar.

| Type | Kya hai |
|---|---|
| `nova::Body` | ek rigid body: shape, position, velocity, mass, restitution, friction |
| `nova::PhysicsWorld` | bodies + `step(dt)` (gravity, detect, resolve) + `contacts()` + `raycast()` |
| `nova::Contact` | ek collision pair: `a`, `b`, `normal` (a -> b), `penetration`, `point` |
| `nova::SweepHit` | swept collision ka natija: `hit`, `time` (0..1), `normal` |
| `nova::Physics::*` | bina world ke bhi shapes ka collision / sweep |

## PhysicsWorld

```cpp
#include <nova/Game.hpp>

nova::PhysicsWorld world;                              // gravity (0, -9.8)
world.addStaticBox(nova::Vec2(0.0f, -1.0f), nova::Vec2(10.0f, 1.0f));   // zameen

nova::Body& ball = world.addCircle(nova::Vec2(0.0f, 5.0f), 0.5f, 1.0f); // pos, radius, mass
ball.velocity = nova::Vec2(2.0f, 0.0f);
ball.restitution = 0.6f;                                // bounce
ball.friction = 0.3f;

for (int i = 0; i < 120; ++i) {
    world.step(1.0f / 60.0f);                           // ek frame
}

ball.position;                    // neeche gir kar zameen par
world.contacts();                 // is step ke collisions
```

Bodies:

```cpp
world.addCircle(position, radius, mass);
world.addBox(position, halfExtents, mass);
world.addStaticCircle(position, radius);          // mass 0
world.addStaticBox(position, halfExtents);

world.bodyCount(); world.body(0); world.bodies();
world.clear();
```

`mass == 0` yani static body — hilta nahi, gravity ka asar nahi.
Har step me `world.contacts()` nayi list hoti hai.

Forces:

```cpp
ball.applyForce(nova::Vec2(0.0f, 20.0f));   // agla step me lagega (F = m a)
ball.applyImpulse(nova::Vec2(0.0f, 5.0f));  // velocity turant badal jaati hai
ball.linearDamping = 1.0f;                  // air drag
```

Body ke fields: `shape` (`Shape::Circle` / `Shape::Box`), `position`, `velocity`,
`force`, `radius`, `halfExtents`, `mass`, `restitution` (0..1), `friction`,
`linearDamping`. Helpers: `isStatic()`, `inverseMass()`, `area()`, `contains(point)`.

World ke tuning knobs: `gravity`, `positionCorrection` (0.8),
`penetrationSlop` (0.01).

## Collision functions (bina world ke)

```cpp
nova::Contact c;
nova::Physics::circleCircle(posA, radiusA, posB, radiusB, c);
nova::Physics::boxBox(centerA, halfA, centerB, halfB, c);
nova::Physics::circleBox(circleCenter, radius, boxCenter, boxHalfExtents, c);
```

Normal ka rule: **A se B ki taraf** (B ko dhakelta hai).

## Swept (continuous) collision

Tez cheezein ek frame me deewar ke paar nikal sakti hain — sweep pehle hi bata
deta hai ki kitne time par takraav hoga.

```cpp
nova::SweepHit hit = nova::Physics::sweepCircleCircle(
        posA, radiusA, velA, posB, radiusB, velB, dt);
nova::SweepHit hit2 = nova::Physics::sweepBoxBox(
        centerA, halfA, velA, centerB, halfB, velB, dt);
nova::SweepHit hit3 = nova::Physics::sweepCircleBox(
        circleCenter, radius, circleVel, boxCenter, boxHalfExtents, boxVel, dt);

if (hit.hit) {
    // hit.time = 0..1 (dt ka fraction), hit.normal = A -> B
    nova::Vec2 impactPoint = posA + velA * (hit.time * dt);
}
```

Pehle se overlap ho to `hit = true`, `time = 0`.

## Raycast

```cpp
nova::RaycastHit hit;
if (world.raycast(origin, direction, maxDistance, hit)) {
    hit.body;       // bodies() ka index
    hit.distance;
    hit.point;
    hit.normal;
}
```

Sabse paas wala body milta hai (circle aur box dono). Direction unit ban jata hai.

## Example

`examples/game_physics_example.cpp` — gravity, bounce, collision, raycast aur
pathfinding ka chalne wala demo.
