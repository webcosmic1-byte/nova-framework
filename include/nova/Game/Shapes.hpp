#pragma once

#include <string>

#include <nova/Game/Quaternion.hpp>
#include <nova/Game/Vec3.hpp>

namespace nova {

struct AABB;
struct Sphere;
struct Plane;
struct Ray;
struct OBB;

// ============================================================
//  nova::Sphere — center + radius
// ============================================================
struct Sphere {
    Vec3 center;
    float radius = 0.0f;

    Sphere() = default;
    Sphere(const Vec3& centerValue, float radiusValue) : center(centerValue), radius(radiusValue) {}

    float volume() const;
    float surfaceArea() const;

    bool contains(const Vec3& point) const;
    bool contains(const Sphere& other) const;
    bool intersects(const Sphere& other) const;
    bool intersects(const AABB& box) const;
    bool intersects(const Ray& ray, float* hitDistance = nullptr) const;

    Vec3 closestPoint(const Vec3& point) const;
    bool approxEquals(const Sphere& other, float epsilon = 1e-5f) const;
    std::string toString() const;
};

// ============================================================
//  nova::AABB — axis-aligned bounding box (min / max corner)
// ============================================================
struct AABB {
    Vec3 min;
    Vec3 max;

    AABB() = default;
    AABB(const Vec3& minCorner, const Vec3& maxCorner) : min(minCorner), max(maxCorner) {}

    static AABB fromCenterSize(const Vec3& center, const Vec3& size);
    static AABB fromPoints(const Vec3& a, const Vec3& b);

    Vec3 center() const;
    Vec3 size() const;
    Vec3 halfSize() const;
    float volume() const;
    float surfaceArea() const;
    bool isValid() const;

    bool contains(const Vec3& point) const;
    bool contains(const AABB& other) const;
    bool intersects(const AABB& other) const;
    bool intersects(const Sphere& sphere) const;
    bool intersects(const Ray& ray, float* hitDistance = nullptr) const;

    Vec3 closestPoint(const Vec3& point) const;

    void expand(const Vec3& point);       // point ko box me include karo
    void expand(const AABB& other);       // dusre box ko include karo
    AABB expanded(float amount) const;    // har side amount se bada
    AABB merged(const AABB& other) const;

    bool approxEquals(const AABB& other, float epsilon = 1e-5f) const;
    std::string toString() const;
};

// ============================================================
//  nova::Plane — normal + distance (n . p + distance = 0)
// ============================================================
struct Plane {
    Vec3 normal = Vec3(0.0f, 1.0f, 0.0f);
    float distance = 0.0f;

    Plane() = default;
    Plane(const Vec3& normalValue, float distanceValue) : normal(normalValue), distance(distanceValue) {}

    static Plane fromPointNormal(const Vec3& point, const Vec3& normal);
    static Plane fromPoints(const Vec3& a, const Vec3& b, const Vec3& c);

    float signedDistance(const Vec3& point) const;
    Vec3 projectPoint(const Vec3& point) const;
    Vec3 closestPoint(const Vec3& point) const;
    Plane flipped() const;

    bool intersects(const Sphere& sphere) const;
    bool intersects(const AABB& box) const;
    bool intersects(const Ray& ray, float* hitDistance = nullptr) const;

    bool approxEquals(const Plane& other, float epsilon = 1e-5f) const;
    std::string toString() const;
};

// ============================================================
//  nova::Ray — origin + direction (direction unit ban jaata hai)
// ============================================================
struct Ray {
    Vec3 origin;
    Vec3 direction = Vec3(0.0f, 0.0f, -1.0f);

    Ray() = default;
    Ray(const Vec3& originValue, const Vec3& directionValue);

    bool isValid() const;
    Vec3 pointAt(float distance) const;

    bool intersects(const Sphere& sphere, float* hitDistance = nullptr) const;
    bool intersects(const AABB& box, float* hitDistance = nullptr) const;
    bool intersects(const Plane& plane, float* hitDistance = nullptr) const;
    bool intersects(const OBB& box, float* hitDistance = nullptr) const;

    bool approxEquals(const Ray& other, float epsilon = 1e-5f) const;
    std::string toString() const;
};

// ============================================================
//  nova::OBB — oriented bounding box (center + half extents + rotation)
// ============================================================
struct OBB {
    Vec3 center;
    Vec3 halfExtents = Vec3(0.5f, 0.5f, 0.5f);
    Quaternion orientation;

    OBB() = default;
    OBB(const Vec3& centerValue, const Vec3& halfExtentsValue,
        const Quaternion& orientationValue = Quaternion())
        : center(centerValue), halfExtents(halfExtentsValue), orientation(orientationValue) {}

    static OBB fromAABB(const AABB& box, const Quaternion& orientationValue = Quaternion());

    Vec3 axis(int index) const;      // world space unit axis (0 = x, 1 = y, 2 = z)
    float volume() const;
    float surfaceArea() const;

    bool contains(const Vec3& point) const;
    bool intersects(const Sphere& sphere) const;
    bool intersects(const AABB& box) const;
    bool intersects(const OBB& other) const;
    bool intersects(const Ray& ray, float* hitDistance = nullptr) const;

    Vec3 closestPoint(const Vec3& point) const;
    AABB toAABB() const;

    bool approxEquals(const OBB& other, float epsilon = 1e-5f) const;
    std::string toString() const;
};

} // namespace nova
