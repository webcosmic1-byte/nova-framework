// ============================================================
//  nova::Game camera — chhota example (Camera2D + Camera3D)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_camera_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>

int main()
{
    // ---- Camera2D: follow + zoom + world <-> screen ----
    nova::Camera2D camera;
    camera.setViewport(1280.0f, 720.0f);
    camera.zoom = 2.0f;
    camera.setFollowSmoothing(8.0f);
    camera.follow(nova::Vec2(100.0f, 0.0f));

    std::cout << "Start         : camera=" << camera.position.toString() << "\n";
    for (int i = 0; i < 60; ++i) { camera.update(1.0f / 60.0f); }
    std::cout << "After 1s      : camera=" << camera.position.toString()
              << " visible=" << camera.visibleSize().toString() << "\n";

    const nova::Vec2 player(120.0f, 40.0f);
    const nova::Vec2 screen = camera.worldToScreen(player);
    const nova::Vec2 back = camera.screenToWorld(screen);
    std::cout << "Player screen : " << screen.toString()
              << " -> world " << back.toString() << "\n";
    std::cout << "Visible?      : " << (camera.isVisible(player) ? "yes" : "no")
              << ", far point: " << (camera.isVisible(nova::Vec2(5000.0f, 0.0f)) ? "yes" : "no") << "\n";

    // bounds
    camera.setBounds(nova::Vec2(0.0f, 0.0f), nova::Vec2(1000.0f, 500.0f));
    camera.follow(nova::Vec2(5000.0f, 5000.0f));
    camera.update(0.1f);
    std::cout << "Bounds clamp  : camera=" << camera.position.toString() << "\n";

    // ---- Camera3D: orbit + projection ----
    nova::Camera3D camera3d;
    camera3d.setViewport(1280.0f, 720.0f);
    camera3d.orbit(nova::Vec3::zero(), 8.0f, 0.6f, 0.4f);
    std::cout << "Camera3D      : pos=" << camera3d.position.toString()
              << " target=" << camera3d.target.toString() << "\n";
    std::cout << "Forward       : " << camera3d.forward().toString() << "\n";

    nova::Vec2 point;
    float depth = 0.0f;
    if (camera3d.worldToScreen(nova::Vec3::zero(), point, &depth)) {
        std::cout << "Origin screen : " << point.toString() << " depth=" << depth << "\n";
    }
    if (!camera3d.worldToScreen(nova::Vec3(0.0f, 0.0f, 20.0f), point)) {
        std::cout << "Behind camera : point rejected\n";
    }

    const nova::Ray ray = camera3d.screenToRay(nova::Vec2(640.0f, 360.0f));
    std::cout << "Center ray    : origin=" << ray.origin.toString()
              << " dir=" << ray.direction.toString() << "\n";
    std::cout << "Ray forward?  : "
              << (ray.direction.approxEquals(camera3d.forward(), 1e-3f) ? "yes" : "no") << "\n";

    // follow
    camera3d.setFollowSmoothing(6.0f);
    camera3d.setFollowTarget(nova::Vec3(5.0f, 0.0f, 0.0f));
    for (int i = 0; i < 60; ++i) { camera3d.update(1.0f / 60.0f); }
    std::cout << "Follow        : target=" << camera3d.target.toString()
              << " pos=" << camera3d.position.toString() << "\n";
    return 0;
}
