// ============================================================
//  nova::Mat3 / nova::Mat4 — implementation
// ============================================================

#include <nova/Game/Mat3.hpp>
#include <nova/Game/Mat4.hpp>

#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace nova {

namespace {

std::string matrixText(const float* values, int rows, int cols)
{
    std::string out = "[";
    char buffer[64];
    for (int row = 0; row < rows; ++row) {
        if (row > 0) { out += "; "; }
        for (int col = 0; col < cols; ++col) {
            if (col > 0) { out += ", "; }
            std::snprintf(buffer, sizeof(buffer), "%.4g", static_cast<double>(values[row * cols + col]));
            out += buffer;
        }
    }
    out += "]";
    return out;
}

} // namespace

// ============================================================
//  Mat3
// ============================================================

Mat3::Mat3()
{
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            m[row][col] = (row == col) ? 1.0f : 0.0f;
        }
    }
}

Mat3 Mat3::identity() { return Mat3(); }

Mat3 Mat3::zero()
{
    Mat3 result;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) { result.m[row][col] = 0.0f; }
    }
    return result;
}

Mat3 Mat3::translation(float tx, float ty)
{
    Mat3 result;
    result.m[0][2] = tx;
    result.m[1][2] = ty;
    return result;
}

Mat3 Mat3::scaling(float sx, float sy)
{
    Mat3 result;
    result.m[0][0] = sx;
    result.m[1][1] = sy;
    return result;
}

Mat3 Mat3::scaling(float uniform)
{
    return scaling(uniform, uniform);
}

Mat3 Mat3::rotation(float radians)
{
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    Mat3 result;
    result.m[0][0] = c;
    result.m[0][1] = -s;
    result.m[1][0] = s;
    result.m[1][1] = c;
    return result;
}

Mat3 Mat3::transposed() const
{
    Mat3 result;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) { result.m[row][col] = m[col][row]; }
    }
    return result;
}

float Mat3::determinant() const
{
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
         - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
         + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

bool Mat3::isInvertible(float epsilon) const { return std::fabs(determinant()) > epsilon; }

Mat3 Mat3::inverse() const
{
    const float det = determinant();
    if (std::fabs(det) <= 1e-12f) {
        throw std::runtime_error("nova::Mat3::inverse: matrix is singular (determinant is 0)");
    }
    const float invDet = 1.0f / det;

    Mat3 result;
    result.m[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) * invDet;
    result.m[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * invDet;
    result.m[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * invDet;
    result.m[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) * invDet;
    result.m[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * invDet;
    result.m[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * invDet;
    result.m[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) * invDet;
    result.m[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * invDet;
    result.m[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * invDet;
    return result;
}

Vec3 Mat3::transform(const Vec3& vector) const
{
    return Vec3(m[0][0] * vector.x + m[0][1] * vector.y + m[0][2] * vector.z,
                m[1][0] * vector.x + m[1][1] * vector.y + m[1][2] * vector.z,
                m[2][0] * vector.x + m[2][1] * vector.y + m[2][2] * vector.z);
}

Vec2 Mat3::transformPoint(const Vec2& point) const
{
    return Vec2(m[0][0] * point.x + m[0][1] * point.y + m[0][2],
                m[1][0] * point.x + m[1][1] * point.y + m[1][2]);
}

Vec2 Mat3::transformDirection(const Vec2& direction) const
{
    return Vec2(m[0][0] * direction.x + m[0][1] * direction.y,
                m[1][0] * direction.x + m[1][1] * direction.y);
}

Mat3 Mat3::operator*(const Mat3& other) const
{
    Mat3 result;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            float sum = 0.0f;
            for (int k = 0; k < 3; ++k) { sum += m[row][k] * other.m[k][col]; }
            result.m[row][col] = sum;
        }
    }
    return result;
}

bool Mat3::operator==(const Mat3& other) const
{
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            if (m[row][col] != other.m[row][col]) { return false; }
        }
    }
    return true;
}

bool Mat3::approxEquals(const Mat3& other, float epsilon) const
{
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            if (std::fabs(m[row][col] - other.m[row][col]) > epsilon) { return false; }
        }
    }
    return true;
}

std::string Mat3::toString() const
{
    return matrixText(&m[0][0], 3, 3);
}

// ============================================================
//  Mat4
// ============================================================

Mat4::Mat4()
{
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            m[row][col] = (row == col) ? 1.0f : 0.0f;
        }
    }
}

Mat4 Mat4::identity() { return Mat4(); }

Mat4 Mat4::zero()
{
    Mat4 result;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) { result.m[row][col] = 0.0f; }
    }
    return result;
}

Mat4 Mat4::translation(const Vec3& offset) { return translation(offset.x, offset.y, offset.z); }

Mat4 Mat4::translation(float x, float y, float z)
{
    Mat4 result;
    result.m[0][3] = x;
    result.m[1][3] = y;
    result.m[2][3] = z;
    return result;
}

