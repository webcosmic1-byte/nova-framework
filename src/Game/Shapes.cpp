// ============================================================
//  nova::Sphere / AABB / Plane / Ray / OBB — collision math
// ============================================================

#include <nova/Game/Shapes.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>

namespace nova {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kEpsilon = 1e-9f;
constexpr float kBig = std::numeric_limits<float>::max();

// ---- ray vs axis-aligned slab box (local space) ----
bool raySlab(const Vec3& origin, const Vec3& direction, const Vec3& halfExtents, float& hit)
{
    float tmin = -kBig;
    float tmax = kBig;
    for (int axis = 0; axis < 3; ++axis) {
        const float o = origin[axis];
        const float d = direction[axis];
        const float h = halfExtents[axis];
        if (std::fabs(d) < kEpsilon) {
            if (std::fabs(o) > h) { return false; }
            continue;
        }
        float t1 = (-h - o) / d;
        float t2 = (h - o) / d;
        if (t1 > t2) { std::swap(t1, t2); }
        if (t1 > tmin) { tmin = t1; }
        if (t2 < tmax) { tmax = t2; }
        if (tmin > tmax) { return false; }
    }
    if (tmax < 0.0f) { return false; }
    hit = tmin >= 0.0f ? tmin : 0.0f;
    return true;
}

// ---- separating axis test: ek axis par dono OBB alag hain? ----
bool separatedOnAxis(const Vec3& axis, const Vec3& delta,
                     const Vec3 aAxes[3], const Vec3& aExtents,
                     const Vec3 bAxes[3], const Vec3& bExtents)
{
    if (axis.lengthSquared() < 1e-12f) { return false; }   // degenerate axis -> skip

    float radiusA = 0.0f;
    float radiusB = 0.0f;
    for (int i = 0; i < 3; ++i) {
        radiusA += aExtents[i] * std::fabs(aAxes[i].dot(axis));
        radiusB += bExtents[i] * std::fabs(bAxes[i].dot(axis));
    }
    return std::fabs(delta.dot(axis)) > radiusA + radiusB;
}

bool obbObb(const Vec3& centerA, const Vec3 aAxes[3], const Vec3& extentsA,
            const Vec3& centerB, const Vec3 bAxes[3], const Vec3& extentsB)
{
    const Vec3 delta = centerB - centerA;
    for (int i = 0; i < 3; ++i) {
        if (separatedOnAxis(aAxes[i], delta, aAxes, extentsA, bAxes, extentsB)) { return false; }
        if (separatedOnAxis(bAxes[i], delta, aAxes, extentsA, bAxes, extentsB)) { return false; }
    }
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            const Vec3 axis = aAxes[i].cross(bAxes[j]);
            if (separatedOnAxis(axis, delta, aAxes, extentsA, bAxes, extentsB)) { return false; }
        }
    }
    return true;
}

std::string sphereText(const Vec3& center, float radius)
{
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "Sphere{ center=%s, radius=%.4g }",
                  center.toString().c_str(), static_cast<double>(radius));
    return std::string(buffer);
}

} // namespace

// ============================================================
//  Sphere
// ============================================================

float Sphere::volume() const { return (4.0f / 3.0f) * kPi * radius * radius * radius; }

float Sphere::surfaceArea() const { return 4.0f * kPi * radius * radius; }

bool Sphere::contains(const Vec3& point) const
{
    return center.distanceSquared(point) <= radius * radius;
}

bool Sphere::contains(const Sphere& other) const
{
    return center.distance(other.center) + other.radius <= radius;
}

bool Sphere::intersects(const Sphere& other) const
{
    const float sum = radius + other.radius;
    return center.distanceSquared(other.center) <= sum * sum;
}

bool Sphere::intersects(const AABB& box) const
{
    return center.distanceSquared(box.closestPoint(center)) <= radius * radius;
}

