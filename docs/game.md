# Game math

Header: `#include <nova/Game.hpp>` (ya alag-alag: `nova/Game/Vec3.hpp`, `nova/Game/Mat4.hpp`, ...)

3D / 2D game math ka poora set: vectors, matrices, quaternion, transform,
collision shapes aur noise. Sab kuch shudh C++17 hai — koi external library nahi.

| Type | Header | Kya hai |
|---|---|---|
| `nova::Vec2` | `nova/Game/Vec2.hpp` | 2D vector: dot, cross, normalize, lerp, rotate, reflect |
| `nova::Vec3` | `nova/Game/Vec3.hpp` | 3D vector: dot, cross, normalize, lerp, rotateAround, project |
| `nova::Vec4` | `nova/Game/Vec4.hpp` | 4D vector (colour / clip space): xyz(), dot, lerp |
| `nova::Mat3` | `nova/Game/Mat3.hpp` | 3x3 matrix: 2D translation / rotation / scale, inverse, determinant |
| `nova::Mat4` | `nova/Game/Mat4.hpp` | 4x4 matrix: 3D transforms, lookAt, perspective, orthographic |
| `nova::Quaternion` | `nova/Game/Quaternion.hpp` | rotation: axis-angle, euler, slerp, toMat4, fromTo |
| `nova::Transform` | `nova/Game/Transform.hpp` | position + rotation + scale (scene graph ka base) |
| `nova::AABB` | `nova/Game/Shapes.hpp` | axis-aligned bounding box |
| `nova::Sphere` | `nova/Game/Shapes.hpp` | center + radius |
| `nova::Plane` | `nova/Game/Shapes.hpp` | normal + distance |
| `nova::Ray` | `nova/Game/Shapes.hpp` | origin + unit direction |
| `nova::OBB` | `nova/Game/Shapes.hpp` | oriented bounding box (SAT collision) |
| `nova::PerlinNoise` | `nova/Game/Noise.hpp` | Perlin noise 2D / 3D + fbm + turbulence |
| `nova::SimplexNoise` | `nova/Game/Noise.hpp` | Simplex noise 2D / 3D + fbm |

## Vec2 / Vec3 / Vec4

```cpp
#include <nova/Game.hpp>

nova::Vec3 a(1.0f, 2.0f, 3.0f);
nova::Vec3 b(4.0f, 5.0f, 6.0f);

a.dot(b);               // 32
a.cross(b);             // (-3, 6, -3)
a.length();             // 3.741...
a.normalized();         // unit vector
a.lerp(b, 0.5f);        // (2.5, 3.5, 4.5)
a.rotatedAround(nova::Vec3::up(), 1.5708f);   // 90 deg, y axis ke around
a.projectedOnto(b);     // b par projection
a.reflected(nova::Vec3::up());                // bounce

nova::Vec2 v(3.0f, 4.0f);
v.length();             // 5
v.angle();              // atan2(y, x)
v.rotated(1.5708f);     // 90 deg
nova::Vec2::fromAngle(0.0f);   // (1, 0)

nova::Vec4 c = nova::Vec4::color(1.0f, 0.5f, 0.0f);   // r, g, b, a
c.xyz();                // Vec3
```

Operators: `+ - * /`, `-v`, `+= -= *= /=`, `== !=`, `v[0]`. `dot`/`cross`/`lerp`/
`normalize`/`normalized`/`clamped`/`withLength`/`moveTowards`/`distance`/
`approxEquals` sab par hain. Zero vector ko normalize karna `false` deta hai
(vector wahi rehta hai).

## Mat3 — 2D affine

```cpp
nova::Mat3 t = nova::Mat3::translation(10.0f, 20.0f);
nova::Mat3 r = nova::Mat3::rotation(1.5708f);   // 90 deg CCW
nova::Mat3 s = nova::Mat3::scaling(2.0f, 3.0f);

nova::Mat3 m = t * r;                           // pehle rotate, phir move
m.transformPoint(nova::Vec2(1.0f, 0.0f));       // (10, 21)
m.transformDirection(nova::Vec2(1.0f, 0.0f));   // translation ignore

m.determinant(); m.transposed(); m.inverse(); m.isInvertible();
```

Row-major storage: `m.at(row, col)`. Singular matrix ka `inverse()` `std::runtime_error`
phenkta hai.

## Mat4 — 3D transforms + camera

```cpp
nova::Mat4 model = nova::Mat4::translation(nova::Vec3(0, 1, 0))
                 * nova::Mat4::rotationY(1.5708f)
                 * nova::Mat4::scaling(nova::Vec3(2, 2, 2));

nova::Mat4 view = nova::Mat4::lookAt(
        nova::Vec3(0.0f, 0.0f, 5.0f),   // eye
        nova::Vec3::zero(),             // target
        nova::Vec3::up());

nova::Mat4 proj = nova::Mat4::perspective(1.0472f, 16.0f / 9.0f, 0.1f, 100.0f);  // 60 deg fov

nova::Mat4 mvp = proj * view * model;
nova::Vec3 screen = mvp.transformPoint(nova::Vec3(1.0f, 0.0f, 0.0f));   // w se divide
```

