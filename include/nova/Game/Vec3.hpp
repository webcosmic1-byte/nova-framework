#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

namespace nova {

// ============================================================
//  nova::Vec3 — 3D vector (game / graphics math)
//
//  Usage:
//      nova::Vec3 a(1.0f, 2.0f, 3.0f);
//      nova::Vec3 b(4.0f, 5.0f, 6.0f);
//      a.dot(b);          // 32
//      a.cross(b);        // (-3, 6, -3)
//      a.normalized();    // unit vector
//      a.lerp(b, 0.5f);   // (2.5, 3.5, 4.5)
//
//  Right-handed, y up. Sab functions inline hain — koi .cpp nahi.
// ============================================================
struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3() = default;
    Vec3(float xValue, float yValue, float zValue) : x(xValue), y(yValue), z(zValue) {}
    explicit Vec3(float value) : x(value), y(value), z(value) {}

    static Vec3 zero() { return Vec3(0.0f, 0.0f, 0.0f); }
    static Vec3 one() { return Vec3(1.0f, 1.0f, 1.0f); }
    static Vec3 up() { return Vec3(0.0f, 1.0f, 0.0f); }
    static Vec3 down() { return Vec3(0.0f, -1.0f, 0.0f); }
    static Vec3 left() { return Vec3(-1.0f, 0.0f, 0.0f); }
    static Vec3 right() { return Vec3(1.0f, 0.0f, 0.0f); }
    static Vec3 forward() { return Vec3(0.0f, 0.0f, -1.0f); }  // -z (OpenGL style)
    static Vec3 back() { return Vec3(0.0f, 0.0f, 1.0f); }

    // ---- length ----
    float lengthSquared() const { return x * x + y * y + z * z; }
    float length() const { return std::sqrt(lengthSquared()); }

    // ---- products ----
    float dot(const Vec3& other) const { return x * other.x + y * other.y + z * other.z; }
    Vec3 cross(const Vec3& other) const
    {
        return Vec3(y * other.z - z * other.y,
                    z * other.x - x * other.z,
                    x * other.y - y * other.x);
    }

    // ---- normalize ----
    bool normalize();            // false = zero vector (unchanged)
    Vec3 normalized() const;     // zero vector -> zero
    Vec3 clamped(float maxLength) const;
    Vec3 withLength(float newLength) const;

    // ---- mix ----
    Vec3 lerp(const Vec3& to, float t) const;
    Vec3 moveTowards(const Vec3& to, float maxDelta) const;

    // ---- distance / angle ----
    float distanceSquared(const Vec3& other) const;
    float distance(const Vec3& other) const;
    float angleTo(const Vec3& other) const;              // unsigned, 0..pi
    Vec3 projectedOnto(const Vec3& other) const;
    Vec3 reflected(const Vec3& normal) const;            // normal unit hona chahiye
    Vec3 rotatedAround(const Vec3& axis, float radians) const;  // Rodrigues

    // ---- component helpers ----
    Vec3 abs() const { return Vec3(std::fabs(x), std::fabs(y), std::fabs(z)); }
    Vec3 componentMin(const Vec3& other) const;
    Vec3 componentMax(const Vec3& other) const;

    bool isZero(float epsilon = 1e-6f) const;
    bool approxEquals(const Vec3& other, float epsilon = 1e-5f) const;

    // ---- operators ----
    Vec3 operator+(const Vec3& other) const { return Vec3(x + other.x, y + other.y, z + other.z); }
    Vec3 operator-(const Vec3& other) const { return Vec3(x - other.x, y - other.y, z - other.z); }
    Vec3 operator*(float scalar) const { return Vec3(x * scalar, y * scalar, z * scalar); }
    Vec3 operator/(float scalar) const;
    Vec3 operator-() const { return Vec3(-x, -y, -z); }
    // component-wise multiply (scale / colour)
    Vec3 operator*(const Vec3& other) const { return Vec3(x * other.x, y * other.y, z * other.z); }

    Vec3& operator+=(const Vec3& other) { x += other.x; y += other.y; z += other.z; return *this; }
    Vec3& operator-=(const Vec3& other) { x -= other.x; y -= other.y; z -= other.z; return *this; }
    Vec3& operator*=(float scalar) { x *= scalar; y *= scalar; z *= scalar; return *this; }
    Vec3& operator/=(float scalar);

