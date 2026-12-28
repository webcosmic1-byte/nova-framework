// ============================================================
//  nova::Game shapes self-check — AABB / Sphere / Plane / Ray / OBB
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>

using namespace nova;

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kHalfPi = kPi * 0.5f;
constexpr float kEps = 1e-4f;
} // namespace

NOVA_TEST_MAIN("nova::Game shapes")

    // ---- AABB ----
    {
        const AABB box(Vec3(-1.0f, -1.0f, -1.0f), Vec3(1.0f, 1.0f, 1.0f));
        NOVA_CHECK_TRUE(box.isValid());
        NOVA_CHECK_NEAR(box.volume(), 8.0f, kEps);
        NOVA_CHECK_NEAR(box.surfaceArea(), 24.0f, kEps);
        NOVA_CHECK_NEAR(box.center().x, 0.0f, kEps);
        NOVA_CHECK_NEAR(box.size().y, 2.0f, kEps);
        NOVA_CHECK_NEAR(box.halfSize().z, 1.0f, kEps);

        NOVA_CHECK_TRUE(box.contains(Vec3(0.5f, 0.5f, 0.5f)));
        NOVA_CHECK_FALSE(box.contains(Vec3(2.0f, 0.0f, 0.0f)));
        NOVA_CHECK_TRUE(box.contains(AABB(Vec3(-0.5f, -0.5f, -0.5f), Vec3(0.5f, 0.5f, 0.5f))));
        NOVA_CHECK_FALSE(box.contains(AABB(Vec3(-2.0f, -2.0f, -2.0f), Vec3(0.5f, 0.5f, 0.5f))));

        NOVA_CHECK_TRUE(box.intersects(AABB(Vec3(0.0f, 0.0f, 0.0f), Vec3(2.0f, 2.0f, 2.0f))));
        NOVA_CHECK_FALSE(box.intersects(AABB(Vec3(5.0f, 5.0f, 5.0f), Vec3(6.0f, 6.0f, 6.0f))));

        NOVA_CHECK_NEAR(box.closestPoint(Vec3(5.0f, 0.0f, 0.0f)).x, 1.0f, kEps);

        AABB grown = box;
        grown.expand(Vec3(3.0f, 0.0f, 0.0f));
        NOVA_CHECK_NEAR(grown.max.x, 3.0f, kEps);
        NOVA_CHECK_NEAR(grown.min.x, -1.0f, kEps);

        NOVA_CHECK_NEAR(box.expanded(1.0f).max.x, 2.0f, kEps);
        NOVA_CHECK_NEAR(box.merged(AABB(Vec3(0.0f, 0.0f, 0.0f), Vec3(3.0f, 3.0f, 3.0f))).max.x, 3.0f, kEps);

        NOVA_CHECK_TRUE(AABB::fromCenterSize(Vec3::zero(), Vec3(2.0f, 2.0f, 2.0f)).approxEquals(box, kEps));
        NOVA_CHECK_TRUE(AABB::fromPoints(Vec3(1.0f, 1.0f, 1.0f), Vec3(-1.0f, -1.0f, -1.0f)).approxEquals(box, kEps));

        // ray
        float hit = -1.0f;
        NOVA_CHECK_TRUE(box.intersects(Ray(Vec3(0.0f, 0.0f, 5.0f), Vec3(0.0f, 0.0f, -1.0f)), &hit));
        NOVA_CHECK_NEAR(hit, 4.0f, kEps);
        NOVA_CHECK_FALSE(box.intersects(Ray(Vec3(5.0f, 5.0f, 5.0f), Vec3(0.0f, 0.0f, -1.0f))));
        NOVA_CHECK_TRUE(box.intersects(Ray(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f)), &hit));
        NOVA_CHECK_NEAR(hit, 0.0f, kEps);   // origin andar hai
    }

    // ---- Sphere ----
    {
        const Sphere sphere(Vec3::zero(), 1.0f);
        NOVA_CHECK_TRUE(sphere.contains(Vec3(0.5f, 0.0f, 0.0f)));
        NOVA_CHECK_FALSE(sphere.contains(Vec3(2.0f, 0.0f, 0.0f)));
        NOVA_CHECK_TRUE(sphere.contains(Sphere(Vec3::zero(), 0.5f)));
        NOVA_CHECK_FALSE(sphere.contains(Sphere(Vec3::zero(), 1.5f)));

        NOVA_CHECK_TRUE(sphere.intersects(Sphere(Vec3(1.5f, 0.0f, 0.0f), 1.0f)));
        NOVA_CHECK_FALSE(sphere.intersects(Sphere(Vec3(5.0f, 0.0f, 0.0f), 1.0f)));

        NOVA_CHECK_TRUE(sphere.intersects(AABB(Vec3(0.5f, 0.5f, 0.5f), Vec3(2.0f, 2.0f, 2.0f))));
        NOVA_CHECK_FALSE(sphere.intersects(AABB(Vec3(2.0f, 2.0f, 2.0f), Vec3(3.0f, 3.0f, 3.0f))));

        float hit = -1.0f;
        NOVA_CHECK_TRUE(sphere.intersects(Ray(Vec3(0.0f, 0.0f, 5.0f), Vec3(0.0f, 0.0f, -1.0f)), &hit));
        NOVA_CHECK_NEAR(hit, 4.0f, kEps);
        NOVA_CHECK_FALSE(sphere.intersects(Ray(Vec3(5.0f, 0.0f, 5.0f), Vec3(0.0f, 0.0f, -1.0f))));
        // andar se nikalta ray
        NOVA_CHECK_TRUE(sphere.intersects(Ray(Vec3::zero(), Vec3(0.0f, 0.0f, 1.0f)), &hit));
        NOVA_CHECK_NEAR(hit, 1.0f, kEps);

        NOVA_CHECK_NEAR(sphere.volume(), 4.18879f, 1e-3f);
        NOVA_CHECK_NEAR(sphere.surfaceArea(), 12.56637f, 1e-3f);
        NOVA_CHECK_NEAR(sphere.closestPoint(Vec3(5.0f, 0.0f, 0.0f)).x, 1.0f, kEps);
    }

    // ---- Plane ----
    {
        const Plane ground = Plane::fromPointNormal(Vec3::zero(), Vec3::up());   // y = 0
        NOVA_CHECK_NEAR(ground.signedDistance(Vec3(0.0f, 5.0f, 0.0f)), 5.0f, kEps);
        NOVA_CHECK_NEAR(ground.signedDistance(Vec3(0.0f, -3.0f, 0.0f)), -3.0f, kEps);
        NOVA_CHECK_NEAR(ground.projectPoint(Vec3(3.0f, 5.0f, 4.0f)).y, 0.0f, kEps);
        NOVA_CHECK_NEAR(ground.flipped().signedDistance(Vec3(0.0f, 5.0f, 0.0f)), -5.0f, kEps);

        NOVA_CHECK_TRUE(ground.intersects(Sphere(Vec3(0.0f, 0.5f, 0.0f), 1.0f)));
        NOVA_CHECK_FALSE(ground.intersects(Sphere(Vec3(0.0f, 5.0f, 0.0f), 1.0f)));

        NOVA_CHECK_TRUE(ground.intersects(AABB(Vec3(-1.0f, -1.0f, -1.0f), Vec3(1.0f, 1.0f, 1.0f))));
        NOVA_CHECK_FALSE(ground.intersects(AABB(Vec3(-1.0f, 2.0f, -1.0f), Vec3(1.0f, 3.0f, 1.0f))));

        float hit = -1.0f;
        NOVA_CHECK_TRUE(ground.intersects(Ray(Vec3(0.0f, 5.0f, 0.0f), Vec3(0.0f, -1.0f, 0.0f)), &hit));
        NOVA_CHECK_NEAR(hit, 5.0f, kEps);
        NOVA_CHECK_FALSE(ground.intersects(Ray(Vec3(0.0f, 5.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f))));
        NOVA_CHECK_FALSE(ground.intersects(Ray(Vec3(0.0f, 5.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f))));

        // teen points se plane: x + y + z = 1
        const Plane diagonal = Plane::fromPoints(Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f));
        NOVA_CHECK_NEAR(diagonal.signedDistance(Vec3::zero()), -0.57735f, 1e-3f);
        NOVA_CHECK_NEAR(diagonal.signedDistance(Vec3(1.0f, 0.0f, 0.0f)), 0.0f, 1e-4f);
        NOVA_CHECK_NEAR(diagonal.projectPoint(Vec3::zero()).length(), 0.57735f, 1e-3f);
    }

    // ---- Ray ----
    {
        const Ray ray(Vec3(0.0f, 0.0f, 5.0f), Vec3(0.0f, 0.0f, -10.0f));
        NOVA_CHECK_TRUE(ray.isValid());
        NOVA_CHECK_NEAR(ray.direction.z, -1.0f, kEps);   // direction unit ban gaya
        NOVA_CHECK_NEAR(ray.pointAt(2.0f).z, 3.0f, kEps);

        const Ray broken(Vec3::zero(), Vec3::zero());
        NOVA_CHECK_FALSE(broken.isValid());
        NOVA_CHECK_FALSE(broken.intersects(Sphere(Vec3::zero(), 1.0f)));

        NOVA_CHECK_TRUE(ray.intersects(Sphere(Vec3::zero(), 1.0f)));
        NOVA_CHECK_TRUE(ray.intersects(AABB(Vec3(-1.0f, -1.0f, -1.0f), Vec3(1.0f, 1.0f, 1.0f))));
        NOVA_CHECK_TRUE(ray.intersects(Plane::fromPointNormal(Vec3::zero(), Vec3(0.0f, 0.0f, 1.0f))));
    }

    // ---- OBB ----
    {
        const Quaternion quarter = Quaternion::fromAxisAngle(Vec3(0.0f, 0.0f, 1.0f), kHalfPi);
        const OBB box(Vec3::zero(), Vec3(1.0f, 1.0f, 1.0f), quarter);

        // 90 deg ghuma hua -> local x axis world y par
        NOVA_CHECK_NEAR(box.axis(0).y, 1.0f, kEps);
        NOVA_CHECK_NEAR(box.axis(1).x, -1.0f, kEps);
        NOVA_CHECK_NEAR(box.volume(), 8.0f, kEps);
        NOVA_CHECK_NEAR(box.surfaceArea(), 24.0f, kEps);

        NOVA_CHECK_TRUE(box.contains(Vec3(0.0f, 0.9f, 0.0f)));
        NOVA_CHECK_FALSE(box.contains(Vec3(1.1f, 0.0f, 0.0f)));

        NOVA_CHECK_TRUE(box.toAABB().approxEquals(AABB(Vec3(-1.0f, -1.0f, -1.0f), Vec3(1.0f, 1.0f, 1.0f)), kEps));

        float hit = -1.0f;
        NOVA_CHECK_TRUE(box.intersects(Ray(Vec3(0.0f, 0.0f, 5.0f), Vec3(0.0f, 0.0f, -1.0f)), &hit));
        NOVA_CHECK_NEAR(hit, 4.0f, kEps);
        NOVA_CHECK_FALSE(box.intersects(Ray(Vec3(5.0f, 5.0f, 5.0f), Vec3(0.0f, 0.0f, -1.0f))));

        NOVA_CHECK_TRUE(box.intersects(Sphere(Vec3(0.5f, 0.5f, 0.0f), 0.1f)));
        NOVA_CHECK_FALSE(box.intersects(Sphere(Vec3(5.0f, 5.0f, 0.0f), 0.5f)));
        NOVA_CHECK_NEAR(box.closestPoint(Vec3(5.0f, 0.0f, 0.0f)).x, 1.0f, kEps);

        // 45 deg ghuma box
        const OBB rotated(Vec3::zero(), Vec3(1.0f, 1.0f, 1.0f),
                          Quaternion::fromAxisAngle(Vec3(0.0f, 0.0f, 1.0f), kPi * 0.25f));
        NOVA_CHECK_TRUE(rotated.intersects(AABB(Vec3(-0.5f, -0.5f, -0.5f), Vec3(0.5f, 0.5f, 0.5f))));
        NOVA_CHECK_FALSE(rotated.intersects(AABB(Vec3(10.0f, 10.0f, 10.0f), Vec3(11.0f, 11.0f, 11.0f))));
        NOVA_CHECK_NEAR(rotated.toAABB().halfSize().x, std::sqrt(2.0f), 1e-3f);

        // do OBB
        const OBB left(Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 1.0f, 1.0f));
        NOVA_CHECK_TRUE(left.intersects(OBB(Vec3(1.5f, 0.0f, 0.0f), Vec3(1.0f, 1.0f, 1.0f))));
        NOVA_CHECK_FALSE(left.intersects(OBB(Vec3(2.5f, 0.0f, 0.0f), Vec3(1.0f, 1.0f, 1.0f))));
        NOVA_CHECK_TRUE(left.intersects(OBB(Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 1.0f, 1.0f), quarter)));

        // AABB se OBB
        const OBB fromBox = OBB::fromAABB(AABB(Vec3(-1.0f, -2.0f, -3.0f), Vec3(1.0f, 2.0f, 3.0f)));
        NOVA_CHECK_TRUE(fromBox.approxEquals(OBB(Vec3::zero(), Vec3(1.0f, 2.0f, 3.0f)), kEps));
    }

NOVA_TEST_END()
