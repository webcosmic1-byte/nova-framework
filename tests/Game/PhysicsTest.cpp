// ============================================================
//  nova::Game physics self-check — collision, swept, world step, raycast
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>

using namespace nova;

namespace {
constexpr float kEps = 1e-4f;
}

NOVA_TEST_MAIN("nova::Game physics")

    // ---- Physics::circleCircle ----
    {
        Contact c;
        NOVA_CHECK_TRUE(Physics::circleCircle(Vec2(0.0f, 0.0f), 1.0f, Vec2(1.5f, 0.0f), 1.0f, c));
        NOVA_CHECK_NEAR(c.normal.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(c.normal.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(c.penetration, 0.5f, kEps);

        NOVA_CHECK_FALSE(Physics::circleCircle(Vec2(0.0f, 0.0f), 1.0f, Vec2(5.0f, 0.0f), 1.0f, c));
        // ek hi jagah — normal default (1, 0), penetration = r1 + r2
        NOVA_CHECK_TRUE(Physics::circleCircle(Vec2(0.0f, 0.0f), 1.0f, Vec2(0.0f, 0.0f), 1.0f, c));
        NOVA_CHECK_NEAR(c.penetration, 2.0f, kEps);
    }

    // ---- Physics::boxBox ----
    {
        Contact c;
        NOVA_CHECK_TRUE(Physics::boxBox(Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f),
                                        Vec2(1.5f, 0.0f), Vec2(1.0f, 1.0f), c));
        NOVA_CHECK_NEAR(c.normal.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(c.penetration, 0.5f, kEps);

        // upar se aaya box -> normal upar
        NOVA_CHECK_TRUE(Physics::boxBox(Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f),
                                        Vec2(0.0f, 1.8f), Vec2(1.0f, 1.0f), c));
        NOVA_CHECK_NEAR(c.normal.y, 1.0f, kEps);
        NOVA_CHECK_NEAR(c.penetration, 0.2f, kEps);

        NOVA_CHECK_FALSE(Physics::boxBox(Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f),
                                         Vec2(5.0f, 0.0f), Vec2(1.0f, 1.0f), c));
    }

    // ---- Physics::circleBox ----
    {
        Contact c;
        // box ke baad, circle bahar -> koi takraav nahi
        NOVA_CHECK_FALSE(Physics::circleBox(Vec2(2.0f, 0.0f), 0.5f, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), c));

        // circle box ke right face se chipka hua
        NOVA_CHECK_TRUE(Physics::circleBox(Vec2(1.3f, 0.0f), 0.5f, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), c));
        NOVA_CHECK_NEAR(c.normal.x, -1.0f, kEps);     // circle -> box
        NOVA_CHECK_NEAR(c.penetration, 0.2f, kEps);

        // circle ka center box ke andar
        NOVA_CHECK_TRUE(Physics::circleBox(Vec2(0.5f, 0.0f), 0.1f, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), c));
        NOVA_CHECK_NEAR(c.normal.x, -1.0f, kEps);     // bahar x se nikalega
        NOVA_CHECK_NEAR(c.penetration, 0.6f, kEps);
    }

    // ---- swept: circle vs circle ----
    {
        // A (0,0) r=1 vel (10,0), B (5,0) r=1 — 3 par takrayenge -> t = 0.3
        const SweepHit hit = Physics::sweepCircleCircle(Vec2(0.0f, 0.0f), 1.0f, Vec2(10.0f, 0.0f),
                                                        Vec2(5.0f, 0.0f), 1.0f, Vec2::zero(), 1.0f);
        NOVA_CHECK_TRUE(hit.hit);
        NOVA_CHECK_NEAR(hit.time, 0.3f, kEps);
        NOVA_CHECK_NEAR(hit.normal.x, 1.0f, kEps);

        // door ja raha hai -> hit nahi
        const SweepHit away = Physics::sweepCircleCircle(Vec2(0.0f, 0.0f), 1.0f, Vec2(-10.0f, 0.0f),
                                                         Vec2(5.0f, 0.0f), 1.0f, Vec2::zero(), 1.0f);
        NOVA_CHECK_FALSE(away.hit);

        // pehle se overlap -> time 0
        const SweepHit already = Physics::sweepCircleCircle(Vec2(0.0f, 0.0f), 1.0f, Vec2(10.0f, 0.0f),
                                                            Vec2(1.0f, 0.0f), 1.0f, Vec2::zero(), 1.0f);
        NOVA_CHECK_TRUE(already.hit);
        NOVA_CHECK_NEAR(already.time, 0.0f, kEps);
    }

    // ---- swept: box vs box ----
    {
        // A half (1,1) at (0,0) vel (10,0), B half (1,1) at (10,0): x = 8 par takraav -> t = 0.8
        const SweepHit hit = Physics::sweepBoxBox(Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2(10.0f, 0.0f),
                                                  Vec2(10.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2::zero(), 1.0f);
        NOVA_CHECK_TRUE(hit.hit);
        NOVA_CHECK_NEAR(hit.time, 0.8f, kEps);
        NOVA_CHECK_NEAR(hit.normal.x, 1.0f, kEps);

        const SweepHit miss = Physics::sweepBoxBox(Vec2(0.0f, 5.0f), Vec2(1.0f, 1.0f), Vec2(10.0f, 0.0f),
                                                   Vec2(10.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2::zero(), 1.0f);
        NOVA_CHECK_FALSE(miss.hit);
    }

    // ---- swept: circle vs box ----
    {
        // circle r=0.5 at (0,0) vel (10,0), box at (5,0) half (1,1): x = 3.5 par -> t = 0.35
        const SweepHit face = Physics::sweepCircleBox(Vec2(0.0f, 0.0f), 0.5f, Vec2(10.0f, 0.0f),
                                                      Vec2(5.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2::zero(), 1.0f);
        NOVA_CHECK_TRUE(face.hit);
        NOVA_CHECK_NEAR(face.time, 0.35f, kEps);
        NOVA_CHECK_NEAR(face.normal.x, 1.0f, kEps);

        // kone par takraav: circle (-3,3) vel (10,-10), box (0,0) half (1,1) -> corner (-1,1)
        const SweepHit corner = Physics::sweepCircleBox(Vec2(-3.0f, 3.0f), 0.5f, Vec2(10.0f, -10.0f),
                                                        Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2::zero(), 1.0f);
        NOVA_CHECK_TRUE(corner.hit);
        NOVA_CHECK_NEAR(corner.time, 0.16464f, 1e-3f);
        NOVA_CHECK_NEAR(corner.normal.x, 0.7071f, 1e-3f);
        NOVA_CHECK_NEAR(corner.normal.y, -0.7071f, 1e-3f);

        // bina takraav
        const SweepHit miss = Physics::sweepCircleBox(Vec2(0.0f, 5.0f), 0.5f, Vec2(10.0f, 0.0f),
                                                      Vec2(5.0f, 0.0f), Vec2(1.0f, 1.0f), Vec2::zero(), 1.0f);
        NOVA_CHECK_FALSE(miss.hit);
    }

    // ---- world: gravity + static body ----
    {
        PhysicsWorld world;
        Body& ball = world.addCircle(Vec2(0.0f, 10.0f), 0.5f, 1.0f);
        Body& ground = world.addStaticBox(Vec2(0.0f, -1.0f), Vec2(10.0f, 1.0f));

        NOVA_CHECK_TRUE(ground.isStatic());
        NOVA_CHECK_EQ(world.bodyCount(), 2u);

        world.step(0.1f);
        NOVA_CHECK_NEAR(ball.velocity.y, -0.98f, kEps);     // g * dt
        NOVA_CHECK_NEAR(ball.position.y, 9.902f, kEps);     // 10 - 0.98 * 0.1
        NOVA_CHECK_NEAR(ground.position.y, -1.0f, kEps);    // static hilta nahi
        NOVA_CHECK_NEAR(ball.position.x, 0.0f, kEps);

        NOVA_CHECK_NEAR(world.body(0).position.y, ball.position.y, 1e-6f);
    }

    // ---- world: force + damping ----
    {
        PhysicsWorld world;
        world.gravity = Vec2::zero();
        Body& body = world.addCircle(Vec2::zero(), 0.5f, 2.0f);   // mass 2 -> a = F / 2

        body.applyForce(Vec2(10.0f, 0.0f));                       // a = 5
        world.step(0.1f);
        NOVA_CHECK_NEAR(body.velocity.x, 0.5f, kEps);
        NOVA_CHECK_NEAR(body.position.x, 0.05f, kEps);

        body.applyImpulse(Vec2(2.0f, 0.0f));                      // dv = 2 / 2 = 1
        NOVA_CHECK_NEAR(body.velocity.x, 1.5f, kEps);

        Body& damped = world.addCircle(Vec2(0.0f, 10.0f), 0.5f, 1.0f);
        damped.velocity = Vec2(10.0f, 0.0f);
        damped.linearDamping = 1.0f;
        world.step(0.1f);
        NOVA_CHECK_NEAR(damped.velocity.x, 10.0f / 1.1f, kEps);
    }

    // ---- world: circle-circle collision (same mass, restitution 1 -> velocity exchange) ----
    {
        PhysicsWorld world;
        world.gravity = Vec2::zero();

        Body& a = world.addCircle(Vec2(0.0f, 0.0f), 1.0f, 1.0f);
        Body& b = world.addCircle(Vec2(1.5f, 0.0f), 1.0f, 1.0f);
        a.restitution = 1.0f;
        b.restitution = 1.0f;
        a.friction = 0.0f;
        b.friction = 0.0f;
        a.velocity = Vec2(2.0f, 0.0f);

        world.step(0.1f);

        NOVA_CHECK_EQ(world.contacts().size(), 1u);
        if (!world.contacts().empty()) {
            NOVA_CHECK_NEAR(world.contacts()[0].normal.x, 1.0f, kEps);
        }
        NOVA_CHECK_NEAR(a.velocity.x, 0.0f, kEps);   // speed B ko chali gayi
        NOVA_CHECK_NEAR(b.velocity.x, 2.0f, kEps);

        // position correction ne dono ko alag kiya
        NOVA_CHECK_TRUE(a.position.x < 0.2f);
        NOVA_CHECK_TRUE(b.position.x > 1.5f);
        NOVA_CHECK_TRUE(a.position.distance(b.position) > 1.5f);
    }

    // ---- world: ball ground par gir kar rukta hai ----
    {
        PhysicsWorld world;
        world.addStaticBox(Vec2(0.0f, -1.0f), Vec2(10.0f, 1.0f));   // upar ka surface y = 0
        Body& ball = world.addCircle(Vec2(0.0f, 2.0f), 0.5f, 1.0f);
        ball.restitution = 0.0f;

        for (int i = 0; i < 300; ++i) { world.step(1.0f / 60.0f); }

        NOVA_CHECK_TRUE(ball.position.y > 0.3f);
        NOVA_CHECK_TRUE(ball.position.y < 0.75f);
        NOVA_CHECK_TRUE(std::fabs(ball.velocity.y) < 1.0f);
        NOVA_CHECK_NEAR(ball.position.x, 0.0f, kEps);
    }

    // ---- world: box ground par rukta hai ----
    {
        PhysicsWorld world;
        world.addStaticBox(Vec2(0.0f, -1.0f), Vec2(10.0f, 1.0f));
        Body& box = world.addBox(Vec2(0.0f, 2.0f), Vec2(0.5f, 0.5f), 1.0f);
        box.restitution = 0.0f;

        for (int i = 0; i < 300; ++i) { world.step(1.0f / 60.0f); }

        NOVA_CHECK_TRUE(box.position.y > 0.3f);
        NOVA_CHECK_TRUE(box.position.y < 0.75f);
    }

    // ---- Body helpers ----
    {
        Body circle;
        circle.shape = Shape::Circle;
        circle.position = Vec2(0.0f, 0.0f);
        circle.radius = 2.0f;
        NOVA_CHECK_TRUE(circle.contains(Vec2(1.0f, 1.0f)));
        NOVA_CHECK_FALSE(circle.contains(Vec2(3.0f, 0.0f)));
        NOVA_CHECK_NEAR(circle.area(), 3.14159265f * 4.0f, 1e-3f);

        Body box;
        box.shape = Shape::Box;
        box.halfExtents = Vec2(1.0f, 2.0f);
        NOVA_CHECK_TRUE(box.contains(Vec2(1.0f, 2.0f)));
        NOVA_CHECK_FALSE(box.contains(Vec2(1.5f, 0.0f)));
        NOVA_CHECK_NEAR(box.area(), 8.0f, kEps);
    }

    // ---- raycast ----
    {
        PhysicsWorld world;
        world.addCircle(Vec2(5.0f, 0.0f), 1.0f, 0.0f);     // static circle (index 0)
        world.addBox(Vec2(0.0f, 10.0f), Vec2(1.0f, 1.0f), 0.0f);   // static box (index 1)

        RaycastHit hit;
        NOVA_CHECK_TRUE(world.raycast(Vec2(0.0f, 0.0f), Vec2(1.0f, 0.0f), 20.0f, hit));
        NOVA_CHECK_EQ(hit.body, 0);
        NOVA_CHECK_NEAR(hit.distance, 4.0f, kEps);
        NOVA_CHECK_NEAR(hit.point.x, 4.0f, kEps);
        NOVA_CHECK_NEAR(hit.normal.x, -1.0f, kEps);         // circle ki taraf se wapas

        // circle ke aar-paar — box upar hai
        RaycastHit boxHit;
        NOVA_CHECK_TRUE(world.raycast(Vec2(0.0f, 15.0f), Vec2(0.0f, -1.0f), 20.0f, boxHit));
        NOVA_CHECK_EQ(boxHit.body, 1);
        NOVA_CHECK_NEAR(boxHit.distance, 4.0f, kEps);
        NOVA_CHECK_NEAR(boxHit.normal.y, 1.0f, kEps);

        RaycastHit miss;
        NOVA_CHECK_FALSE(world.raycast(Vec2(0.0f, 0.0f), Vec2(-1.0f, 0.0f), 20.0f, miss));
        NOVA_CHECK_FALSE(world.raycast(Vec2(0.0f, 0.0f), Vec2::zero(), 20.0f, miss));
        NOVA_CHECK_FALSE(world.raycast(Vec2(0.0f, 0.0f), Vec2(1.0f, 0.0f), 2.0f, miss));

        world.clear();
        NOVA_CHECK_EQ(world.bodyCount(), 0u);
    }

NOVA_TEST_END()
