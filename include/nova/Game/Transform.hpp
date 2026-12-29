#pragma once

#include <string>

#include <nova/Game/Mat4.hpp>
#include <nova/Game/Quaternion.hpp>
#include <nova/Game/Vec3.hpp>

namespace nova {

// ============================================================
//  nova::Transform — position + rotation + scale (scene graph ka base)
//
//  Usage:
//      nova::Transform t;
//      t.position = nova::Vec3(0, 2, 0);
//      t.rotation = nova::Quaternion::fromAxisAngle(nova::Vec3::up(), 1.57f);
//      t.scale    = nova::Vec3(2, 2, 2);
//
//      nova::Mat4 model = t.matrix();                  // T * R * S
//      nova::Vec3 p = t.transformPoint(nova::Vec3(1, 0, 0));
//      nova::Transform back = t.inverse();             // world -> local
//
//      // parent ke andar child
//      nova::Transform world = child.combined(parent); // parent * child
// ============================================================
struct Transform {
    Vec3 position;
    Quaternion rotation;
    Vec3 scale = Vec3(1.0f, 1.0f, 1.0f);

    Transform() = default;
    Transform(const Vec3& positionValue, const Quaternion& rotationValue,
              const Vec3& scaleValue = Vec3(1.0f, 1.0f, 1.0f))
        : position(positionValue), rotation(rotationValue), scale(scaleValue) {}

    static Transform identity() { return Transform(); }
    static Transform fromPosition(const Vec3& positionValue) { return Transform(positionValue, Quaternion(), Vec3(1.0f, 1.0f, 1.0f)); }
    static Transform fromRotation(const Quaternion& rotationValue) { return Transform(Vec3::zero(), rotationValue, Vec3(1.0f, 1.0f, 1.0f)); }
    static Transform fromScale(const Vec3& scaleValue) { return Transform(Vec3::zero(), Quaternion(), scaleValue); }

    Mat4 matrix() const;                                    // T * R * S
    Vec3 transformPoint(const Vec3& point) const;           // local -> world
    Vec3 transformDirection(const Vec3& direction) const;   // rotation + scale (no position)
    Transform inverse() const;                              // world -> local
    Transform combined(const Transform& parent) const;      // parent * this

    bool approxEquals(const Transform& other, float epsilon = 1e-5f) const;
    std::string toString() const;

    // Linear hisse ka order. Aam transform R * S hai (scale pehle, phir rotation).
    // inverse() ka linear hissa S^-1 * R^-1 hota hai — jise R' * S' ke roop me
    // likhna non-uniform scale ke liye possible hi nahi (S^-1 aur R^-1 commute
    // nahi karte). Isliye inverse() "scale baad me" wala order set karta hai,
    // taaki transformPoint()/matrix() bilkul wahi ulta map de jo aap chahte ho.
    // (Ye field sirf inverse() set karta hai; aam transform me false rehta hai.)
    bool linearScaleAfterRotation() const { return scaleAfterRotation_; }

private:
    bool scaleAfterRotation_ = false;
};

} // namespace nova