bool Sphere::intersects(const Ray& ray, float* hitDistance) const
{
    if (!ray.isValid()) { return false; }
    const Vec3 toCenter = ray.origin - center;
    const float b = toCenter.dot(ray.direction);
    const float c = toCenter.dot(toCenter) - radius * radius;
    const float discriminant = b * b - c;
    if (discriminant < 0.0f) { return false; }

    const float root = std::sqrt(discriminant);
    float t = -b - root;
    if (t < 0.0f) { t = -b + root; }   // origin sphere ke andar ho sakta hai
    if (t < 0.0f) { return false; }
    if (hitDistance != nullptr) { *hitDistance = t; }
    return true;
}

Vec3 Sphere::closestPoint(const Vec3& point) const
{
    const Vec3 offset = point - center;
    if (offset.lengthSquared() <= 1e-12f) { return center + Vec3(0.0f, 0.0f, radius); }
    return center + offset.normalized() * radius;
}

bool Sphere::approxEquals(const Sphere& other, float epsilon) const
{
    return center.approxEquals(other.center, epsilon) && std::fabs(radius - other.radius) <= epsilon;
}

std::string Sphere::toString() const { return sphereText(center, radius); }

// ============================================================
//  AABB
// ============================================================

AABB AABB::fromCenterSize(const Vec3& center, const Vec3& size)
{
    const Vec3 half = size * 0.5f;
    return AABB(center - half, center + half);
}

AABB AABB::fromPoints(const Vec3& a, const Vec3& b)
{
    return AABB(a.componentMin(b), a.componentMax(b));
}

Vec3 AABB::center() const { return (min + max) * 0.5f; }
Vec3 AABB::size() const { return max - min; }
Vec3 AABB::halfSize() const { return size() * 0.5f; }

float AABB::volume() const
{
    if (!isValid()) { return 0.0f; }
    const Vec3 s = size();
    return s.x * s.y * s.z;
}

float AABB::surfaceArea() const
{
    if (!isValid()) { return 0.0f; }
    const Vec3 s = size();
    return 2.0f * (s.x * s.y + s.y * s.z + s.z * s.x);
}

bool AABB::isValid() const
{
    return min.x <= max.x && min.y <= max.y && min.z <= max.z;
}

bool AABB::contains(const Vec3& point) const
{
    return point.x >= min.x && point.x <= max.x
        && point.y >= min.y && point.y <= max.y
        && point.z >= min.z && point.z <= max.z;
}

bool AABB::contains(const AABB& other) const
{
    return other.min.x >= min.x && other.min.y >= min.y && other.min.z >= min.z
        && other.max.x <= max.x && other.max.y <= max.y && other.max.z <= max.z;
}

bool AABB::intersects(const AABB& other) const
{
    return min.x <= other.max.x && max.x >= other.min.x
        && min.y <= other.max.y && max.y >= other.min.y
        && min.z <= other.max.z && max.z >= other.min.z;
}

bool AABB::intersects(const Sphere& sphere) const
{
    return sphere.intersects(*this);
}

bool AABB::intersects(const Ray& ray, float* hitDistance) const
{
    if (!ray.isValid()) { return false; }
    float hit = 0.0f;
    // slab test center ke around karta hai, isliye origin ko center se shift karo
    if (!raySlab(ray.origin - center(), ray.direction, halfSize(), hit)) { return false; }
    if (hitDistance != nullptr) { *hitDistance = hit; }
    return true;
}

Vec3 AABB::closestPoint(const Vec3& point) const
{
    auto clampAxis = [](float value, float low, float high) {
        if (value < low) { return low; }
        if (value > high) { return high; }
        return value;
    };
    return Vec3(clampAxis(point.x, min.x, max.x),
                clampAxis(point.y, min.y, max.y),
                clampAxis(point.z, min.z, max.z));
}

void AABB::expand(const Vec3& point)
{
    min = min.componentMin(point);
    max = max.componentMax(point);
}

void AABB::expand(const AABB& other)
{
    expand(other.min);
    expand(other.max);
}

