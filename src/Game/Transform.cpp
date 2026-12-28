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
    return Mat4::translation(position) * rotation.toMat4() * Mat4::scaling(scale);
}

Vec3 Transform::transformPoint(const Vec3& point) const
{
    return rotation.rotate(Vec3(point.x * scale.x, point.y * scale.y, point.z * scale.z)) + position;
}

Vec3 Transform::transformDirection(const Vec3& direction) const
{
    return rotation.rotate(Vec3(direction.x * scale.x, direction.y * scale.y, direction.z * scale.z));
}

Transform Transform::inverse() const
{
    const Quaternion inverseRotation = rotation.normalized().conjugate();

    auto safeInverse = [](float value) {
        return std::fabs(value) <= 1e-12f ? 1.0f : 1.0f / value;
    };
    const Vec3 inverseScale(safeInverse(scale.x), safeInverse(scale.y), safeInverse(scale.z));

    const Vec3 moved = inverseRotation.rotate(position);
    const Vec3 inversePosition(-moved.x * inverseScale.x,
                               -moved.y * inverseScale.y,
                               -moved.z * inverseScale.z);

    return Transform(inversePosition, inverseRotation, inverseScale);
}

Transform Transform::combined(const Transform& parent) const
{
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
