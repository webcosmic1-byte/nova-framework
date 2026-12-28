// ============================================================
//  nova::Game camera self-check — Camera2D + Camera3D
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>

using namespace nova;

namespace {
constexpr float kEps = 1e-4f;
constexpr float kPi = 3.14159265358979323846f;
}

NOVA_TEST_MAIN("nova::Game camera")

    // ---- Camera2D: default viewport + worldToScreen ----
    {
        Camera2D camera;
        NOVA_CHECK_NEAR(camera.viewport.x, 800.0f, kEps);
        NOVA_CHECK_NEAR(camera.viewport.y, 600.0f, kEps);
        NOVA_CHECK_NEAR(camera.zoom, 1.0f, kEps);

        // camera origin par -> world (0,0) screen ke beech me
        const Vec2 center = camera.worldToScreen(Vec2::zero());
        NOVA_CHECK_NEAR(center.x, 400.0f, kEps);
        NOVA_CHECK_NEAR(center.y, 300.0f, kEps);

        // +x right, +y up (screen par upar = chhota y)
        NOVA_CHECK_NEAR(camera.worldToScreen(Vec2(100.0f, 0.0f)).x, 500.0f, kEps);
        NOVA_CHECK_NEAR(camera.worldToScreen(Vec2(0.0f, 100.0f)).y, 200.0f, kEps);

        camera.setViewport(1280.0f, 720.0f);
        NOVA_CHECK_NEAR(camera.viewport.x, 1280.0f, kEps);
        NOVA_CHECK_NEAR(camera.screenCenter().y, 360.0f, kEps);

        // round trip: screen -> world -> screen
        camera.position = Vec2(50.0f, -20.0f);
        camera.zoom = 1.5f;
        camera.rotation = 0.6f;
        const Vec2 world(120.0f, 80.0f);
        const Vec2 back = camera.screenToWorld(camera.worldToScreen(world));
        NOVA_CHECK_NEAR(back.x, world.x, 1e-3f);
        NOVA_CHECK_NEAR(back.y, world.y, 1e-3f);
    }

    // ---- Camera2D: position, zoom, rotation ----
    {
        Camera2D camera;
        camera.setViewport(800.0f, 600.0f);
        camera.position = Vec2(100.0f, 50.0f);

        const Vec2 center = camera.worldToScreen(Vec2(100.0f, 50.0f));
        NOVA_CHECK_NEAR(center.x, 400.0f, kEps);
        NOVA_CHECK_NEAR(center.y, 300.0f, kEps);

        camera.zoom = 2.0f;
        NOVA_CHECK_NEAR(camera.worldToScreen(Vec2(150.0f, 50.0f)).x, 500.0f, kEps);   // 50 * 2
        NOVA_CHECK_NEAR(camera.visibleSize().x, 400.0f, kEps);                         // 800 / 2

        camera.zoom = 1.0f;
        camera.position = Vec2::zero();
        camera.rotation = kPi * 0.5f;    // 90 deg
        const Vec2 turned = camera.worldToScreen(Vec2(100.0f, 0.0f));
        NOVA_CHECK_NEAR(turned.x, 400.0f, 1e-3f);
        NOVA_CHECK_NEAR(turned.y, 400.0f, 1e-3f);   // neeche
    }

    // ---- Camera2D: viewProjection worldToScreen se match karta hai ----
    {
        Camera2D camera;
        camera.setViewport(800.0f, 600.0f);
        camera.position = Vec2(30.0f, -10.0f);
        camera.zoom = 1.25f;
        camera.rotation = 0.4f;

        const Mat4 vp = camera.viewProjection();
        const Vec2 points[] = {Vec2(0.0f, 0.0f), Vec2(120.0f, 40.0f), Vec2(-80.0f, 60.0f)};
        for (const Vec2& point : points) {
            const Vec4 clip = vp * Vec4(point.x, point.y, 0.0f, 1.0f);
            const float ndcX = clip.x / clip.w;
            const float ndcY = clip.y / clip.w;
            const Vec2 fromMatrix((ndcX * 0.5f + 0.5f) * 800.0f,
                                  (1.0f - (ndcY * 0.5f + 0.5f)) * 600.0f);
            const Vec2 fromHelper = camera.worldToScreen(point);
            NOVA_CHECK_NEAR(fromMatrix.x, fromHelper.x, 1e-2f);
            NOVA_CHECK_NEAR(fromMatrix.y, fromHelper.y, 1e-2f);
        }
    }

    // ---- Camera2D: follow + smoothing ----
    {
        Camera2D camera;
        camera.setViewport(800.0f, 600.0f);
        camera.follow(Vec2(100.0f, 0.0f));
        camera.update(0.1f);
        NOVA_CHECK_NEAR(camera.position.x, 100.0f, kEps);   // smoothing 0 = turant

        Camera2D smooth;
        smooth.setViewport(800.0f, 600.0f);
        smooth.setFollowSmoothing(10.0f);
        smooth.follow(Vec2(100.0f, 0.0f));
        smooth.update(0.1f);
        NOVA_CHECK_TRUE(smooth.position.x > 0.0f);
        NOVA_CHECK_TRUE(smooth.position.x < 100.0f);
        for (int i = 0; i < 200; ++i) { smooth.update(0.1f); }
        NOVA_CHECK_NEAR(smooth.position.x, 100.0f, 0.01f);

        smooth.clearFollow();
        smooth.update(1.0f);
        NOVA_CHECK_NEAR(smooth.position.x, 100.0f, 0.01f);   // target nahi, wahi raha
    }

    // ---- Camera2D: bounds + visibility ----
    {
        Camera2D camera;
        camera.setViewport(800.0f, 600.0f);
        camera.setBounds(Vec2(0.0f, 0.0f), Vec2(1000.0f, 1000.0f));
        camera.follow(Vec2(5000.0f, 5000.0f));
        camera.update(0.1f);
        NOVA_CHECK_NEAR(camera.position.x, 600.0f, kEps);    // 1000 - 400
        NOVA_CHECK_NEAR(camera.position.y, 700.0f, kEps);    // 1000 - 300

        camera.follow(Vec2(-500.0f, -500.0f));
        camera.update(0.1f);
        NOVA_CHECK_NEAR(camera.position.x, 400.0f, kEps);    // 0 + 400
        NOVA_CHECK_NEAR(camera.position.y, 300.0f, kEps);

        // chhote bounds -> camera beech me
        Camera2D small;
        small.setViewport(800.0f, 600.0f);
        small.setBounds(Vec2(0.0f, 0.0f), Vec2(100.0f, 100.0f));
        small.position = Vec2(900.0f, 900.0f);
        small.update(0.1f);
        NOVA_CHECK_NEAR(small.position.x, 50.0f, kEps);
        NOVA_CHECK_NEAR(small.position.y, 50.0f, kEps);
        small.clearBounds();

        // visibility
        Camera2D view;
        view.setViewport(800.0f, 600.0f);
        NOVA_CHECK_TRUE(view.isVisible(Vec2(0.0f, 0.0f)));
        NOVA_CHECK_TRUE(view.isVisible(Vec2(390.0f, 0.0f)));
        NOVA_CHECK_FALSE(view.isVisible(Vec2(500.0f, 0.0f)));
        NOVA_CHECK_TRUE(view.isVisible(Vec2(450.0f, 0.0f), 100.0f));   // radius se andar
    }

    // ---- Camera3D ----
    {
        Camera3D camera;
        camera.position = Vec3(0.0f, 0.0f, 5.0f);
        camera.target = Vec3::zero();
        camera.setViewport(1280.0f, 720.0f);

        NOVA_CHECK_NEAR(camera.aspect, 1280.0f / 720.0f, 1e-4f);
        NOVA_CHECK_TRUE(camera.forward().approxEquals(Vec3(0.0f, 0.0f, -1.0f), kEps));
        NOVA_CHECK_TRUE(camera.right().approxEquals(Vec3(1.0f, 0.0f, 0.0f), kEps));
        NOVA_CHECK_TRUE(camera.upVector().approxEquals(Vec3(0.0f, 1.0f, 0.0f), kEps));

        NOVA_CHECK_TRUE(camera.viewMatrix().approxEquals(
                Mat4::lookAt(Vec3(0.0f, 0.0f, 5.0f), Vec3::zero(), Vec3::up()), kEps));
        NOVA_CHECK_TRUE(camera.projectionMatrix().approxEquals(
                Mat4::perspective(camera.fovY, camera.aspect, camera.nearPlane, camera.farPlane), kEps));
        NOVA_CHECK_TRUE(camera.viewProjection().approxEquals(
                camera.projectionMatrix() * camera.viewMatrix(), kEps));

        // origin screen ke beech me
        Vec2 screen;
        float depth = 0.0f;
        NOVA_CHECK_TRUE(camera.worldToScreen(Vec3::zero(), screen, &depth));
        NOVA_CHECK_NEAR(screen.x, 640.0f, 1e-2f);
        NOVA_CHECK_NEAR(screen.y, 360.0f, 1e-2f);
        NOVA_CHECK_NEAR(depth, 5.0f, 1e-3f);

        // camera ke peeche wala point -> false
        Vec2 behind;
        NOVA_CHECK_FALSE(camera.worldToScreen(Vec3(0.0f, 0.0f, 10.0f), behind));

        // right side ka point -> screen ke daaye
        NOVA_CHECK_TRUE(camera.worldToScreen(Vec3(1.0f, 0.0f, 0.0f), screen));
        NOVA_CHECK_TRUE(screen.x > 640.0f);

        // screenToRay: beech se seedha forward
        const Ray center = camera.screenToRay(Vec2(640.0f, 360.0f));
        NOVA_CHECK_TRUE(center.origin.approxEquals(Vec3(0.0f, 0.0f, 5.0f), kEps));
        NOVA_CHECK_TRUE(center.direction.approxEquals(Vec3(0.0f, 0.0f, -1.0f), 1e-3f));

        const Ray edge = camera.screenToRay(Vec2(1200.0f, 360.0f));
        NOVA_CHECK_TRUE(edge.direction.x > 0.0f);
        NOVA_CHECK_NEAR(edge.direction.length(), 1.0f, 1e-4f);
    }

    // ---- Camera3D: orbit ----
    {
        Camera3D camera;
        camera.setViewport(1280.0f, 720.0f);
        camera.orbit(Vec3::zero(), 5.0f, 0.0f, 0.0f);
        NOVA_CHECK_TRUE(camera.position.approxEquals(Vec3(0.0f, 0.0f, 5.0f), 1e-3f));
        NOVA_CHECK_TRUE(camera.target.approxEquals(Vec3::zero(), kEps));

        camera.orbit(Vec3::zero(), 5.0f, kPi * 0.5f, 0.0f);
        NOVA_CHECK_TRUE(camera.position.approxEquals(Vec3(5.0f, 0.0f, 0.0f), 1e-3f));

        camera.orbit(Vec3(1.0f, 2.0f, 3.0f), 10.0f, 0.0f, kPi * 0.5f);   // pitch 90 -> upar
        NOVA_CHECK_NEAR(camera.position.y, 12.0f, 0.01f);                // clamp ke baad bhi ~ upar
        NOVA_CHECK_TRUE(camera.target.approxEquals(Vec3(1.0f, 2.0f, 3.0f), kEps));
        NOVA_CHECK_NEAR(camera.position.distance(camera.target), 10.0f, 0.01f);
    }

    // ---- Camera3D: follow ----
    {
        Camera3D camera;
        camera.setViewport(1280.0f, 720.0f);
        camera.position = Vec3(0.0f, 0.0f, 5.0f);
        camera.target = Vec3::zero();
        camera.setFollowTarget(Vec3(10.0f, 0.0f, 0.0f));
        camera.update(0.1f);                                    // smoothing 0 = turant
        NOVA_CHECK_TRUE(camera.target.approxEquals(Vec3(10.0f, 0.0f, 0.0f), kEps));
        NOVA_CHECK_TRUE(camera.position.approxEquals(Vec3(10.0f, 0.0f, 5.0f), kEps));

        Camera3D smooth;
        smooth.position = Vec3(0.0f, 0.0f, 5.0f);
        smooth.setFollowSmoothing(8.0f);
        smooth.setFollowTarget(Vec3(10.0f, 0.0f, 0.0f));
        smooth.update(0.1f);
        NOVA_CHECK_TRUE(smooth.target.x > 0.0f);
        NOVA_CHECK_TRUE(smooth.target.x < 10.0f);
        for (int i = 0; i < 200; ++i) { smooth.update(0.1f); }
        NOVA_CHECK_NEAR(smooth.target.x, 10.0f, 0.01f);
        NOVA_CHECK_NEAR(smooth.position.x, 10.0f, 0.01f);       // position bhi saath chali

        smooth.clearFollowTarget();
        smooth.update(1.0f);
        NOVA_CHECK_NEAR(smooth.target.x, 10.0f, 0.01f);
    }

NOVA_TEST_END()
