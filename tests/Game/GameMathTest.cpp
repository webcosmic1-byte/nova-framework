// ============================================================
//  nova::Game math self-check — Vec2 / Vec3 / Vec4 / Mat3 / Mat4 /
//  Quaternion / Transform
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>
#include <string>

using namespace nova;

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kHalfPi = kPi * 0.5f;
constexpr float kEps = 1e-4f;
} // namespace

NOVA_TEST_MAIN("nova::Game math")

    // ---- Vec2 ----
    {
        const Vec2 a(3.0f, 4.0f);
        NOVA_CHECK_NEAR(a.length(), 5.0f, kEps);
        NOVA_CHECK_NEAR(a.lengthSquared(), 25.0f, kEps);
        NOVA_CHECK_NEAR(a.dot(Vec2(1.0f, 2.0f)), 11.0f, kEps);
        NOVA_CHECK_NEAR(Vec2(1.0f, 0.0f).cross(Vec2(0.0f, 1.0f)), 1.0f, kEps);

        const Vec2 unit = a.normalized();
        NOVA_CHECK_NEAR(unit.x, 0.6f, kEps);
        NOVA_CHECK_NEAR(unit.y, 0.8f, kEps);
        NOVA_CHECK_NEAR(unit.length(), 1.0f, kEps);

        // zero vector normalize -> false, vector wahi rehta hai
        Vec2 zero = Vec2::zero();
        NOVA_CHECK_FALSE(zero.normalize());
        NOVA_CHECK_TRUE(zero == Vec2::zero());
        NOVA_CHECK_TRUE(zero.normalized().isZero());

        // lerp
        const Vec2 mid = Vec2(0.0f, 0.0f).lerp(Vec2(10.0f, 20.0f), 0.5f);
        NOVA_CHECK_NEAR(mid.x, 5.0f, kEps);
        NOVA_CHECK_NEAR(mid.y, 10.0f, kEps);

        // rotated: (1,0) 90 deg -> (0,1)
        const Vec2 turned = Vec2(1.0f, 0.0f).rotated(kHalfPi);
        NOVA_CHECK_NEAR(turned.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(turned.y, 1.0f, kEps);
        NOVA_CHECK_NEAR(Vec2::fromAngle(kHalfPi).y, 1.0f, kEps);

        // angle / angleTo
        NOVA_CHECK_NEAR(Vec2(1.0f, 0.0f).angleTo(Vec2(0.0f, 1.0f)), kHalfPi, kEps);
        NOVA_CHECK_NEAR(Vec2(0.0f, 1.0f).angle(), kHalfPi, kEps);

        // reflected across the x axis (normal = up)
        const Vec2 bounced = Vec2(1.0f, -1.0f).reflected(Vec2::up());
        NOVA_CHECK_NEAR(bounced.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(bounced.y, 1.0f, kEps);

        // clamped / withLength / distance
        NOVA_CHECK_NEAR(Vec2(3.0f, 4.0f).clamped(1.0f).length(), 1.0f, kEps);
        NOVA_CHECK_NEAR(Vec2(3.0f, 4.0f).withLength(10.0f).length(), 10.0f, kEps);
        NOVA_CHECK_NEAR(Vec2(0.0f, 0.0f).distance(Vec2(3.0f, 4.0f)), 5.0f, kEps);

        // operators
        const Vec2 sum = Vec2(1.0f, 2.0f) + Vec2(3.0f, 4.0f);
        NOVA_CHECK_NEAR(sum.x, 4.0f, kEps);
        NOVA_CHECK_NEAR(sum.y, 6.0f, kEps);
        NOVA_CHECK_NEAR((Vec2(4.0f, 6.0f) - Vec2(1.0f, 2.0f)).x, 3.0f, kEps);
        NOVA_CHECK_NEAR((Vec2(2.0f, 3.0f) * 2.0f).x, 4.0f, kEps);
        NOVA_CHECK_NEAR((2.0f * Vec2(2.0f, 3.0f)).y, 6.0f, kEps);
        NOVA_CHECK_NEAR((Vec2(4.0f, 6.0f) / 2.0f).y, 3.0f, kEps);
        NOVA_CHECK_NEAR((-Vec2(2.0f, 3.0f)).x, -2.0f, kEps);
        NOVA_CHECK_NEAR(Vec2(5.0f, 6.0f)[1], 6.0f, kEps);
        NOVA_CHECK_TRUE(Vec2(1.0f, 2.0f).approxEquals(Vec2(1.0f, 2.0f)));
        NOVA_CHECK_FALSE(Vec2(1.0f, 2.0f).approxEquals(Vec2(1.0f, 2.5f)));
        NOVA_CHECK_TRUE(Vec2(1.0f, 2.0f).toString().find('(') != std::string::npos);
    }

    // ---- Vec3 ----
    {
        const Vec3 x = Vec3::right();
        const Vec3 y = Vec3::up();
        const Vec3 z = x.cross(y);
        NOVA_CHECK_NEAR(z.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(z.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(z.z, 1.0f, kEps);
        NOVA_CHECK_NEAR(Vec3(1.0f, 2.0f, 3.0f).dot(Vec3(4.0f, 5.0f, 6.0f)), 32.0f, kEps);
        NOVA_CHECK_NEAR(Vec3(3.0f, 4.0f, 12.0f).length(), 13.0f, kEps);

        const Vec3 unit = Vec3(0.0f, 3.0f, 4.0f).normalized();
        NOVA_CHECK_NEAR(unit.length(), 1.0f, kEps);
        NOVA_CHECK_NEAR(unit.z, 0.8f, kEps);
        NOVA_CHECK_FALSE(Vec3::zero().normalize());

        // rotate (1,0,0) around up by 90 deg -> (0,0,-1)
        const Vec3 turned = Vec3(1.0f, 0.0f, 0.0f).rotatedAround(Vec3::up(), kHalfPi);
        NOVA_CHECK_NEAR(turned.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(turned.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(turned.z, -1.0f, kEps);

        NOVA_CHECK_NEAR(Vec3(1.0f, 0.0f, 0.0f).angleTo(Vec3(0.0f, 1.0f, 0.0f)), kHalfPi, kEps);

        // reflection across the ground plane
        const Vec3 bounced = Vec3(1.0f, -1.0f, 0.0f).reflected(Vec3::up());
        NOVA_CHECK_NEAR(bounced.y, 1.0f, kEps);

        // projection
        const Vec3 projected = Vec3(2.0f, 3.0f, 0.0f).projectedOnto(Vec3(1.0f, 0.0f, 0.0f));
        NOVA_CHECK_NEAR(projected.x, 2.0f, kEps);
        NOVA_CHECK_NEAR(projected.y, 0.0f, kEps);

        // component wise
        const Vec3 low = Vec3(1.0f, 5.0f, 3.0f).componentMin(Vec3(4.0f, 2.0f, 6.0f));
        NOVA_CHECK_NEAR(low.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(low.y, 2.0f, kEps);
        NOVA_CHECK_NEAR(low.z, 3.0f, kEps);
        NOVA_CHECK_NEAR(Vec3(-2.0f, 3.0f, -4.0f).abs().z, 4.0f, kEps);

        // component wise multiply + lerp
        const Vec3 scaled = Vec3(1.0f, 2.0f, 3.0f) * Vec3(2.0f, 2.0f, 2.0f);
        NOVA_CHECK_NEAR(scaled.z, 6.0f, kEps);
        const Vec3 mid = Vec3::zero().lerp(Vec3(2.0f, 4.0f, 6.0f), 0.5f);
        NOVA_CHECK_NEAR(mid.y, 2.0f, kEps);
        NOVA_CHECK_NEAR(Vec3(0.0f, 0.0f, 0.0f).distance(Vec3(1.0f, 2.0f, 2.0f)), 3.0f, kEps);
        NOVA_CHECK_NEAR(Vec3(0.0f, 0.0f, 0.0f).moveTowards(Vec3(10.0f, 0.0f, 0.0f), 3.0f).x, 3.0f, kEps);
        NOVA_CHECK_NEAR(Vec3(1.0f, 2.0f, 3.0f)[2], 3.0f, kEps);
        NOVA_CHECK_TRUE(Vec3::forward().z < 0.0f);
    }

    // ---- Vec4 ----
    {
        const Vec4 v(1.0f, 2.0f, 3.0f, 1.0f);
        NOVA_CHECK_NEAR(v.length(), std::sqrt(15.0f), kEps);
        NOVA_CHECK_NEAR(v.xyz().z, 3.0f, kEps);
        NOVA_CHECK_NEAR(Vec4::point(Vec3(1.0f, 2.0f, 3.0f)).w, 1.0f, kEps);
        NOVA_CHECK_NEAR(Vec4::direction(Vec3(1.0f, 2.0f, 3.0f)).w, 0.0f, kEps);
        NOVA_CHECK_NEAR(Vec4(3.0f, 0.0f, 0.0f, 4.0f).normalized().length(), 1.0f, kEps);
        NOVA_CHECK_NEAR(v.dot(Vec4(1.0f, 1.0f, 1.0f, 1.0f)), 7.0f, kEps);
        NOVA_CHECK_NEAR(v[3], 1.0f, kEps);
        NOVA_CHECK_NEAR(Vec4::zero().lerp(Vec4(2.0f, 2.0f, 2.0f, 2.0f), 0.25f).x, 0.5f, kEps);
    }

    // ---- Mat3 ----
    {
        const Mat3 identity = Mat3::identity();
        const Mat3 translation = Mat3::translation(10.0f, 20.0f);
        const Mat3 rotation = Mat3::rotation(kHalfPi);
        const Mat3 scaling = Mat3::scaling(2.0f, 3.0f);

        const Vec2 moved = translation.transformPoint(Vec2(1.0f, 2.0f));
        NOVA_CHECK_NEAR(moved.x, 11.0f, kEps);
        NOVA_CHECK_NEAR(moved.y, 22.0f, kEps);

        // direction par translation ka asar nahi
        const Vec2 direction = translation.transformDirection(Vec2(1.0f, 2.0f));
        NOVA_CHECK_NEAR(direction.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(direction.y, 2.0f, kEps);

        const Vec2 turned = rotation.transformPoint(Vec2(1.0f, 0.0f));
        NOVA_CHECK_NEAR(turned.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(turned.y, 1.0f, kEps);

        const Vec2 scaled = scaling.transformPoint(Vec2(1.0f, 2.0f));
        NOVA_CHECK_NEAR(scaled.x, 2.0f, kEps);
        NOVA_CHECK_NEAR(scaled.y, 6.0f, kEps);

        NOVA_CHECK_NEAR(rotation.determinant(), 1.0f, kEps);
        NOVA_CHECK_NEAR(translation.determinant(), 1.0f, kEps);
        NOVA_CHECK_NEAR(scaling.determinant(), 6.0f, kEps);

        // pehle rotate, phir move
        const Mat3 combined = translation * rotation;
        const Vec2 point = combined.transformPoint(Vec2(1.0f, 0.0f));
        NOVA_CHECK_NEAR(point.x, 10.0f, kEps);
        NOVA_CHECK_NEAR(point.y, 21.0f, kEps);

        // inverse: M * M^-1 = I
        const Mat3 general = translation * rotation * scaling;
        NOVA_CHECK_TRUE(general.isInvertible());
        NOVA_CHECK_TRUE((general * general.inverse()).approxEquals(identity, kEps));

        // singular matrix -> throw
        NOVA_CHECK_THROWS(Mat3::zero().inverse());
        NOVA_CHECK_FALSE(Mat3::zero().isInvertible());

        NOVA_CHECK_TRUE(Mat3::translation(1.0f, 2.0f).transposed().approxEquals(Mat3::translation(1.0f, 2.0f).transposed()));
        NOVA_CHECK_TRUE(identity == Mat3::identity());
        NOVA_CHECK_FALSE(identity == rotation);
        NOVA_CHECK_TRUE(rotation.transform(Vec3(0.0f, 0.0f, 1.0f)).approxEquals(Vec3(0.0f, 0.0f, 1.0f), kEps));
    }

    // ---- Mat4 ----
    {
        const Mat4 identity = Mat4::identity();
        const Mat4 translation = Mat4::translation(Vec3(1.0f, 2.0f, 3.0f));
        const Vec3 moved = translation.transformPoint(Vec3(10.0f, 20.0f, 30.0f));
        NOVA_CHECK_NEAR(moved.x, 11.0f, kEps);
        NOVA_CHECK_NEAR(moved.y, 22.0f, kEps);
        NOVA_CHECK_NEAR(moved.z, 33.0f, kEps);

        const Vec3 direction = translation.transformDirection(Vec3(10.0f, 20.0f, 30.0f));
        NOVA_CHECK_NEAR(direction.x, 10.0f, kEps);

        const Vec3 turnedZ = Mat4::rotationZ(kHalfPi).transformPoint(Vec3(1.0f, 0.0f, 0.0f));
        NOVA_CHECK_NEAR(turnedZ.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(turnedZ.y, 1.0f, kEps);

        const Vec3 turnedY = Mat4::rotationY(kHalfPi).transformPoint(Vec3(0.0f, 0.0f, 1.0f));
        NOVA_CHECK_NEAR(turnedY.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(turnedY.z, 0.0f, kEps);

        const Vec3 turnedX = Mat4::rotationX(kHalfPi).transformPoint(Vec3(0.0f, 1.0f, 0.0f));
        NOVA_CHECK_NEAR(turnedX.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(turnedX.z, 1.0f, kEps);

        NOVA_CHECK_NEAR(Mat4::scaling(2.0f).transformPoint(Vec3(1.0f, 2.0f, 3.0f)).z, 6.0f, kEps);
        NOVA_CHECK_NEAR(Mat4::rotation(Vec3::up(), kHalfPi).transformPoint(Vec3(1.0f, 0.0f, 0.0f)).z, -1.0f, kEps);
        NOVA_CHECK_NEAR(translation.determinant(), 1.0f, kEps);
        NOVA_CHECK_NEAR(Mat4::scaling(Vec3(2.0f, 3.0f, 4.0f)).determinant(), 24.0f, kEps);

        // inverse
        const Mat4 general = Mat4::translation(Vec3(1.0f, 2.0f, 3.0f)) * Mat4::rotationY(0.7f)
                           * Mat4::scaling(Vec3(2.0f, 2.0f, 2.0f));
        NOVA_CHECK_TRUE(general.isInvertible());
        NOVA_CHECK_TRUE((general * general.inverse()).approxEquals(identity, kEps));
        NOVA_CHECK_THROWS(Mat4::zero().inverse());

        // lookAt: camera (0,0,5) origin ki taraf dekhta hai -> origin (0,0,-5) par aata hai
        const Mat4 view = Mat4::lookAt(Vec3(0.0f, 0.0f, 5.0f), Vec3::zero(), Vec3::up());
        const Vec3 seen = view.transformPoint(Vec3::zero());
        NOVA_CHECK_NEAR(seen.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(seen.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(seen.z, -5.0f, kEps);

        // perspective: near plane -> z = -1, far plane -> z = +1 (NDC)
        const Mat4 projection = Mat4::perspective(kHalfPi, 1.0f, 1.0f, 10.0f);
        NOVA_CHECK_NEAR(projection.transformPoint(Vec3(0.0f, 0.0f, -1.0f)).z, -1.0f, kEps);
        NOVA_CHECK_NEAR(projection.transformPoint(Vec3(0.0f, 0.0f, -10.0f)).z, 1.0f, kEps);
        NOVA_CHECK_THROWS(Mat4::perspective(kHalfPi, 0.0f, 1.0f, 10.0f));

        // orthographic: box ke corners NDC corners par
        const Mat4 ortho = Mat4::orthographic(-1.0f, 1.0f, -1.0f, 1.0f, 0.0f, 10.0f);
        NOVA_CHECK_NEAR(ortho.transformPoint(Vec3(1.0f, 1.0f, -5.0f)).x, 1.0f, kEps);
        NOVA_CHECK_NEAR(ortho.transformPoint(Vec3(1.0f, 1.0f, -5.0f)).z, 0.0f, kEps);

        NOVA_CHECK_TRUE((translation * identity).approxEquals(translation));
        NOVA_CHECK_TRUE(translation.transposed().transposed().approxEquals(translation));
    }

    // ---- Quaternion ----
    {
        const Quaternion identity = Quaternion::identity();
        NOVA_CHECK_NEAR(identity.length(), 1.0f, kEps);
        NOVA_CHECK_TRUE(identity.rotate(Vec3(1.0f, 2.0f, 3.0f)).approxEquals(Vec3(1.0f, 2.0f, 3.0f), kEps));

        // 90 deg around up: (1,0,0) -> (0,0,-1)
        const Quaternion quarter = Quaternion::fromAxisAngle(Vec3::up(), kHalfPi);
        NOVA_CHECK_NEAR(quarter.length(), 1.0f, kEps);
        NOVA_CHECK_NEAR(quarter.angle(), kHalfPi, kEps);
        NOVA_CHECK_NEAR(quarter.axis().y, 1.0f, kEps);

        const Vec3 turned = quarter.rotate(Vec3(1.0f, 0.0f, 0.0f));
        NOVA_CHECK_NEAR(turned.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(turned.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(turned.z, -1.0f, kEps);

        // toMat4 wahi rotation deta hai jo Mat4::rotation deta hai
        NOVA_CHECK_TRUE(quarter.toMat4().approxEquals(Mat4::rotation(Vec3::up(), kHalfPi), kEps));

        // fromRotationMatrix round-trip
        const Quaternion fromMatrix = Quaternion::fromRotationMatrix(Mat4::rotationZ(1.0f));
        NOVA_CHECK_TRUE(fromMatrix.approxEquals(Quaternion::fromAxisAngle(Vec3(0.0f, 0.0f, 1.0f), 1.0f), kEps));

        // conjugate / inverse
        NOVA_CHECK_TRUE((quarter * quarter.conjugate()).approxEquals(identity, kEps));
        NOVA_CHECK_TRUE((quarter * quarter.inverse()).approxEquals(identity, kEps));

        // slerp: identity -> 90 deg, aadha = 45 deg
        const Quaternion half = identity.slerp(quarter, 0.5f);
        const Vec3 halfTurned = half.rotate(Vec3(1.0f, 0.0f, 0.0f));
        NOVA_CHECK_NEAR(halfTurned.x, std::cos(kPi * 0.25f), kEps);
        NOVA_CHECK_NEAR(halfTurned.z, -std::sin(kPi * 0.25f), kEps);

        // nlerp bhi wahi direction deta hai
        NOVA_CHECK_TRUE(half.nlerp(quarter, 0.0f).approxEquals(half, kEps));

        // fromTo
        const Quaternion turn = Quaternion::fromTo(Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f));
        NOVA_CHECK_TRUE(turn.rotate(Vec3(1.0f, 0.0f, 0.0f)).approxEquals(Vec3(0.0f, 1.0f, 0.0f), kEps));

        // ulta vector (180 deg)
        const Quaternion flip = Quaternion::fromTo(Vec3(1.0f, 0.0f, 0.0f), Vec3(-1.0f, 0.0f, 0.0f));
        NOVA_CHECK_TRUE(flip.rotate(Vec3(1.0f, 0.0f, 0.0f)).approxEquals(Vec3(-1.0f, 0.0f, 0.0f), kEps));

        // euler: pehle X, phir Y, phir Z
        const Quaternion roll = Quaternion::fromEuler(0.0f, 0.0f, kHalfPi);
        NOVA_CHECK_TRUE(roll.rotate(Vec3(1.0f, 0.0f, 0.0f)).approxEquals(Vec3(0.0f, 1.0f, 0.0f), kEps));
        const Quaternion pitch = Quaternion::fromEuler(kHalfPi, 0.0f, 0.0f);
        NOVA_CHECK_TRUE(pitch.rotate(Vec3(0.0f, 1.0f, 0.0f)).approxEquals(Vec3(0.0f, 0.0f, 1.0f), kEps));

        // zero quaternion normalize -> false
        Quaternion empty(0.0f, 0.0f, 0.0f, 0.0f);
        NOVA_CHECK_FALSE(empty.normalize());
        NOVA_CHECK_TRUE(Quaternion::fromAxisAngle(Vec3::zero(), 1.0f).approxEquals(identity, kEps));

        // toMat3
        NOVA_CHECK_NEAR(quarter.toMat3().transform(Vec3(1.0f, 0.0f, 0.0f)).z, -1.0f, kEps);
    }

    // ---- Transform ----
    {
        Transform transform;
        transform.position = Vec3(0.0f, 2.0f, 0.0f);
        transform.rotation = Quaternion::fromAxisAngle(Vec3(0.0f, 0.0f, 1.0f), kHalfPi);
        transform.scale = Vec3(2.0f, 2.0f, 2.0f);

        // local (1,0,0): scale -> (2,0,0), rotate 90 deg z -> (0,2,0), move -> (0,4,0)
        const Vec3 world = transform.transformPoint(Vec3(1.0f, 0.0f, 0.0f));
        NOVA_CHECK_NEAR(world.x, 0.0f, kEps);
        NOVA_CHECK_NEAR(world.y, 4.0f, kEps);
        NOVA_CHECK_NEAR(world.z, 0.0f, kEps);

        // matrix() wahi natija deta hai
        const Vec3 fromMatrix = transform.matrix().transformPoint(Vec3(1.0f, 0.0f, 0.0f));
        NOVA_CHECK_TRUE(fromMatrix.approxEquals(world, kEps));

        // direction par position ka asar nahi
        NOVA_CHECK_TRUE(transform.transformDirection(Vec3(1.0f, 0.0f, 0.0f)).approxEquals(Vec3(0.0f, 2.0f, 0.0f), kEps));

        // inverse: world -> local
        const Transform back = transform.inverse();
        const Vec3 local = back.transformPoint(world);
        NOVA_CHECK_NEAR(local.x, 1.0f, kEps);
        NOVA_CHECK_NEAR(local.y, 0.0f, kEps);
        NOVA_CHECK_NEAR(local.z, 0.0f, kEps);

        // combined: parent * child
        const Transform parent = Transform::fromPosition(Vec3(10.0f, 0.0f, 0.0f));
        const Transform child = Transform::fromPosition(Vec3(0.0f, 5.0f, 0.0f));
        const Transform world2 = child.combined(parent);
        NOVA_CHECK_NEAR(world2.position.x, 10.0f, kEps);
        NOVA_CHECK_NEAR(world2.position.y, 5.0f, kEps);
        NOVA_CHECK_NEAR(world2.scale.x, 1.0f, kEps);

        NOVA_CHECK_TRUE(Transform::identity().approxEquals(Transform(), kEps));
        NOVA_CHECK_TRUE(Transform::fromScale(Vec3(2.0f, 2.0f, 2.0f)).scale.x == 2.0f);
    }

NOVA_TEST_END()