`perspective()` / `orthographic()` OpenGL ka right-handed clip space dete hain
(camera `-z` ki taraf dekhta hai, NDC z `[-1, 1]`). `rotation(axis, angle)`,
`rotationX/Y/Z()`, `transposed()`, `determinant()`, `inverse()`, `transformDirection()`
bhi hain.

## Quaternion

```cpp
nova::Quaternion q = nova::Quaternion::fromAxisAngle(nova::Vec3::up(), 1.5708f);
q.rotate(nova::Vec3(1.0f, 0.0f, 0.0f));    // ~ (0, 0, -1)
q.toMat4();                                // wahi rotation matrix
q.angle(); q.axis();                       // radians / unit axis

nova::Quaternion a = nova::Quaternion::identity();
nova::Quaternion b = nova::Quaternion::fromAxisAngle(nova::Vec3::up(), 3.14159f);
nova::Quaternion mid = a.slerp(b, 0.5f);   // 90 deg

nova::Quaternion e = nova::Quaternion::fromEuler(pitch, yaw, roll);  // X, phir Y, phir Z
nova::Quaternion m = nova::Quaternion::fromRotationMatrix(mat4);
nova::Quaternion f = nova::Quaternion::fromTo(fromDir, toDir);

q * q2;                 // dono rotations ek saath
q * nova::Vec3(1, 0, 0);   // vector rotate
q.conjugate(); q.inverse(); q.normalized();
```

## Transform

```cpp
nova::Transform t;
t.position = nova::Vec3(0.0f, 2.0f, 0.0f);
t.rotation = nova::Quaternion::fromAxisAngle(nova::Vec3(0.0f, 0.0f, 1.0f), 1.5708f);
t.scale    = nova::Vec3(2.0f, 2.0f, 2.0f);

nova::Mat4 model = t.matrix();                    // T * R * S
t.transformPoint(nova::Vec3(1.0f, 0.0f, 0.0f));   // local -> world
t.transformDirection(nova::Vec3(1.0f, 0.0f, 0.0f));
t.inverse();                                      // world -> local

nova::Transform world = child.combined(parent);   // parent * child
```

## Collision shapes

```cpp
nova::AABB box(nova::Vec3(-1.0f, -1.0f, -1.0f), nova::Vec3(1.0f, 1.0f, 1.0f));
box.contains(p); box.intersects(otherBox); box.closestPoint(p);
box.expand(p); box.merged(otherBox); box.expanded(0.5f);
box.volume(); box.surfaceArea(); box.center(); box.halfSize();
nova::AABB::fromCenterSize(center, size);

nova::Sphere ball(nova::Vec3::zero(), 1.0f);
ball.contains(p); ball.intersects(otherSphere); ball.intersects(box);

nova::Plane ground = nova::Plane::fromPointNormal(nova::Vec3::zero(), nova::Vec3::up());
ground.signedDistance(p); ground.projectPoint(p);
nova::Plane::fromPoints(a, b, c);        // teen points se

nova::Ray ray(nova::Vec3(0.0f, 0.0f, 5.0f), nova::Vec3(0.0f, 0.0f, -1.0f));
float t = 0.0f;
if (box.intersects(ray, &t)) { /* t = 4.0 */ }
if (ray.intersects(ball, &t)) { /* hit distance */ }
ray.pointAt(t);

nova::OBB obb(nova::Vec3::zero(), nova::Vec3(1.0f, 1.0f, 1.0f),
              nova::Quaternion::fromAxisAngle(nova::Vec3(0.0f, 0.0f, 1.0f), 0.785f));
obb.contains(p);
obb.intersects(sphere);     // OBB vs sphere
obb.intersects(aabb);       // SAT (15 axes)
obb.intersects(otherObb);
obb.intersects(ray, &t);
obb.toAABB();               // world space AABB
```

Ray ka direction constructor me unit ban jata hai; zero direction wala ray
`isValid() == false` deta hai aur kisi bhi shape ko hit nahi karta.
Ray ka `hitDistance` `t` hai jahan `pointAt(t)` par hit hota hai.

## Noise

```cpp
nova::PerlinNoise perlin(42);          // seed
perlin.noise(3.5f, 7.2f);              // ~[-1, 1]
perlin.noise(3.5f, 7.2f, 1.5f);        // 3D
perlin.fbm(3.5f, 7.2f, 4);             // 4 octaves, ~[-1, 1]
perlin.turbulence(3.5f, 7.2f, 4);      // [0, 1]

nova::SimplexNoise simplex(42);
simplex.noise(3.5f, 7.2f);
simplex.fbm(3.5f, 7.2f, 4);
```

Same seed -> same output. Perlin lattice points (integer coordinates) par 0 deta hai.

## Example

`examples/game_math_example.cpp` — chalne wala demo (vectors, matrix, quaternion,
collision, noise).

```bash
cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
cmake --build build --target example_game_math_example
./build/example_game_math_example
```