AABB AABB::expanded(float amount) const
{
    const Vec3 grow(amount, amount, amount);
    return AABB(min - grow, max + grow);
}

AABB AABB::merged(const AABB& other) const
{
    return AABB(min.componentMin(other.min), max.componentMax(other.max));
}

bool AABB::approxEquals(const AABB& other, float epsilon) const
{
    return min.approxEquals(other.min, epsilon) && max.approxEquals(other.max, epsilon);
}

std::string AABB::toString() const
{
    return "AABB{ min=" + min.toString() + ", max=" + max.toString() + " }";
}

// ============================================================
//  Plane
// ============================================================

Plane Plane::fromPointNormal(const Vec3& point, const Vec3& normal)
{
    const Vec3 unit = normal.normalized();
    if (unit.isZero(1e-12f)) { return Plane(); }
    return Plane(unit, -unit.dot(point));
}

Plane Plane::fromPoints(const Vec3& a, const Vec3& b, const Vec3& c)
{
    const Vec3 normal = (b - a).cross(c - a);
    if (normal.lengthSquared() <= 1e-12f) { return Plane(); }   // collinear points
    const Vec3 unit = normal.normalized();
    return Plane(unit, -unit.dot(a));
}

float Plane::signedDistance(const Vec3& point) const
{
    return normal.dot(point) + distance;
}

Vec3 Plane::projectPoint(const Vec3& point) const
{
    return point - normal * signedDistance(point);
}

Vec3 Plane::closestPoint(const Vec3& point) const { return projectPoint(point); }

Plane Plane::flipped() const { return Plane(-normal, -distance); }

bool Plane::intersects(const Sphere& sphere) const
{
    return std::fabs(signedDistance(sphere.center)) <= sphere.radius;
}

bool Plane::intersects(const AABB& box) const
{
    const Vec3 center = box.center();
    const Vec3 half = box.halfSize();
    const float radius = std::fabs(normal.x) * half.x + std::fabs(normal.y) * half.y
                       + std::fabs(normal.z) * half.z;
    return std::fabs(signedDistance(center)) <= radius;
}

bool Plane::intersects(const Ray& ray, float* hitDistance) const
{
    const float denominator = normal.dot(ray.direction);
    if (std::fabs(denominator) < kEpsilon) { return false; }   // ray plane ke parallel
    const float t = -signedDistance(ray.origin) / denominator;
    if (t < 0.0f) { return false; }
    if (hitDistance != nullptr) { *hitDistance = t; }
    return true;
}

bool Plane::approxEquals(const Plane& other, float epsilon) const
{
    return normal.approxEquals(other.normal, epsilon) && std::fabs(distance - other.distance) <= epsilon;
}

std::string Plane::toString() const
{
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "Plane{ normal=%s, distance=%.4g }",
                  normal.toString().c_str(), static_cast<double>(distance));
    return std::string(buffer);
}

// ============================================================
//  Ray
// ============================================================

Ray::Ray(const Vec3& originValue, const Vec3& directionValue)
    : origin(originValue), direction(directionValue)
{
    if (!direction.normalize()) { direction = Vec3::zero(); }
}

bool Ray::isValid() const { return !direction.isZero(1e-12f); }

Vec3 Ray::pointAt(float distance) const { return origin + direction * distance; }

bool Ray::intersects(const Sphere& sphere, float* hitDistance) const
{
    return sphere.intersects(*this, hitDistance);
}

bool Ray::intersects(const AABB& box, float* hitDistance) const
{
    return box.intersects(*this, hitDistance);
}

bool Ray::intersects(const Plane& plane, float* hitDistance) const
{
    return plane.intersects(*this, hitDistance);
}

bool Ray::intersects(const OBB& box, float* hitDistance) const
{
    return box.intersects(*this, hitDistance);
}

bool Ray::approxEquals(const Ray& other, float epsilon) const
{
    return origin.approxEquals(other.origin, epsilon)
        && direction.approxEquals(other.direction, epsilon);
}