Mat4 Mat4::scaling(const Vec3& factors)
{
    Mat4 result;
    result.m[0][0] = factors.x;
    result.m[1][1] = factors.y;
    result.m[2][2] = factors.z;
    return result;
}

Mat4 Mat4::scaling(float uniform) { return scaling(Vec3(uniform, uniform, uniform)); }

Mat4 Mat4::rotation(const Vec3& axis, float radians)
{
    const Vec3 unit = axis.normalized();
    if (unit.isZero(1e-12f)) { return Mat4(); }

    const float c = std::cos(radians);
    const float s = std::sin(radians);
    const float t = 1.0f - c;
    const float x = unit.x;
    const float y = unit.y;
    const float z = unit.z;

    Mat4 result;
    result.m[0][0] = c + t * x * x;
    result.m[0][1] = t * x * y - s * z;
    result.m[0][2] = t * x * z + s * y;
    result.m[0][3] = 0.0f;

    result.m[1][0] = t * x * y + s * z;
    result.m[1][1] = c + t * y * y;
    result.m[1][2] = t * y * z - s * x;
    result.m[1][3] = 0.0f;

    result.m[2][0] = t * x * z - s * y;
    result.m[2][1] = t * y * z + s * x;
    result.m[2][2] = c + t * z * z;
    result.m[2][3] = 0.0f;

    result.m[3][0] = 0.0f;
    result.m[3][1] = 0.0f;
    result.m[3][2] = 0.0f;
    result.m[3][3] = 1.0f;
    return result;
}

Mat4 Mat4::rotationX(float radians)
{
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    Mat4 result;
    result.m[1][1] = c;
    result.m[1][2] = -s;
    result.m[2][1] = s;
    result.m[2][2] = c;
    return result;
}

Mat4 Mat4::rotationY(float radians)
{
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    Mat4 result;
    result.m[0][0] = c;
    result.m[0][2] = s;
    result.m[2][0] = -s;
    result.m[2][2] = c;
    return result;
}

Mat4 Mat4::rotationZ(float radians)
{
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    Mat4 result;
    result.m[0][0] = c;
    result.m[0][1] = -s;
    result.m[1][0] = s;
    result.m[1][1] = c;
    return result;
}

Mat4 Mat4::perspective(float fovYRadians, float aspect, float nearPlane, float farPlane)
{
    if (aspect == 0.0f || nearPlane == farPlane) {
        throw std::invalid_argument("nova::Mat4::perspective: aspect 0 nahi ho sakta aur near != far chahiye");
    }
    const float f = 1.0f / std::tan(fovYRadians * 0.5f);
    const float range = nearPlane - farPlane;

    Mat4 result = zero();
    result.m[0][0] = f / aspect;
    result.m[1][1] = f;
    result.m[2][2] = (farPlane + nearPlane) / range;
    result.m[2][3] = (2.0f * farPlane * nearPlane) / range;
    result.m[3][2] = -1.0f;
    return result;
}

Mat4 Mat4::orthographic(float left, float right, float bottom, float top,
                        float nearPlane, float farPlane)
{
    if (left == right || bottom == top || nearPlane == farPlane) {
        throw std::invalid_argument("nova::Mat4::orthographic: box ki width/height/depth 0 nahi ho sakti");
    }
    Mat4 result = zero();
    result.m[0][0] = 2.0f / (right - left);
    result.m[1][1] = 2.0f / (top - bottom);
    result.m[2][2] = -2.0f / (farPlane - nearPlane);
    result.m[0][3] = -(right + left) / (right - left);
    result.m[1][3] = -(top + bottom) / (top - bottom);
    result.m[2][3] = -(farPlane + nearPlane) / (farPlane - nearPlane);
    result.m[3][3] = 1.0f;
    return result;
}

Mat4 Mat4::lookAt(const Vec3& eye, const Vec3& target, const Vec3& up)
{
    const Vec3 forward = (target - eye).normalized();
    if (forward.isZero(1e-12f)) {
        throw std::invalid_argument("nova::Mat4::lookAt: eye aur target ek hi jagah hain");
    }
    Vec3 right = forward.cross(up);
    if (right.isZero(1e-12f)) {
        // up aur forward parallel hain — koi aur up axis chuno
        right = forward.cross(Vec3::right());
        if (right.isZero(1e-12f)) { right = forward.cross(Vec3::back()); }
    }
    right.normalize();
    const Vec3 cameraUp = right.cross(forward);

    Mat4 result;
    result.m[0][0] = right.x;
    result.m[0][1] = right.y;
    result.m[0][2] = right.z;
    result.m[0][3] = -right.dot(eye);

    result.m[1][0] = cameraUp.x;
    result.m[1][1] = cameraUp.y;
    result.m[1][2] = cameraUp.z;
    result.m[1][3] = -cameraUp.dot(eye);

    result.m[2][0] = -forward.x;
    result.m[2][1] = -forward.y;
    result.m[2][2] = -forward.z;
    result.m[2][3] = forward.dot(eye);

    result.m[3][0] = 0.0f;
    result.m[3][1] = 0.0f;
    result.m[3][2] = 0.0f;
    result.m[3][3] = 1.0f;
    return result;
}