    bool operator==(const Vec3& other) const { return x == other.x && y == other.y && z == other.z; }
    bool operator!=(const Vec3& other) const { return !(*this == other); }

    float& operator[](std::size_t index) { return index == 0 ? x : (index == 1 ? y : z); }
    const float& operator[](std::size_t index) const { return index == 0 ? x : (index == 1 ? y : z); }

    std::string toString() const;
};

inline Vec3 operator*(float scalar, const Vec3& vector) { return vector * scalar; }

inline Vec3& Vec3::operator/=(float scalar)
{
    if (scalar != 0.0f) { x /= scalar; y /= scalar; z /= scalar; }
    return *this;
}

inline Vec3 Vec3::operator/(float scalar) const
{
    Vec3 result(*this);
    result /= scalar;
    return result;
}

inline bool Vec3::normalize()
{
    const float len = length();
    if (len <= 1e-12f) { return false; }
    x /= len;
    y /= len;
    z /= len;
    return true;
}

inline Vec3 Vec3::normalized() const
{
    Vec3 result(*this);
    result.normalize();
    return result;
}

inline Vec3 Vec3::clamped(float maxLength) const
{
    const float len = length();
    if (len > maxLength && len > 0.0f) { return *this * (maxLength / len); }
    return *this;
}

inline Vec3 Vec3::withLength(float newLength) const
{
    const float len = length();
    if (len <= 1e-12f) { return Vec3::zero(); }
    return *this * (newLength / len);
}

inline Vec3 Vec3::lerp(const Vec3& to, float t) const
{
    return Vec3(x + (to.x - x) * t, y + (to.y - y) * t, z + (to.z - z) * t);
}

inline Vec3 Vec3::moveTowards(const Vec3& to, float maxDelta) const
{
    const Vec3 delta = to - *this;
    const float dist = delta.length();
    if (dist <= maxDelta || dist <= 1e-12f) { return to; }
    return *this + delta * (maxDelta / dist);
}

inline float Vec3::distanceSquared(const Vec3& other) const
{
    const float dx = x - other.x;
    const float dy = y - other.y;
    const float dz = z - other.z;
    return dx * dx + dy * dy + dz * dz;
}

inline float Vec3::distance(const Vec3& other) const { return std::sqrt(distanceSquared(other)); }

inline float Vec3::angleTo(const Vec3& other) const
{
    const float lengths = length() * other.length();
    if (lengths <= 1e-12f) { return 0.0f; }
    float c = dot(other) / lengths;
    if (c > 1.0f) { c = 1.0f; }
    if (c < -1.0f) { c = -1.0f; }
    return std::acos(c);
}

inline Vec3 Vec3::projectedOnto(const Vec3& other) const
{
    const float denom = other.lengthSquared();
    if (denom <= 1e-12f) { return Vec3::zero(); }
    return other * (dot(other) / denom);
}

inline Vec3 Vec3::reflected(const Vec3& normal) const
{
    return *this - normal * (2.0f * dot(normal));
}

inline Vec3 Vec3::rotatedAround(const Vec3& axis, float radians) const
{
    const Vec3 unit = axis.normalized();
    if (unit.isZero(1e-12f)) { return *this; }
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    // Rodrigues: v*cos + (axis x v)*sin + axis*(axis . v)*(1 - cos)
    return *this * c + unit.cross(*this) * s + unit * (unit.dot(*this) * (1.0f - c));
}

inline Vec3 Vec3::componentMin(const Vec3& other) const
{
    return Vec3(x < other.x ? x : other.x, y < other.y ? y : other.y, z < other.z ? z : other.z);
}

inline Vec3 Vec3::componentMax(const Vec3& other) const
{
    return Vec3(x > other.x ? x : other.x, y > other.y ? y : other.y, z > other.z ? z : other.z);
}

inline bool Vec3::isZero(float epsilon) const
{
    return std::fabs(x) <= epsilon && std::fabs(y) <= epsilon && std::fabs(z) <= epsilon;
}

inline bool Vec3::approxEquals(const Vec3& other, float epsilon) const
{
    return std::fabs(x - other.x) <= epsilon && std::fabs(y - other.y) <= epsilon
        && std::fabs(z - other.z) <= epsilon;
}

inline std::string Vec3::toString() const
{
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "(%.4g, %.4g, %.4g)",
                  static_cast<double>(x), static_cast<double>(y), static_cast<double>(z));
    return std::string(buffer);
}

} // namespace nova