std::string Ray::toString() const
{
    return "Ray{ origin=" + origin.toString() + ", direction=" + direction.toString() + " }";
}

// ============================================================
//  OBB
// ============================================================

OBB OBB::fromAABB(const AABB& box, const Quaternion& orientationValue)
{
    return OBB(box.center(), box.halfSize(), orientationValue);
}

Vec3 OBB::axis(int index) const
{
    if (index == 0) { return orientation.rotate(Vec3::right()); }
    if (index == 1) { return orientation.rotate(Vec3::up()); }
    return orientation.rotate(Vec3(0.0f, 0.0f, 1.0f));
}

float OBB::volume() const { return 8.0f * halfExtents.x * halfExtents.y * halfExtents.z; }

float OBB::surfaceArea() const
{
    return 8.0f * (halfExtents.x * halfExtents.y + halfExtents.y * halfExtents.z
                 + halfExtents.z * halfExtents.x);
}

bool OBB::contains(const Vec3& point) const
{
    const Vec3 local = orientation.conjugate().rotate(point - center);
    return std::fabs(local.x) <= halfExtents.x
        && std::fabs(local.y) <= halfExtents.y
        && std::fabs(local.z) <= halfExtents.z;
}

bool OBB::intersects(const Sphere& sphere) const
{
    const Vec3 local = orientation.conjugate().rotate(sphere.center - center);
    const Vec3 clamped(std::max(-halfExtents.x, std::min(halfExtents.x, local.x)),
                       std::max(-halfExtents.y, std::min(halfExtents.y, local.y)),
                       std::max(-halfExtents.z, std::min(halfExtents.z, local.z)));
    return local.distanceSquared(clamped) <= sphere.radius * sphere.radius;
}

bool OBB::intersects(const AABB& box) const
{
    const OBB other = OBB::fromAABB(box);
    return intersects(other);
}

bool OBB::intersects(const OBB& other) const
{
    const Vec3 aAxes[3] = {axis(0), axis(1), axis(2)};
    const Vec3 bAxes[3] = {other.axis(0), other.axis(1), other.axis(2)};
    return obbObb(center, aAxes, halfExtents, other.center, bAxes, other.halfExtents);
}

bool OBB::intersects(const Ray& ray, float* hitDistance) const
{
    if (!ray.isValid()) { return false; }
    const Quaternion inverse = orientation.conjugate();
    const Vec3 localOrigin = inverse.rotate(ray.origin - center);
    const Vec3 localDirection = inverse.rotate(ray.direction);

    float hit = 0.0f;
    if (!raySlab(localOrigin, localDirection, halfExtents, hit)) { return false; }
    if (hitDistance != nullptr) { *hitDistance = hit; }
    return true;
}

Vec3 OBB::closestPoint(const Vec3& point) const
{
    const Vec3 local = orientation.conjugate().rotate(point - center);
    const Vec3 clamped(std::max(-halfExtents.x, std::min(halfExtents.x, local.x)),
                       std::max(-halfExtents.y, std::min(halfExtents.y, local.y)),
                       std::max(-halfExtents.z, std::min(halfExtents.z, local.z)));
    return center + orientation.rotate(clamped);
}

AABB OBB::toAABB() const
{
    const Vec3 extent = axis(0).abs() * halfExtents.x
                      + axis(1).abs() * halfExtents.y
                      + axis(2).abs() * halfExtents.z;
    return AABB(center - extent, center + extent);
}

bool OBB::approxEquals(const OBB& other, float epsilon) const
{
    return center.approxEquals(other.center, epsilon)
        && halfExtents.approxEquals(other.halfExtents, epsilon)
        && orientation.approxEquals(other.orientation, epsilon);
}

std::string OBB::toString() const
{
    return "OBB{ center=" + center.toString() + ", halfExtents=" + halfExtents.toString()
         + ", orientation=" + orientation.toString() + " }";
}

} // namespace nova
