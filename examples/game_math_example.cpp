// ============================================================
//  nova::Game — chhota example (Vec, Mat, Quaternion, Transform,
//  shapes, noise)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_math_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>

int main()
{
    // ---- Vec2 / Vec3 ----
    const nova::Vec3 a(1.0f, 2.0f, 3.0f);
    const nova::Vec3 b(4.0f, 5.0f, 6.0f);
    std::cout << "a.dot(b)      : " << a.dot(b) << "\n";
    std::cout << "a.cross(b)    : " << a.cross(b).toString() << "\n";
    std::cout << "a.normalized(): " << a.normalized().toString() << "\n";
    std::cout << "a.lerp(b, .5) : " << a.lerp(b, 0.5f).toString() << "\n";

    const nova::Vec2 flat(3.0f, 4.0f);
    std::cout << "Vec2 length   : " << flat.length() << ", angle " << flat.angle() << " rad\n";

    // ---- Mat3: 2D transform ----
    const nova::Mat3 move2d = nova::Mat3::translation(10.0f, 20.0f) * nova::Mat3::rotation(1.5707963f);
    std::cout << "Mat3 point    : " << move2d.transformPoint(nova::Vec2(1.0f, 0.0f)).toString() << "\n";

    // ---- Mat4: model / view / projection ----
    const nova::Mat4 model = nova::Mat4::translation(nova::Vec3(0.0f, 1.0f, 0.0f))
                           * nova::Mat4::rotationY(1.5707963f)
                           * nova::Mat4::scaling(nova::Vec3(2.0f, 2.0f, 2.0f));
    const nova::Mat4 view = nova::Mat4::lookAt(nova::Vec3(0.0f, 0.0f, 5.0f),
                                               nova::Vec3::zero(), nova::Vec3::up());
    const nova::Mat4 projection = nova::Mat4::perspective(1.0472f, 16.0f / 9.0f, 0.1f, 100.0f);
    const nova::Mat4 mvp = projection * view * model;

    const nova::Vec3 screen = mvp.transformPoint(nova::Vec3(1.0f, 0.0f, 0.0f));
    std::cout << "MVP point     : " << screen.toString() << " (NDC)\n";

    // ---- Quaternion ----
    const nova::Quaternion quarter = nova::Quaternion::fromAxisAngle(nova::Vec3::up(), 1.5707963f);
    std::cout << "Quaternion    : " << quarter.toString() << "\n";
    std::cout << "rotate x      : " << quarter.rotate(nova::Vec3(1.0f, 0.0f, 0.0f)).toString() << "\n";
    std::cout << "angle / axis  : " << quarter.angle() << " rad around " << quarter.axis().toString() << "\n";

    // ---- Transform ----
    nova::Transform transform;
    transform.position = nova::Vec3(0.0f, 2.0f, 0.0f);
    transform.rotation = quarter;
    transform.scale = nova::Vec3(2.0f, 2.0f, 2.0f);

    const nova::Vec3 world = transform.transformPoint(nova::Vec3(1.0f, 0.0f, 0.0f));
    std::cout << "Transform pt  : " << world.toString() << "\n";
    std::cout << "inverse back  : " << transform.inverse().transformPoint(world).toString() << "\n";

    // ---- Collision shapes ----
    const nova::AABB box(nova::Vec3(-1.0f, -1.0f, -1.0f), nova::Vec3(1.0f, 1.0f, 1.0f));
    const nova::Sphere ball(nova::Vec3(0.0f, 0.0f, 0.0f), 1.0f);
    const nova::Ray ray(nova::Vec3(0.0f, 0.0f, 5.0f), nova::Vec3(0.0f, 0.0f, -1.0f));

    float hit = 0.0f;
    if (box.intersects(ray, &hit)) {
        std::cout << "Ray hits box  : t = " << hit << " at " << ray.pointAt(hit).toString() << "\n";
    }
    std::cout << "Box vs sphere : " << (box.intersects(ball) ? "yes" : "no") << "\n";

    const nova::Plane ground = nova::Plane::fromPointNormal(nova::Vec3::zero(), nova::Vec3::up());
    std::cout << "Distance above ground: " << ground.signedDistance(nova::Vec3(0.0f, 3.0f, 0.0f)) << "\n";

    const nova::OBB obb(nova::Vec3::zero(), nova::Vec3(1.0f, 1.0f, 1.0f),
                        nova::Quaternion::fromAxisAngle(nova::Vec3(0.0f, 0.0f, 1.0f), 0.7853982f));
    std::cout << "OBB vs AABB   : " << (obb.intersects(box) ? "yes" : "no") << "\n";
    std::cout << "OBB world AABB: " << obb.toAABB().toString() << "\n";

    // ---- Noise ----
    nova::PerlinNoise perlin(42);
    std::cout << "Perlin 2D     : " << perlin.noise(1.5f, 2.5f) << "\n";
    std::cout << "Perlin fbm    : " << perlin.fbm(1.5f, 2.5f, 4) << "\n";
    std::cout << "Perlin turb   : " << perlin.turbulence(1.5f, 2.5f, 4) << "\n";

    nova::SimplexNoise simplex(42);
    std::cout << "Simplex 2D    : " << simplex.noise(1.5f, 2.5f) << "\n";
    std::cout << "Simplex 3D    : " << simplex.noise(1.5f, 2.5f, 3.5f) << "\n";

    return 0;
}
