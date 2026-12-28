#pragma once

#include <nova/Game/Mat4.hpp>
#include <nova/Game/Shapes.hpp>
#include <nova/Game/Vec2.hpp>
#include <nova/Game/Vec3.hpp>

namespace nova {

// ============================================================
//  nova::Game camera — Camera2D + Camera3D
//
//  Usage (2D):
//      nova::Camera2D camera;
//      camera.setViewport(1280.0f, 720.0f);
//      camera.zoom = 2.0f;
//      camera.follow(nova::Vec2(100.0f, 50.0f));     // player
//      camera.setFollowSmoothing(8.0f);              // 0 = turant
//      camera.update(dt);
//
//      nova::Vec2 screen = camera.worldToScreen(playerPos);   // pixels (y neeche)
//      nova::Vec2 world  = camera.screenToWorld(mousePos);
//      nova::Mat4 vp = camera.viewProjection();
//
//  Usage (3D):
//      nova::Camera3D camera;
//      camera.position = nova::Vec3(0.0f, 3.0f, 8.0f);
//      camera.target = nova::Vec3(0.0f, 1.0f, 0.0f);
//      camera.setViewport(1280.0f, 720.0f);          // aspect bhi set
//      camera.orbit(focus, 8.0f, yaw, pitch);        // focus ke around ghoomna
//
//      nova::Vec2 screen; float depth;
//      if (camera.worldToScreen(point, screen, &depth)) { ... }
//      nova::Ray ray = camera.screenToRay(mousePos);  // picking
//
//  Matrices y-up NDC (OpenGL jaisa) dete hain; worldToScreen/screenToWorld
//  pixel coordinates (y neeche) me kaam karte hain.
// ============================================================

class Camera2D {
public:
    Vec2 position;                            // world me camera ka center
    float zoom = 1.0f;                        // 1 = 1 world unit = 1 pixel
    float rotation = 0.0f;                    // radians (camera ka ghoomna)
    Vec2 viewport = Vec2(800.0f, 600.0f);     // screen size (pixels)

    void setViewport(float width, float height);
    void setViewport(const Vec2& size);

    // ---- matrices ----
    Mat4 viewMatrix() const;                  // world -> view
    Mat4 projectionMatrix() const;            // view -> NDC (orthographic)
    Mat4 viewProjection() const;

    // ---- screen <-> world (pixels, y neeche) ----
    Vec2 worldToScreen(const Vec2& world) const;
    Vec2 screenToWorld(const Vec2& screen) const;

    // ---- follow ----
    void follow(const Vec2& target);          // is point ke peeche chalega
    void clearFollow();
    void setFollowSmoothing(float smoothing); // 0 = turant, bada = slow
    float followSmoothing() const { return followSmoothing_; }

    // camera position ko is box ke andar rakho (world units)
    void setBounds(const Vec2& min, const Vec2& max);
    void clearBounds();
    void update(float dt);

    // ---- helpers ----
    Vec2 visibleSize() const;                 // world units jo screen par dikhte hain
    Vec2 screenCenter() const { return viewport * 0.5f; }
    bool isVisible(const Vec2& point, float radius = 0.0f) const;

private:
    bool hasTarget_ = false;
    Vec2 target_;
    float followSmoothing_ = 0.0f;
    bool hasBounds_ = false;
    Vec2 boundsMin_;
    Vec2 boundsMax_;
};

class Camera3D {
public:
    Vec3 position = Vec3(0.0f, 0.0f, 5.0f);
    Vec3 target = Vec3::zero();               // jahan dekh raha hai
    Vec3 up = Vec3::up();

    float fovY = 1.04719755f;                 // 60 degrees (radians)
    float nearPlane = 0.1f;
    float farPlane = 1000.0f;
    float aspect = 16.0f / 9.0f;
    Vec2 viewport = Vec2(1280.0f, 720.0f);

    void setViewport(float width, float height);
    void setViewport(const Vec2& size);

    Vec3 forward() const;
    Vec3 right() const;
    Vec3 upVector() const;

    Mat4 viewMatrix() const;
    Mat4 projectionMatrix() const;
    Mat4 viewProjection() const;

    // world -> screen pixels (y neeche). false = point camera ke peeche hai
    bool worldToScreen(const Vec3& world, Vec2& screen, float* viewDepth = nullptr) const;
    // screen pixel -> world ray (mouse picking)
    Ray screenToRay(const Vec2& screen) const;

    // focus ke around camera ko rakho (distance, yaw, pitch radians)
    void orbit(const Vec3& focus, float distance, float yaw, float pitch);

    // ---- follow (smoothing) ----
    void setFollowTarget(const Vec3& focus);
    void clearFollowTarget();
    void setFollowSmoothing(float smoothing);
    void update(float dt);

private:
    bool hasFollow_ = false;
    Vec3 followTarget_;
    float followSmoothing_ = 0.0f;
};

} // namespace nova
