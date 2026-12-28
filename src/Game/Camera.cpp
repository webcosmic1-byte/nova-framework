// ============================================================
//  nova::Camera2D / nova::Camera3D — implementation
// ============================================================

#include <nova/Game/Camera.hpp>

#include <cmath>

namespace nova {

namespace {

float clampValue(float value, float low, float high)
{
    if (value < low) { return low; }
    if (value > high) { return high; }
    return value;
}

constexpr float kEpsilon = 1e-6f;
constexpr float kHalfPi = 1.5707963f;

} // namespace

// ============================================================
//  Camera2D
// ============================================================

void Camera2D::setViewport(float width, float height) { viewport = Vec2(width, height); }

void Camera2D::setViewport(const Vec2& size) { viewport = size; }

Mat4 Camera2D::viewMatrix() const
{
    // pehle camera ki jagah hatao, phir ulta ghoomai
    return Mat4::rotationZ(-rotation) * Mat4::translation(Vec3(-position.x, -position.y, 0.0f));
}

Vec2 Camera2D::visibleSize() const
{
    const float safeZoom = zoom > kEpsilon ? zoom : kEpsilon;
    return Vec2(viewport.x / safeZoom, viewport.y / safeZoom);
}

Mat4 Camera2D::projectionMatrix() const
{
    const Vec2 half = visibleSize() * 0.5f;
    return Mat4::orthographic(-half.x, half.x, -half.y, half.y, -1.0f, 1.0f);
}

Mat4 Camera2D::viewProjection() const { return projectionMatrix() * viewMatrix(); }

Vec2 Camera2D::worldToScreen(const Vec2& world) const
{
    const float safeZoom = zoom > kEpsilon ? zoom : kEpsilon;
    const Vec2 relative = world - position;
    const float c = std::cos(-rotation);
    const float s = std::sin(-rotation);
    const Vec2 turned(relative.x * c - relative.y * s, relative.x * s + relative.y * c);
    return Vec2(viewport.x * 0.5f + turned.x * safeZoom,
                viewport.y * 0.5f - turned.y * safeZoom);
}

Vec2 Camera2D::screenToWorld(const Vec2& screen) const
{
    const float safeZoom = zoom > kEpsilon ? zoom : kEpsilon;
    const float x = (screen.x - viewport.x * 0.5f) / safeZoom;
    const float y = (viewport.y * 0.5f - screen.y) / safeZoom;
    const float c = std::cos(rotation);
    const float s = std::sin(rotation);
    return position + Vec2(x * c - y * s, x * s + y * c);
}

void Camera2D::follow(const Vec2& target)
{
    hasTarget_ = true;
    target_ = target;
}

void Camera2D::clearFollow() { hasTarget_ = false; }

void Camera2D::setFollowSmoothing(float smoothing)
{
    followSmoothing_ = smoothing > 0.0f ? smoothing : 0.0f;
}

void Camera2D::setBounds(const Vec2& min, const Vec2& max)
{
    hasBounds_ = true;
    boundsMin_ = min;
    boundsMax_ = max;
}

void Camera2D::clearBounds() { hasBounds_ = false; }

void Camera2D::update(float dt)
{
    if (hasTarget_) {
        const float t = followSmoothing_ <= 0.0f || dt <= 0.0f
                            ? 1.0f
                            : 1.0f - std::exp(-followSmoothing_ * dt);
        position = position + (target_ - position) * t;
    }

    if (hasBounds_) {
        const Vec2 half = visibleSize() * 0.5f;
        if (boundsMin_.x + half.x <= boundsMax_.x - half.x) {
            position.x = clampValue(position.x, boundsMin_.x + half.x, boundsMax_.x - half.x);
        } else {
            position.x = (boundsMin_.x + boundsMax_.x) * 0.5f;
        }
        if (boundsMin_.y + half.y <= boundsMax_.y - half.y) {
            position.y = clampValue(position.y, boundsMin_.y + half.y, boundsMax_.y - half.y);
        } else {
            position.y = (boundsMin_.y + boundsMax_.y) * 0.5f;
        }
    }
}

bool Camera2D::isVisible(const Vec2& point, float radius) const
{
    const Vec2 screen = worldToScreen(point);
    const float r = radius * (zoom > kEpsilon ? zoom : kEpsilon);
    return screen.x >= -r && screen.x <= viewport.x + r
        && screen.y >= -r && screen.y <= viewport.y + r;
}

// ============================================================
//  Camera3D
// ============================================================

void Camera3D::setViewport(float width, float height)
{
    viewport = Vec2(width, height);
    if (height > 0.0f) { aspect = width / height; }
}

void Camera3D::setViewport(const Vec2& size) { setViewport(size.x, size.y); }

Vec3 Camera3D::forward() const
{
    const Vec3 direction = target - position;
    if (direction.lengthSquared() <= kEpsilon) { return Vec3(0.0f, 0.0f, -1.0f); }
    return direction.normalized();
}

Vec3 Camera3D::right() const
{
    const Vec3 side = forward().cross(up);
    if (side.lengthSquared() <= kEpsilon) { return Vec3::right(); }
    return side.normalized();
}

Vec3 Camera3D::upVector() const { return right().cross(forward()); }

Mat4 Camera3D::viewMatrix() const
{
    if ((target - position).lengthSquared() <= kEpsilon) { return Mat4(); }
    return Mat4::lookAt(position, target, up);
}

Mat4 Camera3D::projectionMatrix() const
{
    return Mat4::perspective(fovY, aspect, nearPlane, farPlane);
}

Mat4 Camera3D::viewProjection() const { return projectionMatrix() * viewMatrix(); }

bool Camera3D::worldToScreen(const Vec3& world, Vec2& screen, float* viewDepth) const
{
    const Vec4 clip = viewProjection() * Vec4(world, 1.0f);
    if (clip.w <= kEpsilon) { return false; }   // camera ke peeche

    const float ndcX = clip.x / clip.w;
    const float ndcY = clip.y / clip.w;
    screen.x = (ndcX * 0.5f + 0.5f) * viewport.x;
    screen.y = (1.0f - (ndcY * 0.5f + 0.5f)) * viewport.y;
    if (viewDepth != nullptr) { *viewDepth = clip.w; }
    return true;
}

Ray Camera3D::screenToRay(const Vec2& screen) const
{
    const float ndcX = (screen.x / (viewport.x > kEpsilon ? viewport.x : 1.0f)) * 2.0f - 1.0f;
    const float ndcY = 1.0f - (screen.y / (viewport.y > kEpsilon ? viewport.y : 1.0f)) * 2.0f;

    const float tanHalf = std::tan(fovY * 0.5f);
    const Vec3 direction = right() * (ndcX * aspect * tanHalf)
                         + upVector() * (ndcY * tanHalf)
                         + forward();
    return Ray(position, direction.normalized());
}

void Camera3D::orbit(const Vec3& focus, float distance, float yaw, float pitch)
{
    const float limit = kHalfPi - 0.01f;
    const float clampedPitch = clampValue(pitch, -limit, limit);
    const float horizontal = std::cos(clampedPitch) * distance;
    position = focus + Vec3(horizontal * std::sin(yaw),
                            std::sin(clampedPitch) * distance,
                            horizontal * std::cos(yaw));
    target = focus;
}

void Camera3D::setFollowTarget(const Vec3& focus)
{
    hasFollow_ = true;
    followTarget_ = focus;
}

void Camera3D::clearFollowTarget() { hasFollow_ = false; }

void Camera3D::setFollowSmoothing(float smoothing)
{
    followSmoothing_ = smoothing > 0.0f ? smoothing : 0.0f;
}

void Camera3D::update(float dt)
{
    if (!hasFollow_) { return; }
    const float t = followSmoothing_ <= 0.0f || dt <= 0.0f
                        ? 1.0f
                        : 1.0f - std::exp(-followSmoothing_ * dt);
    const Vec3 step = (followTarget_ - target) * t;
    target += step;
    position += step;
}

} // namespace nova