Mat4 Mat4::transposed() const
{
    Mat4 result;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) { result.m[row][col] = m[col][row]; }
    }
    return result;
}

float Mat4::determinant() const
{
    // Gauss elimination (partial pivoting) — pivots ka product
    float a[4][4];
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) { a[row][col] = m[row][col]; }
    }

    float det = 1.0f;
    for (int col = 0; col < 4; ++col) {
        int pivot = col;
        for (int row = col + 1; row < 4; ++row) {
            if (std::fabs(a[row][col]) > std::fabs(a[pivot][col])) { pivot = row; }
        }
        if (std::fabs(a[pivot][col]) <= 1e-12f) { return 0.0f; }
        if (pivot != col) {
            for (int k = 0; k < 4; ++k) {
                const float swap = a[col][k];
                a[col][k] = a[pivot][k];
                a[pivot][k] = swap;
            }
            det = -det;
        }
        det *= a[col][col];
        for (int row = col + 1; row < 4; ++row) {
            const float factor = a[row][col] / a[col][col];
            for (int k = col; k < 4; ++k) { a[row][k] -= factor * a[col][k]; }
        }
    }
    return det;
}

bool Mat4::isInvertible(float epsilon) const { return std::fabs(determinant()) > epsilon; }

Mat4 Mat4::inverse() const
{
    // Gauss-Jordan: [M | I] -> [I | M^-1]
    float a[4][8];
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) { a[row][col] = m[row][col]; }
        for (int col = 0; col < 4; ++col) { a[row][col + 4] = (row == col) ? 1.0f : 0.0f; }
    }

    for (int col = 0; col < 4; ++col) {
        int pivot = col;
        for (int row = col + 1; row < 4; ++row) {
            if (std::fabs(a[row][col]) > std::fabs(a[pivot][col])) { pivot = row; }
        }
        if (std::fabs(a[pivot][col]) <= 1e-12f) {
            throw std::runtime_error("nova::Mat4::inverse: matrix is singular (determinant is 0)");
        }
        if (pivot != col) {
            for (int k = 0; k < 8; ++k) {
                const float swap = a[col][k];
                a[col][k] = a[pivot][k];
                a[pivot][k] = swap;
            }
        }

        const float divisor = a[col][col];
        for (int k = 0; k < 8; ++k) { a[col][k] /= divisor; }

        for (int row = 0; row < 4; ++row) {
            if (row == col) { continue; }
            const float factor = a[row][col];
            if (factor == 0.0f) { continue; }
            for (int k = 0; k < 8; ++k) { a[row][k] -= factor * a[col][k]; }
        }
    }

    Mat4 result;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) { result.m[row][col] = a[row][col + 4]; }
    }
    return result;
}

Vec4 Mat4::transform(const Vec4& vector) const
{
    return Vec4(m[0][0] * vector.x + m[0][1] * vector.y + m[0][2] * vector.z + m[0][3] * vector.w,
                m[1][0] * vector.x + m[1][1] * vector.y + m[1][2] * vector.z + m[1][3] * vector.w,
                m[2][0] * vector.x + m[2][1] * vector.y + m[2][2] * vector.z + m[2][3] * vector.w,
                m[3][0] * vector.x + m[3][1] * vector.y + m[3][2] * vector.z + m[3][3] * vector.w);
}

Vec3 Mat4::transformPoint(const Vec3& point) const
{
    const Vec4 clip = transform(Vec4(point, 1.0f));
    if (std::fabs(clip.w) > 1e-12f && clip.w != 1.0f) {
        return Vec3(clip.x / clip.w, clip.y / clip.w, clip.z / clip.w);
    }
    return Vec3(clip.x, clip.y, clip.z);
}

Vec3 Mat4::transformDirection(const Vec3& direction) const
{
    return Vec3(m[0][0] * direction.x + m[0][1] * direction.y + m[0][2] * direction.z,
                m[1][0] * direction.x + m[1][1] * direction.y + m[1][2] * direction.z,
                m[2][0] * direction.x + m[2][1] * direction.y + m[2][2] * direction.z);
}

Mat4 Mat4::operator*(const Mat4& other) const
{
    Mat4 result;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) { sum += m[row][k] * other.m[k][col]; }
            result.m[row][col] = sum;
        }
    }
    return result;
}

bool Mat4::operator==(const Mat4& other) const
{
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            if (m[row][col] != other.m[row][col]) { return false; }
        }
    }
    return true;
}

bool Mat4::approxEquals(const Mat4& other, float epsilon) const
{
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            if (std::fabs(m[row][col] - other.m[row][col]) > epsilon) { return false; }
        }
    }
    return true;
}

std::string Mat4::toString() const
{
    return matrixText(&m[0][0], 4, 4);
}

} // namespace nova
