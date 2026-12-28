#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

#include <nova/Game/Vec3.hpp>

namespace nova {

// ============================================================
//  nova::Vec4 — 4D vector (matrices, colours, clip space)
//
//  Usage:
//      nova::Vec4 v(1.0f, 2.0f, 3.0f, 1.0f);
//      v.xyz();            // Vec3(1, 2, 3)
//      v.length();         // 3.741...
//      nova::Vec4 colour(1.0f, 0.5f, 0.0f, 1.0f);   // r, g, b, a
//
//  Sab functions inline hain — koi .cpp nahi.
// ============================================================
struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;

    Vec4() = default;
    Vec4(float xValue, float yValue, float zValue, float wValue)
        : x(xValue), y(yValue), z(zValue), w(wValue) {}
    explicit Vec4(float value) : x(value), y(value), z(value), w(value) {}
    Vec4(const Vec3& vector, float wValue) : x(vector.x), y(vector.y), z(vector.z), w(wValue) {}

    static Vec4 zero() { return Vec4(0.0f, 0.0f, 0.0f, 0.0f); }
    static Vec4 one() { return Vec4(1.0f, 1.0f, 1.0f, 1.0f); }
    static Vec4 point(const Vec3& position) { return Vec4(position, 1.0f); }
    static Vec4 direction(const Vec3& vector) { return Vec4(vector, 0.0f); }
    static Vec4 color(float r, float g, float b, float a = 1.0f) { return Vec4(r, g, b, a); }

    Vec3 xyz() const { return Vec3(x, y, z); }
    Vec3 rgb() const { return Vec3(x, y, z); }

    float lengthSquared() const { return x * x + y * y + z * z + w * w; }
    float length() const { return std::sqrt(lengthSquared()); }
    float dot(const Vec4& other) const { return x * other.x + y * other.y + z * other.z + w * other.w; }

    bool normalize();
    Vec4 normalized() const;

    Vec4 lerp(const Vec4& to, float t) const;

    bool isZero(float epsilon = 1e-6f) const;
    bool approxEquals(const Vec4& other, float epsilon = 1e-5f) const;

    Vec4 operator+(const Vec4& other) const { return Vec4(x + other.x, y + other.y, z + other.z, w + other.w); }
    Vec4 operator-(const Vec4& other) const { return Vec4(x - other.x, y - other.y, z - other.z, w - other.w); }
    Vec4 operator*(float scalar) const { return Vec4(x * scalar, y * scalar, z * scalar, w * scalar); }
    Vec4 operator/(float scalar) const;
    Vec4 operator-() const { return Vec4(-x, -y, -z, -w); }
    Vec4 operator*(const Vec4& other) const
    {
        return Vec4(x * other.x, y * other.y, z * other.z, w * other.w);
    }

    Vec4& operator+=(const Vec4& other)
    {
        x += other.x; y += other.y; z += other.z; w += other.w;
        return *this;
    }
    Vec4& operator-=(const Vec4& other)
    {
        x -= other.x; y -= other.y; z -= other.z; w -= other.w;
        return *this;
    }
    Vec4& operator*=(float scalar)
    {
        x *= scalar; y *= scalar; z *= scalar; w *= scalar;
        return *this;
    }
    Vec4& operator/=(float scalar);

    bool operator==(const Vec4& other) const { return x == other.x && y == other.y && z == other.z && w == other.w; }
    bool operator!=(const Vec4& other) const { return !(*this == other); }

    float& operator[](std::size_t index)
    {
        return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
    }
    const float& operator[](std::size_t index) const
    {
        return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
    }

    std::string toString() const;
};

inline Vec4 operator*(float scalar, const Vec4& vector) { return vector * scalar; }

inline Vec4& Vec4::operator/=(float scalar)
{
    if (scalar != 0.0f) { x /= scalar; y /= scalar; z /= scalar; w /= scalar; }
    return *this;
}

inline Vec4 Vec4::operator/(float scalar) const
{
    Vec4 result(*this);
    result /= scalar;
    return result;
}

inline bool Vec4::normalize()
{
    const float len = length();
    if (len <= 1e-12f) { return false; }
    x /= len;
    y /= len;
    z /= len;
    w /= len;
    return true;
}

inline Vec4 Vec4::normalized() const
{
    Vec4 result(*this);
    result.normalize();
    return result;
}

inline Vec4 Vec4::lerp(const Vec4& to, float t) const
{
    return Vec4(x + (to.x - x) * t, y + (to.y - y) * t, z + (to.z - z) * t, w + (to.w - w) * t);
}

inline bool Vec4::isZero(float epsilon) const
{
    return std::fabs(x) <= epsilon && std::fabs(y) <= epsilon && std::fabs(z) <= epsilon
        && std::fabs(w) <= epsilon;
}

inline bool Vec4::approxEquals(const Vec4& other, float epsilon) const
{
    return std::fabs(x - other.x) <= epsilon && std::fabs(y - other.y) <= epsilon
        && std::fabs(z - other.z) <= epsilon && std::fabs(w - other.w) <= epsilon;
}

inline std::string Vec4::toString() const
{
    char buffer[160];
    std::snprintf(buffer, sizeof(buffer), "(%.4g, %.4g, %.4g, %.4g)",
                  static_cast<double>(x), static_cast<double>(y),
                  static_cast<double>(z), static_cast<double>(w));
    return std::string(buffer);
}

} // namespace nova
