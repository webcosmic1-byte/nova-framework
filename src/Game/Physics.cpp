// ============================================================
//  nova::Game physics — implementation
// ============================================================

#include <nova/Game/Physics.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace nova {

namespace {

constexpr float kEps = 1e-9f;

float clampValue(float value, float low, float high)
{
    if (value < low) { return low; }
    if (value > high) { return high; }
    return value;
}

// 2D slab test: origin se delta (t = 0..1) tak box [boxMin, boxMax] me
// tEnter = entry time, normal = us face ka normal (motion ke against)
bool slab2D(const Vec2& origin, const Vec2& delta, const Vec2& boxMin, const Vec2& boxMax,
            float& tEnter, Vec2& normal)
{
    float tMin = 0.0f;
    float tMax = 1.0f;
    Vec2 hitNormal(0.0f, 0.0f);

    const float o[2] = {origin.x, origin.y};
    const float d[2] = {delta.x, delta.y};
    const float lo[2] = {boxMin.x, boxMin.y};
    const float hi[2] = {boxMax.x, boxMax.y};

    for (int axis = 0; axis < 2; ++axis) {
        if (std::fabs(d[axis]) < kEps) {
            if (o[axis] < lo[axis] || o[axis] > hi[axis]) { return false; }
            continue;
        }
        float t1 = (lo[axis] - o[axis]) / d[axis];
        float t2 = (hi[axis] - o[axis]) / d[axis];
        float sign = 1.0f;
        if (t1 > t2) {
            std::swap(t1, t2);
            sign = -1.0f;
        }
        if (t1 > tMin) {
            tMin = t1;
            hitNormal = axis == 0 ? Vec2(sign, 0.0f) : Vec2(0.0f, sign);
        } else if (t1 == tMin && hitNormal.x == 0.0f && hitNormal.y == 0.0f) {
            // t = 0 par hi touch ho rahe hain (t1 == tMin == 0) — phir bhi normal
            // chahiye, warna caller ko separation direction nahi milti
            hitNormal = axis == 0 ? Vec2(sign, 0.0f) : Vec2(0.0f, sign);
        }
        if (t2 < tMax) { tMax = t2; }
        if (tMin > tMax) { return false; }
    }

    if (tMin > 1.0f) { return false; }
    // koi axis constrain hi nahi hua (delta zero / andar hi andar) -> motion ke
    // ulta direction fallback
    if (hitNormal.x == 0.0f && hitNormal.y == 0.0f) {
        hitNormal = -delta.normalized();
    }
    tEnter = tMin;
    normal = hitNormal;
    return true;
}

} // namespace

// ============================================================
//  Physics:: free functions
// ============================================================

