#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

namespace nova {

// ============================================================
//  nova::Vec2 — 2D vector (game / graphics math)
//
//  Usage:
//      nova::Vec2 a(3.0f, 4.0f);
//      a.length();                 // 5
//      a.normalized();             // (0.6, 0.8)
//      nova::Vec2(1, 0).angle();   // 0
//      nova::Vec2(1, 0).rotated(1.5707963f);  // ~ (0, 1)
//
//  Right-handed, y up. Sab functions inline hain — koi .cpp nahi.
//  Zero vector ko normalize karne par false milta hai aur vector wahi rehta hai.
// ============================================================
struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    Vec2() = default;
    Vec2(float xValue, float yValue) : x(xValue), y(yValue) {}
    explicit Vec2(float value) : x(value), y(value) {}

    static Vec2 zero() { return Vec2(0.0f, 0.0f); }
    static Vec2 one() { return Vec2(1.0f, 1.0f); }
    static Vec2 up() { return Vec2(0.0f, 1.0f); }
    static Vec2 down() { return Vec2(0.0f, -1.0f); }
    static Vec2 left() { return Vec2(-1.0f, 0.0f); }
    static Vec2 right() { return Vec2(1.0f, 0.0f); }
    static Vec2 fromAngle(float radians) { return Vec2(std::cos(radians), std::sin(radians)); }

    // ---- length ----
    float lengthSquared() const { return x * x + y * y; }
    float length() const { return std::sqrt(lengthSquared()); }

    // ---- products ----
    float dot(const Vec2& other) const { return x * other.x + y * other.y; }
    // 2D cross product ka z-component (signed area / side test)
    float cross(const Vec2& other) const { return x * other.y - y * other.x; }

    // ---- normalize ----
    bool normalize();            // false = zero vector (unchanged)
    Vec2 normalized() const;     // zero vector -> zero
    Vec2 clamped(float maxLength) const;   // length <= maxLength
    Vec2 withLength(float newLength) const; // same direction, nayi length

    // ---- mix ----
    Vec2 lerp(const Vec2& to, float t) const;
    Vec2 moveTowards(const Vec2& to, float maxDelta) const;

    // ---- distance / angle ----
    float distanceSquared(const Vec2& other) const;
    float distance(const Vec2& other) const;
    float angle() const { return std::atan2(y, x); }   // radians, -pi..pi
    float angleTo(const Vec2& other) const;            // unsigned, 0..pi
    Vec2 rotated(float radians) const;
    Vec2 perpendicular() const { return Vec2(-y, x); }
    Vec2 reflected(const Vec2& normal) const;          // normal unit hona chahiye
    Vec2 projectedOnto(const Vec2& other) const;

    bool isZero(float epsilon = 1e-6f) const;
    bool approxEquals(const Vec2& other, float epsilon = 1e-5f) const;

    // ---- operators ----
    Vec2 operator+(const Vec2& other) const { return Vec2(x + other.x, y + other.y); }
    Vec2 operator-(const Vec2& other) const { return Vec2(x - other.x, y - other.y); }
    Vec2 operator*(float scalar) const { return Vec2(x * scalar, y * scalar); }
    Vec2 operator/(float scalar) const;
    Vec2 operator-() const { return Vec2(-x, -y); }

    Vec2& operator+=(const Vec2& other) { x += other.x; y += other.y; return *this; }
    Vec2& operator-=(const Vec2& other) { x -= other.x; y -= other.y; return *this; }
    Vec2& operator*=(float scalar) { x *= scalar; y *= scalar; return *this; }
    Vec2& operator/=(float scalar);

    bool operator==(const Vec2& other) const { return x == other.x && y == other.y; }
    bool operator!=(const Vec2& other) const { return !(*this == other); }

    float& operator[](std::size_t index) { return index == 0 ? x : y; }
    const float& operator[](std::size_t index) const { return index == 0 ? x : y; }

    std::string toString() const;
};

inline Vec2 operator*(float scalar, const Vec2& vector) { return vector * scalar; }

inline Vec2& Vec2::operator/=(float scalar)
{
    if (scalar != 0.0f) { x /= scalar; y /= scalar; }
    return *this;
}

inline Vec2 Vec2::operator/(float scalar) const
{
    Vec2 result(*this);
    result /= scalar;
    return result;
}

inline bool Vec2::normalize()
{
    const float len = length();
    if (len <= 1e-12f) { return false; }
    x /= len;
    y /= len;
    return true;
}

inline Vec2 Vec2::normalized() const
{
    Vec2 result(*this);
    result.normalize();
    return result;
}

inline Vec2 Vec2::clamped(float maxLength) const
{
    const float len = length();
    if (len > maxLength && len > 0.0f) { return *this * (maxLength / len); }
    return *this;
}

inline Vec2 Vec2::withLength(float newLength) const
{
    const float len = length();
    if (len <= 1e-12f) { return Vec2::zero(); }
    return *this * (newLength / len);
}

inline Vec2 Vec2::lerp(const Vec2& to, float t) const
{
    return Vec2(x + (to.x - x) * t, y + (to.y - y) * t);
}

inline Vec2 Vec2::moveTowards(const Vec2& to, float maxDelta) const
{
    const Vec2 delta = to - *this;
    const float dist = delta.length();
    if (dist <= maxDelta || dist <= 1e-12f) { return to; }
    return *this + delta * (maxDelta / dist);
}

inline float Vec2::distanceSquared(const Vec2& other) const
{
    const float dx = x - other.x;
    const float dy = y - other.y;
    return dx * dx + dy * dy;
}

inline float Vec2::distance(const Vec2& other) const { return std::sqrt(distanceSquared(other)); }

inline float Vec2::angleTo(const Vec2& other) const
{
    const float lengths = length() * other.length();
    if (lengths <= 1e-12f) { return 0.0f; }
    float c = dot(other) / lengths;
    if (c > 1.0f) { c = 1.0f; }
    if (c < -1.0f) { c = -1.0f; }
    return std::acos(c);
}

inline Vec2 Vec2::rotated(float radians) const
{
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return Vec2(x * c - y * s, x * s + y * c);
}

inline Vec2 Vec2::reflected(const Vec2& normal) const
{
    return *this - normal * (2.0f * dot(normal));
}

inline Vec2 Vec2::projectedOnto(const Vec2& other) const
{
    const float denom = other.lengthSquared();
    if (denom <= 1e-12f) { return Vec2::zero(); }
    return other * (dot(other) / denom);
}

inline bool Vec2::isZero(float epsilon) const
{
    return std::fabs(x) <= epsilon && std::fabs(y) <= epsilon;
}

inline bool Vec2::approxEquals(const Vec2& other, float epsilon) const
{
    return std::fabs(x - other.x) <= epsilon && std::fabs(y - other.y) <= epsilon;
}

inline std::string Vec2::toString() const
{
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "(%.4g, %.4g)", static_cast<double>(x), static_cast<double>(y));
    return std::string(buffer);
}

} // namespace nova
