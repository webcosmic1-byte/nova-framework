// ============================================================
//  nova::Quaternion — implementation
// ============================================================

#include <nova/Game/Quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace nova {

float Quaternion::length() const { return std::sqrt(lengthSquared()); }

float Quaternion::dot(const Quaternion& other) const
{
    return x * other.x + y * other.y + z * other.z + w * other.w;
}

bool Quaternion::normalize()
{
    const float len = length();
    if (len <= 1e-12f) { return false; }
    x /= len;
    y /= len;
    z /= len;
    w /= len;
    return true;
}

Quaternion Quaternion::normalized() const
{
    Quaternion result(*this);
    result.normalize();
    return result;
}

Quaternion Quaternion::inverse() const
{
    const float squared = lengthSquared();
    if (squared <= 1e-12f) { return Quaternion(); }
    const Quaternion conjugated = conjugate();
    return Quaternion(conjugated.x / squared, conjugated.y / squared,
                      conjugated.z / squared, conjugated.w / squared);
}

Quaternion Quaternion::fromAxisAngle(const Vec3& axis, float radians)
{
    const Vec3 unit = axis.normalized();
    if (unit.isZero(1e-12f)) { return identity(); }
    const float half = radians * 0.5f;
    const float s = std::sin(half);
    return Quaternion(unit.x * s, unit.y * s, unit.z * s, std::cos(half));
}

Quaternion Quaternion::fromEuler(float pitchX, float yawY, float rollZ)
{
    const Quaternion qx = fromAxisAngle(Vec3::right(), pitchX);
    const Quaternion qy = fromAxisAngle(Vec3::up(), yawY);
    const Quaternion qz = fromAxisAngle(Vec3(0.0f, 0.0f, 1.0f), rollZ);
    return qz * qy * qx;
}

Quaternion Quaternion::fromRotationMatrix(const Mat4& matrix)
{
    const float m00 = matrix.m[0][0];
    const float m01 = matrix.m[0][1];
    const float m02 = matrix.m[0][2];
    const float m10 = matrix.m[1][0];
    const float m11 = matrix.m[1][1];
    const float m12 = matrix.m[1][2];
    const float m20 = matrix.m[2][0];
    const float m21 = matrix.m[2][1];
    const float m22 = matrix.m[2][2];

    Quaternion result;
    const float trace = m00 + m11 + m22;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        result.w = 0.25f * s;
        result.x = (m21 - m12) / s;
        result.y = (m02 - m20) / s;
        result.z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        result.w = (m21 - m12) / s;
        result.x = 0.25f * s;
        result.y = (m01 + m10) / s;
        result.z = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        result.w = (m02 - m20) / s;
        result.x = (m01 + m10) / s;
        result.y = 0.25f * s;
        result.z = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        result.w = (m10 - m01) / s;
        result.x = (m02 + m20) / s;
        result.y = (m12 + m21) / s;
        result.z = 0.25f * s;
    }
    result.normalize();
    return result;
}

Quaternion Quaternion::fromTo(const Vec3& from, const Vec3& to)
{
    const Vec3 a = from.normalized();
    const Vec3 b = to.normalized();
    if (a.isZero(1e-12f) || b.isZero(1e-12f)) { return identity(); }

    const float d = a.dot(b);
    if (d >= 1.0f - 1e-6f) { return identity(); }
    if (d <= -1.0f + 1e-6f) {
        // ulta vector — koi bhi axis jo a ke perpendicular ho
        Vec3 axis = a.cross(Vec3::right());
        if (axis.isZero(1e-6f)) { axis = a.cross(Vec3::up()); }
        return fromAxisAngle(axis.normalized(), 3.14159265358979323846f);
    }
    return Quaternion(a.cross(b).x, a.cross(b).y, a.cross(b).z, 1.0f + d).normalized();
}

Vec3 Quaternion::rotate(const Vec3& vector) const
{
    const Vec3 q(x, y, z);
    const Vec3 t = q.cross(vector) * 2.0f;
    return vector + t * w + q.cross(t);
}