namespace Physics {

bool circleCircle(const Vec2& centerA, float radiusA,
                  const Vec2& centerB, float radiusB, Contact& out)
{
    const Vec2 delta = centerB - centerA;
    const float sum = radiusA + radiusB;
    const float distSquared = delta.lengthSquared();
    if (distSquared >= sum * sum) { return false; }

    const float dist = std::sqrt(distSquared);
    out.normal = dist > kEps ? delta / dist : Vec2(1.0f, 0.0f);   // A -> B
    out.penetration = sum - dist;
    out.point = centerA + out.normal * (radiusA - out.penetration * 0.5f);
    return true;
}

bool circleBox(const Vec2& circleCenter, float radius,
               const Vec2& boxCenter, const Vec2& boxHalfExtents, Contact& out)
{
    const Vec2 local = circleCenter - boxCenter;
    const Vec2 closest(clampValue(local.x, -boxHalfExtents.x, boxHalfExtents.x),
                       clampValue(local.y, -boxHalfExtents.y, boxHalfExtents.y));
    const Vec2 delta = local - closest;      // box -> circle
    const float distSquared = delta.lengthSquared();
    if (distSquared >= radius * radius) { return false; }

    const float dist = std::sqrt(distSquared);
    Vec2 outward;    // box -> circle
    if (dist > kEps) {
        outward = delta / dist;
        out.penetration = radius - dist;
        out.point = boxCenter + closest;
    } else {
        // circle ka center box ke andar hai — sabse nazdeek wale face se bahar
        const float dx = boxHalfExtents.x - std::fabs(local.x);
        const float dy = boxHalfExtents.y - std::fabs(local.y);
        if (dx < dy) {
            outward = Vec2(local.x >= 0.0f ? 1.0f : -1.0f, 0.0f);
            out.penetration = radius + dx;
        } else {
            outward = Vec2(0.0f, local.y >= 0.0f ? 1.0f : -1.0f);
            out.penetration = radius + dy;
        }
        out.point = circleCenter + outward * radius;
    }

    out.normal = -outward;   // circle -> box (A -> B)
    return true;
}

bool boxBox(const Vec2& centerA, const Vec2& halfA,
            const Vec2& centerB, const Vec2& halfB, Contact& out)
{
    const float dx = centerB.x - centerA.x;
    const float overlapX = (halfA.x + halfB.x) - std::fabs(dx);
    if (overlapX <= 0.0f) { return false; }

    const float dy = centerB.y - centerA.y;
    const float overlapY = (halfA.y + halfB.y) - std::fabs(dy);
    if (overlapY <= 0.0f) { return false; }

    if (overlapX < overlapY) {
        out.normal = Vec2(dx >= 0.0f ? 1.0f : -1.0f, 0.0f);
        out.penetration = overlapX;
        const float lowY = std::max(centerA.y - halfA.y, centerB.y - halfB.y);
        const float highY = std::min(centerA.y + halfA.y, centerB.y + halfB.y);
        out.point = Vec2(centerA.x + out.normal.x * halfA.x, (lowY + highY) * 0.5f);
    } else {
        out.normal = Vec2(0.0f, dy >= 0.0f ? 1.0f : -1.0f);
        out.penetration = overlapY;
        const float lowX = std::max(centerA.x - halfA.x, centerB.x - halfB.x);
        const float highX = std::min(centerA.x + halfA.x, centerB.x + halfB.x);
        out.point = Vec2((lowX + highX) * 0.5f, centerA.y + out.normal.y * halfA.y);
    }
    return true;
}

SweepHit sweepCircleCircle(const Vec2& centerA, float radiusA, const Vec2& velocityA,
                           const Vec2& centerB, float radiusB, const Vec2& velocityB, float dt)
{
    SweepHit result;
    const Vec2 toB = centerB - centerA;
    const float sum = radiusA + radiusB;

    if (toB.lengthSquared() <= sum * sum) {      // pehle se takra rahe hain
        result.hit = true;
        result.time = 0.0f;
        result.normal = toB.lengthSquared() > kEps ? toB.normalized() : Vec2(1.0f, 0.0f);
        return result;
    }

    const Vec2 delta = (velocityA - velocityB) * dt;
    const float a = delta.dot(delta);
    if (a <= kEps) { return result; }

    const float b = toB.dot(delta);
    const float c = toB.dot(toB) - sum * sum;
    const float discriminant = b * b - a * c;
    if (discriminant < 0.0f) { return result; }

    const float t = (b - std::sqrt(discriminant)) / a;
    if (t < 0.0f || t > 1.0f) { return result; }

    result.hit = true;
    result.time = t;
    const Vec2 atImpact = toB - delta * t;
    result.normal = atImpact.lengthSquared() > kEps ? atImpact.normalized() : Vec2(1.0f, 0.0f);
    return result;
}

SweepHit sweepBoxBox(const Vec2& centerA, const Vec2& halfA, const Vec2& velocityA,
                     const Vec2& centerB, const Vec2& halfB, const Vec2& velocityB, float dt)
{
    SweepHit result;

    Contact overlap;
    if (boxBox(centerA, halfA, centerB, halfB, overlap)) {
        result.hit = true;
        result.time = 0.0f;
        result.normal = overlap.normal;
        return result;
    }

    const Vec2 extents = halfA + halfB;
    const Vec2 boxMin = centerB - extents;
    const Vec2 boxMax = centerB + extents;
    const Vec2 delta = (velocityA - velocityB) * dt;

    float tEnter = 0.0f;
    Vec2 normal;
    if (!slab2D(centerA, delta, boxMin, boxMax, tEnter, normal)) { return result; }

    result.hit = true;
    result.time = tEnter;
    result.normal = normal;
    return result;
}

SweepHit sweepCircleBox(const Vec2& circleCenter, float radius, const Vec2& circleVelocity,
                        const Vec2& boxCenter, const Vec2& boxHalfExtents, const Vec2& boxVelocity,
                        float dt)
{
    SweepHit result;

    Contact overlap;
    if (circleBox(circleCenter, radius, boxCenter, boxHalfExtents, overlap)) {
        result.hit = true;
        result.time = 0.0f;
        result.normal = overlap.normal;
        return result;
    }

    const Vec2 delta = (circleVelocity - boxVelocity) * dt;
    float bestTime = 2.0f;
    Vec2 bestNormal;

    // 1) side strips: box ko x me radius se bada karo
    {
        const Vec2 ext(boxHalfExtents.x + radius, boxHalfExtents.y);
        float t = 0.0f;
        Vec2 normal;
        if (slab2D(circleCenter, delta, boxCenter - ext, boxCenter + ext, t, normal) && t < bestTime) {
            bestTime = t;
            bestNormal = normal;
        }
    }
    // 2) top / bottom strips: box ko y me radius se bada karo
    {
        const Vec2 ext(boxHalfExtents.x, boxHalfExtents.y + radius);
        float t = 0.0f;
        Vec2 normal;
        if (slab2D(circleCenter, delta, boxCenter - ext, boxCenter + ext, t, normal) && t < bestTime) {
            bestTime = t;
            bestNormal = normal;
        }
    }
    // 3) chaaron corners par radius wale circle
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            const Vec2 corner(boxCenter.x + static_cast<float>(sx) * boxHalfExtents.x,
                              boxCenter.y + static_cast<float>(sy) * boxHalfExtents.y);
            const Vec2 toCorner = corner - circleCenter;
            const float a = delta.dot(delta);
            if (a <= kEps) { continue; }
            const float b = toCorner.dot(delta);
            const float c = toCorner.dot(toCorner) - radius * radius;
            const float discriminant = b * b - a * c;
            if (discriminant < 0.0f) { continue; }
            const float t = (b - std::sqrt(discriminant)) / a;
            if (t < 0.0f || t > 1.0f || t >= bestTime) { continue; }
            const Vec2 atImpact = toCorner - delta * t;
            bestTime = t;
            bestNormal = atImpact.lengthSquared() > kEps ? atImpact.normalized() : Vec2(1.0f, 0.0f);
        }
    }

    if (bestTime > 1.0f) { return result; }
    result.hit = true;
    result.time = bestTime;
    result.normal = bestNormal;
    return result;
}

} // namespace Physics

