#pragma once

#include <cstddef>
#include <deque>
#include <vector>

#include <nova/Game/Vec2.hpp>

namespace nova {

// ============================================================
//  nova::Game physics — 2D rigid bodies (circle / AABB box)
//
//  Usage:
//      nova::PhysicsWorld world;             // gravity (0, -9.8)
//      nova::Body& ground = world.addStaticBox(nova::Vec2(0, -1), nova::Vec2(10, 1));
//      nova::Body& ball   = world.addCircle(nova::Vec2(0, 5), 0.5f, 1.0f);
//      ball.velocity = nova::Vec2(2.0f, 0.0f);
//
//      for (int i = 0; i < 120; ++i) { world.step(1.0f / 60.0f); }
//      ball.position;                        // ball neeche gir kar ground par ruka
//      world.contacts();                     // is step ke collisions
//
//  Shapes: Circle (radius) aur Box (halfExtents, axis aligned).
//  mass == 0 -> static body (nahi hilta, gravity ka asar nahi).
//  Contact ka normal A se B ki taraf hota hai (B ko dhakelta hai).
// ============================================================

// ek collision pair
struct Contact {
    int a = -1;               // bodies() ka index
    int b = -1;
    Vec2 normal;              // a -> b
    float penetration = 0.0f; // kitna andar ghusa hua hai
    Vec2 point;               // contact point (approx)
};

// swept (continuous) collision ka natija
struct SweepHit {
    bool hit = false;
    float time = 0.0f;        // 0..1 (dt ka fraction jahan takraav hua)
    Vec2 normal;              // A -> B
};

// free functions — shapes ke beech collision (bina body ke bhi use kar sakte ho)
namespace Physics {

bool circleCircle(const Vec2& centerA, float radiusA,
                  const Vec2& centerB, float radiusB, Contact& out);

// A = circle, B = box; normal circle -> box
bool circleBox(const Vec2& circleCenter, float radius,
               const Vec2& boxCenter, const Vec2& boxHalfExtents, Contact& out);

bool boxBox(const Vec2& centerA, const Vec2& halfA,
            const Vec2& centerB, const Vec2& halfB, Contact& out);

// ---- swept (continuous) collisions — time 0..1 ----
SweepHit sweepCircleCircle(const Vec2& centerA, float radiusA, const Vec2& velocityA,
                           const Vec2& centerB, float radiusB, const Vec2& velocityB, float dt);

SweepHit sweepBoxBox(const Vec2& centerA, const Vec2& halfA, const Vec2& velocityA,
                     const Vec2& centerB, const Vec2& halfB, const Vec2& velocityB, float dt);

SweepHit sweepCircleBox(const Vec2& circleCenter, float radius, const Vec2& circleVelocity,
                        const Vec2& boxCenter, const Vec2& boxHalfExtents, const Vec2& boxVelocity,
                        float dt);

} // namespace Physics

enum class Shape {
    Circle,
    Box
};

// ============================================================
//  nova::Body — ek rigid body
// ============================================================
struct Body {
    Shape shape = Shape::Circle;
    Vec2 position;
    Vec2 velocity;
    Vec2 force;                                   // is step ke liye jama force

    float radius = 0.5f;                          // Circle ke liye
    Vec2 halfExtents = Vec2(0.5f, 0.5f);          // Box ke liye

    float mass = 1.0f;                            // 0 = static
    float restitution = 0.3f;                     // bounce (0 = nahi, 1 = poora)
    float friction = 0.3f;
    float linearDamping = 0.0f;                   // air drag

    bool isStatic() const { return mass <= 0.0f; }
    float inverseMass() const { return mass > 0.0f ? 1.0f / mass : 0.0f; }

    void applyForce(const Vec2& f) { force += f; }
    void applyImpulse(const Vec2& impulse)
    {
        if (!isStatic()) { velocity += impulse * inverseMass(); }
    }

    float area() const;
    bool contains(const Vec2& point) const;
};

// raycast ka natija
struct RaycastHit {
    bool hit = false;
    int body = -1;
    float distance = 0.0f;
    Vec2 point;
    Vec2 normal;
};

// ============================================================
//  nova::PhysicsWorld — bodies + step (gravity, detect, resolve)
// ============================================================
class PhysicsWorld {
public:
    Vec2 gravity = Vec2(0.0f, -9.8f);
    float positionCorrection = 0.8f;   // overlap ka kitna hissa ek step me theek ho
    float penetrationSlop = 0.01f;     // itna overlap ignore

    Body& add(Body body);
    Body& addCircle(const Vec2& position, float radius, float mass = 1.0f);
    Body& addBox(const Vec2& position, const Vec2& halfExtents, float mass = 1.0f);
    Body& addStaticCircle(const Vec2& position, float radius);
    Body& addStaticBox(const Vec2& position, const Vec2& halfExtents);

    std::size_t bodyCount() const { return bodies_.size(); }
    Body& body(std::size_t index) { return bodies_[index]; }
    const Body& body(std::size_t index) const { return bodies_[index]; }
    std::deque<Body>& bodies() { return bodies_; }
    const std::deque<Body>& bodies() const { return bodies_; }

    void clear();
    void step(float dt);

    const std::vector<Contact>& contacts() const { return contacts_; }

    // sabse paas wala body jo ray par mile (direction unit ban jata hai)
    bool raycast(const Vec2& origin, const Vec2& direction, float maxDistance,
                 RaycastHit& hit) const;

private:
    void resolveContact(Contact& contact);
    void stepOnce(float dt, float dampingDt);
    int subStepCount(float dt) const;

    std::deque<Body> bodies_;
    std::vector<Contact> contacts_;
};

} // namespace nova
