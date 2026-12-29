// ============================================================
//  nova::Transform — implementation
// ============================================================

#include <nova/Game/Transform.hpp>

#include <cmath>
#include <cstdio>
#include <string>

namespace nova {

Mat4 Transform::matrix() const
{
    // aam: T * R * S. inverse() wale transform me linear hissa S * R hota hai
    // (dekho inverse() ka comment) -> T * S * R.
    if (scaleAfterRotation_) {
        return Mat4::translation(position) * Mat4::scaling(scale) * rotation.toMat4();
    }
    return Mat4::translation(position) * rotation.toMat4() * Mat4::scaling(scale);
}

Vec3 Transform::transformPoint(const Vec3& point) const
{
    if (scaleAfterRotation_) {
        const Vec3 rotated = rotation.rotate(point);
        return Vec3(rotated.x * scale.x, rotated.y * scale.y, rotated.z * scale.z) + position;
    }
    return rotation.rotate(Vec3(point.x * scale.x, point.y * scale.y, point.z * scale.z)) + position;
}

Vec3 Transform::transformDirection(const Vec3& direction) const
{
    if (scaleAfterRotation_) {
        const Vec3 rotated = rotation.rotate(direction);
        return Vec3(rotated.x * scale.x, rotated.y * scale.y, rotated.z * scale.z);
    }
    return rotation.rotate(Vec3(direction.x * scale.x, direction.y * scale.y, direction.z * scale.z));
}

Transform Transform::inverse() const
{
    // forward: p_world = R * S * p_local + pos
    // ulta   : p_local = S^-1 * R^-1 * (p_world - pos)      <- rotation pehle, scale baad me
    //
    // Pehle inverse ko (pos', R^-1, S^-1) ke roop me banaya jata tha, jis se
    // R^-1 * S^-1 p milta tha — non-uniform scale par R^-1 aur S^-1 commute nahi
    // karte, isliye galat jawab aata tha. Ab linear hissa sahi order me lagta hai
    // (scaleAfterRotation_), aur position wahi rehti hai: -S^-1 * R^-1 * pos.
    const Quaternion inverseRotation = rotation.normalized().conjugate();

    auto safeInverse = [](float value) {
        return std::fabs(value) <= 1e-12f ? 1.0f : 1.0f / value;
    };
    const Vec3 inverseScale(safeInverse(scale.x), safeInverse(scale.y), safeInverse(scale.z));

    const Vec3 moved = inverseRotation.rotate(position);
    const Vec3 inversePosition(-moved.x * inverseScale.x,
                               -moved.y * inverseScale.y,
                               -moved.z * inverseScale.z);

    Transform result(inversePosition, inverseRotation, inverseScale);
    // R*S wale forward ka ulta linear hissa S^-1*R^-1 hai, R*S nahi
    result.scaleAfterRotation_ = true;
    return result;
}

Transform Transform::combined(const Transform& parent) const
{
    // NOTE: TRS multiply sirf R*S order wale transforms ke liye sahi hai;
    // inverse() wala transform (scaleAfterRotation_) combine karne ke liye nahi bana.
    Transform result;
    result.position = parent.transformPoint(position);
    result.rotation = (parent.rotation * rotation).normalized();
    result.scale = Vec3(parent.scale.x * scale.x, parent.scale.y * scale.y, parent.scale.z * scale.z);
    return result;
}

bool Transform::approxEquals(const Transform& other, float epsilon) const
{
    return position.approxEquals(other.position, epsilon)
        && rotation.approxEquals(other.rotation, epsilon)
        && scale.approxEquals(other.scale, epsilon);
}

std::string Transform::toString() const
{
    return "Transform{ position=" + position.toString() + ", rotation=" + rotation.toString()
         + ", scale=" + scale.toString() + " }";
}

} // namespace nova