// ============================================================
//  Body
// ============================================================

float Body::area() const
{
    if (shape == Shape::Circle) { return 3.14159265f * radius * radius; }
    return 4.0f * halfExtents.x * halfExtents.y;
}

bool Body::contains(const Vec2& point) const
{
    const Vec2 delta = point - position;
    if (shape == Shape::Circle) { return delta.lengthSquared() <= radius * radius; }
    return std::fabs(delta.x) <= halfExtents.x && std::fabs(delta.y) <= halfExtents.y;
}

// ============================================================
//  PhysicsWorld
// ============================================================

Body& PhysicsWorld::add(Body body)
{
    bodies_.push_back(std::move(body));
    return bodies_.back();
}

Body& PhysicsWorld::addCircle(const Vec2& position, float radius, float mass)
{
    Body body;
    body.shape = Shape::Circle;
    body.position = position;
    body.radius = radius;
    body.mass = mass;
    return add(body);
}

Body& PhysicsWorld::addBox(const Vec2& position, const Vec2& halfExtents, float mass)
{
    Body body;
    body.shape = Shape::Box;
    body.position = position;
    body.halfExtents = halfExtents;
    body.mass = mass;
    return add(body);
}

Body& PhysicsWorld::addStaticCircle(const Vec2& position, float radius)
{
    return addCircle(position, radius, 0.0f);
}

Body& PhysicsWorld::addStaticBox(const Vec2& position, const Vec2& halfExtents)
{
    return addBox(position, halfExtents, 0.0f);
}

void PhysicsWorld::clear()
{
    bodies_.clear();
    contacts_.clear();
}

