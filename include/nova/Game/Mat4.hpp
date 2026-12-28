#pragma once

#include <string>

#include <nova/Game/Vec3.hpp>
#include <nova/Game/Vec4.hpp>

namespace nova {

// ============================================================
//  nova::Mat4 — 4x4 matrix (3D transforms, camera, projection)
//
//  Storage row-major: m[row][col]. Vector column ki tarah lagta hai (M * v),
//  isliye translation aakhri column me hoti hai (m[0][3], m[1][3], m[2][3]).
//
//  Usage:
//      nova::Mat4 model = nova::Mat4::translation(nova::Vec3(0, 1, 0))
//                       * nova::Mat4::rotationY(1.5707963f)
//                       * nova::Mat4::scaling(nova::Vec3(2, 2, 2));
//      nova::Vec3 p = model.transformPoint(nova::Vec3(1, 0, 0));
//
//      nova::Mat4 view = nova::Mat4::lookAt(eye, target, nova::Vec3::up());
//      nova::Mat4 proj = nova::Mat4::perspective(1.0472f, 16.0f / 9.0f, 0.1f, 100.0f);
//      nova::Mat4 mvp  = proj * view * model;
//
//  perspective() / orthographic() OpenGL ka right-handed clip space dete hain
//  (camera -z ki taraf dekhta hai, NDC z [-1, 1]).
// ============================================================
struct Mat4 {
    float m[4][4];

    Mat4();   // identity

    static Mat4 identity();
    static Mat4 zero();

    // ---- builders ----
    static Mat4 translation(const Vec3& offset);
    static Mat4 translation(float x, float y, float z);
    static Mat4 scaling(const Vec3& factors);
    static Mat4 scaling(float uniform);
    static Mat4 rotation(const Vec3& axis, float radians);   // Rodrigues, axis unit banake
    static Mat4 rotationX(float radians);
    static Mat4 rotationY(float radians);
    static Mat4 rotationZ(float radians);

    // ---- camera / projection ----
    static Mat4 perspective(float fovYRadians, float aspect, float nearPlane, float farPlane);
    static Mat4 orthographic(float left, float right, float bottom, float top,
                             float nearPlane, float farPlane);
    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up);

    float& at(int row, int col) { return m[row][col]; }
    float at(int row, int col) const { return m[row][col]; }

    Mat4 transposed() const;
    float determinant() const;
    bool isInvertible(float epsilon = 1e-6f) const;
    Mat4 inverse() const;   // std::runtime_error agar singular ho

    Vec4 transform(const Vec4& vector) const;               // M * v
    Vec3 transformPoint(const Vec3& point) const;           // w se divide (perspective)
    Vec3 transformDirection(const Vec3& direction) const;   // translation ignore

    Mat4 operator*(const Mat4& other) const;
    Vec4 operator*(const Vec4& vector) const { return transform(vector); }

    bool operator==(const Mat4& other) const;
    bool operator!=(const Mat4& other) const { return !(*this == other); }
    bool approxEquals(const Mat4& other, float epsilon = 1e-5f) const;

    std::string toString() const;
};

} // namespace nova
