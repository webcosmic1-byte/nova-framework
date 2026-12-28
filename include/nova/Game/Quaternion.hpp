#pragma once

#include <string>

#include <nova/Game/Mat3.hpp>
#include <nova/Game/Mat4.hpp>
#include <nova/Game/Vec3.hpp>

namespace nova {

// ============================================================
//  nova::Quaternion — 3D rotation (unit quaternion, x/y/z/w)
//
//  Usage:
//      nova::Quaternion q = nova::Quaternion::fromAxisAngle(nova::Vec3::up(), 1.5707963f);
//      nova::Vec3 v = q.rotate(nova::Vec3(1, 0, 0));     // ~ (0, 0, -1)
//      nova::Mat4 m = q.toMat4();
//
//      nova::Quaternion a = nova::Quaternion::fromAxisAngle(nova::Vec3::up(), 0.0f);
//      nova::Quaternion b = nova::Quaternion::fromAxisAngle(nova::Vec3::up(), 3.14159f);
//      nova::Quaternion mid = nova::Quaternion::slerp(a, b, 0.5f);   // 90 deg
//
//  fromEuler(x, y, z): pehle X, phir Y, phir Z (q = qz * qy * qx).
//  q * v = v ko rotate karta hai (q * v * q^-1).
// ============================================================
struct Quaternion {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    Quaternion() = default;
    Quaternion(float xValue, float yValue, float zValue, float wValue)
        : x(xValue), y(yValue), z(zValue), w(wValue) {}

    static Quaternion identity() { return Quaternion(0.0f, 0.0f, 0.0f, 1.0f); }
    static Quaternion fromAxisAngle(const Vec3& axis, float radians);
    static Quaternion fromEuler(float pitchX, float yawY, float rollZ);
    static Quaternion fromEuler(const Vec3& euler) { return fromEuler(euler.x, euler.y, euler.z); }
    static Quaternion fromRotationMatrix(const Mat4& matrix);
    static Quaternion fromTo(const Vec3& from, const Vec3& to);

    float lengthSquared() const { return x * x + y * y + z * z + w * w; }
    float length() const;
    float dot(const Quaternion& other) const;

    bool normalize();               // false = zero quaternion
    Quaternion normalized() const;
    Quaternion conjugate() const { return Quaternion(-x, -y, -z, w); }
    Quaternion inverse() const;     // conjugate / lengthSquared

    Vec3 rotate(const Vec3& vector) const;
    Quaternion slerp(const Quaternion& to, float t) const;
    Quaternion nlerp(const Quaternion& to, float t) const;

    float angle() const;    // radians, 0..2pi
    Vec3 axis() const;      // unit axis (identity -> (0, 0, 0))

    Mat4 toMat4() const;
    Mat3 toMat3() const;

    Quaternion operator*(const Quaternion& other) const;
    Vec3 operator*(const Vec3& vector) const { return rotate(vector); }
    Quaternion operator*(float scalar) const { return Quaternion(x * scalar, y * scalar, z * scalar, w * scalar); }
    Quaternion operator+(const Quaternion& other) const
    {
        return Quaternion(x + other.x, y + other.y, z + other.z, w + other.w);
    }
    Quaternion operator-() const { return Quaternion(-x, -y, -z, -w); }

    bool operator==(const Quaternion& other) const
    {
        return x == other.x && y == other.y && z == other.z && w == other.w;
    }
    bool operator!=(const Quaternion& other) const { return !(*this == other); }
    bool approxEquals(const Quaternion& other, float epsilon = 1e-5f) const;

    std::string toString() const;
};

} // namespace nova