// ek step me itne se zyada sub-steps nahi (bahut tez body par bhi sasta rahe)
int PhysicsWorld::subStepCount(float dt) const
{
    const int kMaxSubSteps = 64;
    if (bodies_.empty()) { return 1; }

    // sabse tez body ek step me kitna hilta hai
    float maxDisplacement = 0.0f;
    for (const Body& body : bodies_) {
        if (body.isStatic()) { continue; }
        const Vec2 acceleration = gravity + body.force * body.inverseMass();
        const Vec2 velocity = body.velocity + acceleration * dt;
        const float displacement = velocity.length() * dt;
        if (displacement > maxDisplacement) { maxDisplacement = displacement; }
    }

    // sabse patli cheez (aadhi motai) — isse chhota move karna safe hai
    float minFeature = 0.0f;
    for (const Body& body : bodies_) {
        const float feature = body.shape == Shape::Circle
                                  ? body.radius
                                  : std::min(body.halfExtents.x, body.halfExtents.y);
        if (!(feature > 0.0f)) { continue; }
        if (minFeature <= 0.0f || feature < minFeature) { minFeature = feature; }
    }

    if (minFeature <= 0.0f || !(maxDisplacement > 0.0f)) { return 1; }

    const float ratio = maxDisplacement / (minFeature * 0.5f);
    if (!(ratio > 1.0f)) { return 1; }
    if (!(ratio < static_cast<float>(kMaxSubSteps))) { return kMaxSubSteps; }
    return static_cast<int>(std::ceil(ratio));
}

void PhysicsWorld::step(float dt)
{
    if (dt <= 0.0f) { return; }

    // ---- sub-stepping ----
    // discrete overlap-only detect fast body ko patli cheez ke paar se nikal
    // deta hai (tunnelling). Ek step ko itne chhote hisson me todo ki har hisse
    // me displacement sabse patli cheez ki aadhi motai se kam ho.
    const int subSteps = subStepCount(dt);
    const float subDt = dt / static_cast<float>(subSteps);
    for (int s = 0; s < subSteps; ++s) {
        // damping sirf pehle sub-step me, poore dt ke hisaab se — isse ek step ka
        // result bilkul waisa hi rehta hai jaisa bina sub-stepping ke tha
        stepOnce(subDt, s == 0 ? dt : 0.0f);
    }
}

void PhysicsWorld::stepOnce(float dt, float dampingDt)
{
    // ---- 1. integrate ----
    for (Body& body : bodies_) {
        if (body.isStatic()) {
            body.force = Vec2::zero();
            continue;
        }
        const Vec2 acceleration = gravity + body.force * body.inverseMass();
        body.velocity += acceleration * dt;
        if (dampingDt > 0.0f && body.linearDamping > 0.0f) {
            body.velocity = body.velocity / (1.0f + body.linearDamping * dampingDt);
        }
        body.position += body.velocity * dt;
        body.force = Vec2::zero();
    }

    // ---- 2. detect ----
    contacts_.clear();
    const std::size_t count = bodies_.size();
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = i + 1; j < count; ++j) {
            const Body& a = bodies_[i];
            const Body& b = bodies_[j];
            if (a.isStatic() && b.isStatic()) { continue; }

            Contact contact;
            contact.a = static_cast<int>(i);
            contact.b = static_cast<int>(j);

            bool hit = false;
            if (a.shape == Shape::Circle && b.shape == Shape::Circle) {
                hit = Physics::circleCircle(a.position, a.radius, b.position, b.radius, contact);
            } else if (a.shape == Shape::Circle && b.shape == Shape::Box) {
                hit = Physics::circleBox(a.position, a.radius, b.position, b.halfExtents, contact);
            } else if (a.shape == Shape::Box && b.shape == Shape::Circle) {
                hit = Physics::circleBox(b.position, b.radius, a.position, a.halfExtents, contact);
                if (hit) { contact.normal = -contact.normal; }   // circle -> box tha, ab box -> circle
            } else {
                hit = Physics::boxBox(a.position, a.halfExtents, b.position, b.halfExtents, contact);
            }

            if (hit) { contacts_.push_back(contact); }
        }
    }

    // ---- 3. resolve ----
    for (Contact& contact : contacts_) { resolveContact(contact); }
}

