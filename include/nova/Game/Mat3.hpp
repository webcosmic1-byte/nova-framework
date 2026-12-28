#pragma once

#include <string>

#include <nova/Game/Vec2.hpp>
#include <nova/Game/Vec3.hpp>

namespace nova {

// ============================================================
//  nova::Mat3 — 3x3 matrix (2D affine transforms + 3x3 linear algebra)
//
//  Storage row-major: m[row][col]. Vector column ki tarah lagta hai (M * v).
//
//  Usage:
//      nova::Mat3 t = nova::Mat3::translation(10.0f, 20.0f);
//      nova::Mat3 r = nova::Mat3::rotation(1.5707963f);   // 90 deg
//      nova::Mat3 m = t * r;                              // pehle rotate, phir move
//      nova::Vec2 p = m.transformPoint(nova::Vec2(1.0f, 0.0f));  // (10, 21)
//
//      m.determinant(); m.inverse(); m.transposed();
// ============================================================
struct Mat3 {
    float m[3][3];

    Mat3();   // identity

    static Mat3 identity();
    static Mat3 zero();
    static Mat3 translation(float tx, float ty);
    static Mat3 scaling(float sx, float sy);
    static Mat3 scaling(float uniform);
    static Mat3 rotation(float radians);   // counter-clockwise

    float& at(int row, int col) { return m[row][col]; }
    float at(int row, int col) const { return m[row][col]; }

    Mat3 transposed() const;
    float determinant() const;
    bool isInvertible(float epsilon = 1e-6f) const;
    Mat3 inverse() const;   // std::runtime_error agar singular ho

    Vec3 transform(const Vec3& vector) const;            // M * v
    Vec2 transformPoint(const Vec2& point) const;        // affine (translation bhi)
    Vec2 transformDirection(const Vec2& direction) const; // sirf rotation / scale

    Mat3 operator*(const Mat3& other) const;
    Vec3 operator*(const Vec3& vector) const { return transform(vector); }

    bool operator==(const Mat3& other) const;
    bool operator!=(const Mat3& other) const { return !(*this == other); }
    bool approxEquals(const Mat3& other, float epsilon = 1e-5f) const;

    std::string toString() const;
};

} // namespace nova