Quaternion Quaternion::slerp(const Quaternion& to, float t) const
{
    const Quaternion from = normalized();
    Quaternion target = to.normalized();

    float cosTheta = from.dot(target);
    if (cosTheta < 0.0f) {
        // chhota raasta lo
        target = -target;
        cosTheta = -cosTheta;
    }

    if (cosTheta > 0.9995f) {
        return Quaternion(from.x + (target.x - from.x) * t,
                          from.y + (target.y - from.y) * t,
                          from.z + (target.z - from.z) * t,
                          from.w + (target.w - from.w) * t).normalized();
    }

    if (cosTheta > 1.0f) { cosTheta = 1.0f; }
    if (cosTheta < -1.0f) { cosTheta = -1.0f; }

    const float theta = std::acos(cosTheta);
    const float sinTheta = std::sin(theta);
    const float a = std::sin((1.0f - t) * theta) / sinTheta;
    const float b = std::sin(t * theta) / sinTheta;
    return Quaternion(from.x * a + target.x * b,
                      from.y * a + target.y * b,
                      from.z * a + target.z * b,
                      from.w * a + target.w * b).normalized();
}

Quaternion Quaternion::nlerp(const Quaternion& to, float t) const
{
    const Quaternion from = normalized();
    Quaternion target = to.normalized();
    if (from.dot(target) < 0.0f) { target = -target; }
    return Quaternion(from.x + (target.x - from.x) * t,
                      from.y + (target.y - from.y) * t,
                      from.z + (target.z - from.z) * t,
                      from.w + (target.w - from.w) * t).normalized();
}

float Quaternion::angle() const
{
    const float len = length();
    if (len <= 1e-12f) { return 0.0f; }
    float c = w / len;
    if (c > 1.0f) { c = 1.0f; }
    if (c < -1.0f) { c = -1.0f; }
    return 2.0f * std::acos(c);
}

Vec3 Quaternion::axis() const
{
    const Vec3 part(x, y, z);
    const float len = part.length();
    if (len <= 1e-12f) { return Vec3::zero(); }
    return part / len;
}

Mat4 Quaternion::toMat4() const
{
    const Quaternion q = normalized();
    const float xx = q.x * q.x;
    const float yy = q.y * q.y;
    const float zz = q.z * q.z;
    const float xy = q.x * q.y;
    const float xz = q.x * q.z;
    const float yz = q.y * q.z;
    const float wx = q.w * q.x;
    const float wy = q.w * q.y;
    const float wz = q.w * q.z;

    Mat4 result;
    result.m[0][0] = 1.0f - 2.0f * (yy + zz);
    result.m[0][1] = 2.0f * (xy - wz);
    result.m[0][2] = 2.0f * (xz + wy);
    result.m[0][3] = 0.0f;

    result.m[1][0] = 2.0f * (xy + wz);
    result.m[1][1] = 1.0f - 2.0f * (xx + zz);
    result.m[1][2] = 2.0f * (yz - wx);
    result.m[1][3] = 0.0f;

    result.m[2][0] = 2.0f * (xz - wy);
    result.m[2][1] = 2.0f * (yz + wx);
    result.m[2][2] = 1.0f - 2.0f * (xx + yy);
    result.m[2][3] = 0.0f;

    result.m[3][0] = 0.0f;
    result.m[3][1] = 0.0f;
    result.m[3][2] = 0.0f;
    result.m[3][3] = 1.0f;
    return result;
}

Mat3 Quaternion::toMat3() const
{
    const Mat4 full = toMat4();
    Mat3 result;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) { result.m[row][col] = full.m[row][col]; }
    }
    return result;
}

Quaternion Quaternion::operator*(const Quaternion& other) const
{
    return Quaternion(w * other.x + x * other.w + y * other.z - z * other.y,
                      w * other.y - x * other.z + y * other.w + z * other.x,
                      w * other.z + x * other.y - y * other.x + z * other.w,
                      w * other.w - x * other.x - y * other.y - z * other.z);
}

bool Quaternion::approxEquals(const Quaternion& other, float epsilon) const
{
    return std::fabs(x - other.x) <= epsilon && std::fabs(y - other.y) <= epsilon
        && std::fabs(z - other.z) <= epsilon && std::fabs(w - other.w) <= epsilon;
}

std::string Quaternion::toString() const
{
    char buffer[160];
    std::snprintf(buffer, sizeof(buffer), "(x=%.4g, y=%.4g, z=%.4g, w=%.4g)",
                  static_cast<double>(x), static_cast<double>(y),
                  static_cast<double>(z), static_cast<double>(w));
    return std::string(buffer);
}

} // namespace nova