void PhysicsWorld::resolveContact(Contact& contact)
{
    Body& a = bodies_[static_cast<std::size_t>(contact.a)];
    Body& b = bodies_[static_cast<std::size_t>(contact.b)];

    const float invA = a.inverseMass();
    const float invB = b.inverseMass();
    const float invSum = invA + invB;
    if (invSum <= 0.0f) { return; }

    // ---- position correction (overlap se bahar) ----
    const float overlap = contact.penetration - penetrationSlop;
    if (overlap > 0.0f) {
        const float correction = overlap * positionCorrection / invSum;
        a.position -= contact.normal * (correction * invA);
        b.position += contact.normal * (correction * invB);
    }

    // ---- normal impulse ----
    const Vec2 relativeVelocity = b.velocity - a.velocity;
    const float velocityAlongNormal = relativeVelocity.dot(contact.normal);
    if (velocityAlongNormal > 0.0f) { return; }    // alag ho rahe hain

    const float restitution = std::min(a.restitution, b.restitution);
    const float j = -(1.0f + restitution) * velocityAlongNormal / invSum;
    const Vec2 impulse = contact.normal * j;
    a.velocity -= impulse * invA;
    b.velocity += impulse * invB;

    // ---- friction impulse ----
    Vec2 tangent = relativeVelocity - contact.normal * velocityAlongNormal;
    const float tangentLength = tangent.length();
    if (tangentLength <= kEps) { return; }

    tangent = tangent / tangentLength;
    float jt = -relativeVelocity.dot(tangent) / invSum;
    const float friction = std::sqrt(a.friction * b.friction);
    const float maxFriction = j * friction;
    if (std::fabs(jt) > maxFriction) {
        jt = jt > 0.0f ? maxFriction : -maxFriction;
    }
    const Vec2 frictionImpulse = tangent * jt;
    a.velocity -= frictionImpulse * invA;
    b.velocity += frictionImpulse * invB;
}

bool PhysicsWorld::raycast(const Vec2& origin, const Vec2& direction, float maxDistance,
                           RaycastHit& hit) const
{
    hit = RaycastHit{};
    const float length = direction.length();
    if (length <= kEps || maxDistance < 0.0f) { return false; }

    const Vec2 dir = direction / length;
    float best = maxDistance;
    bool found = false;

    for (std::size_t i = 0; i < bodies_.size(); ++i) {
        const Body& body = bodies_[i];
        float t = 0.0f;
        Vec2 normal;
        bool got = false;

        if (body.shape == Shape::Circle) {
            const Vec2 toCenter = body.position - origin;
            const float projection = toCenter.dot(dir);
            const float distanceSquared = toCenter.lengthSquared() - projection * projection;
            const float radiusSquared = body.radius * body.radius;
            if (distanceSquared > radiusSquared) { continue; }

            const float halfChord = std::sqrt(radiusSquared - distanceSquared);
            const float t0 = projection - halfChord;
            const float t1 = projection + halfChord;
            if (t1 < 0.0f) { continue; }

            if (t0 >= 0.0f) {
                t = t0;
                const Vec2 atHit = origin + dir * t;
                normal = (atHit - body.position).normalized();
            } else {
                t = 0.0f;                  // origin circle ke andar
                normal = -dir;
            }
            got = true;
        } else {
            const Vec2 boxMin = body.position - body.halfExtents;
            const Vec2 boxMax = body.position + body.halfExtents;

            if (origin.x >= boxMin.x && origin.x <= boxMax.x
                && origin.y >= boxMin.y && origin.y <= boxMax.y) {
                t = 0.0f;
                normal = -dir;
                got = true;
            } else {
                float tMin = 0.0f;
                float tMax = maxDistance;
                Vec2 hitNormal(0.0f, 0.0f);
                bool miss = false;

                for (int axis = 0; axis < 2 && !miss; ++axis) {
                    const float o = axis == 0 ? origin.x : origin.y;
                    const float d = axis == 0 ? dir.x : dir.y;
                    const float lo = axis == 0 ? boxMin.x : boxMin.y;
                    const float hi = axis == 0 ? boxMax.x : boxMax.y;

                    if (std::fabs(d) < kEps) {
                        if (o < lo || o > hi) { miss = true; }
                        continue;
                    }
                    float t1 = (lo - o) / d;
                    float t2 = (hi - o) / d;
                    float sign = 1.0f;
                    if (t1 > t2) { std::swap(t1, t2); sign = -1.0f; }
                    if (t1 > tMin) {
                        tMin = t1;
                        hitNormal = axis == 0 ? Vec2(-sign, 0.0f) : Vec2(0.0f, -sign);
                    }
                    if (t2 < tMax) { tMax = t2; }
                    if (tMin > tMax) { miss = true; }
                }

                if (!miss && tMin <= maxDistance) {
                    t = tMin;
                    normal = hitNormal;
                    got = true;
                }
            }
        }

        if (got && t <= best) {
            best = t;
            found = true;
            hit.hit = true;
            hit.body = static_cast<int>(i);
            hit.distance = t;
            hit.point = origin + dir * t;
            hit.normal = normal;
        }
    }

    if (!found) { hit = RaycastHit{}; }
    return found;
}

} // namespace nova
