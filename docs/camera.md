# Camera

Header: `#include <nova/Game/Camera.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

`Camera2D` (orthographic, pan/zoom/rotate + follow) aur `Camera3D`
(perspective, lookAt/orbit + follow). Matrices y-up NDC (OpenGL jaisa) dete
hain; `worldToScreen` / `screenToWorld` pixel coordinates (y neeche) me kaam
karte hain.

## Camera2D

```cpp
#include <nova/Game.hpp>

nova::Camera2D camera;
camera.setViewport(1280.0f, 720.0f);        // screen size (pixels)
camera.position = nova::Vec2(0.0f, 0.0f);   // world me camera ka center
camera.zoom = 2.0f;                         // 1 = 1 world unit = 1 pixel
camera.rotation = 0.0f;                     // radians

nova::Vec2 screen = camera.worldToScreen(nova::Vec2(100.0f, 0.0f));  // pixels
nova::Vec2 world  = camera.screenToWorld(mousePos);

nova::Mat4 view = camera.viewMatrix();
nova::Mat4 proj = camera.projectionMatrix();
nova::Mat4 vp   = camera.viewProjection();   // world -> NDC
```

Follow (player ke peeche chalna):

```cpp
camera.follow(playerPosition);         // har frame target do (ya badalte raho)
camera.setFollowSmoothing(8.0f);       // 0 = turant, bada = slow/soft
camera.update(dt);                     // position ko target ki taraf le jaata hai
camera.clearFollow();
```

Bounds (camera map ke bahar na jaye):

```cpp
camera.setBounds(nova::Vec2(0.0f, 0.0f), nova::Vec2(1000.0f, 1000.0f));
camera.clearBounds();
```

Helpers: `visibleSize()` (world units jo screen par dikhte hain),
`screenCenter()`, `isVisible(point, radius = 0)`.

Screen coordinates y neeche ki taraf badhte hain (world me y upar), isliye
`worldToScreen` me y ulta hota hai.

## Camera3D

```cpp
nova::Camera3D camera;
camera.position = nova::Vec3(0.0f, 3.0f, 8.0f);
camera.target = nova::Vec3(0.0f, 1.0f, 0.0f);
camera.up = nova::Vec3::up();
camera.fovY = 1.0472f;                 // 60 degrees (radians)
camera.nearPlane = 0.1f;
camera.farPlane = 1000.0f;
camera.setViewport(1280.0f, 720.0f);   // aspect bhi set ho jaata hai

camera.forward(); camera.right(); camera.upVector();

nova::Mat4 view = camera.viewMatrix();            // lookAt
nova::Mat4 proj = camera.projectionMatrix();      // perspective
nova::Mat4 vp   = camera.viewProjection();

nova::Vec2 screen; float depth = 0.0f;
if (camera.worldToScreen(point, screen, &depth)) {
    // screen = pixels (y neeche), depth = camera se distance
}

nova::Ray ray = camera.screenToRay(mousePos);     // mouse picking
```

Orbit (kisi focus ke around ghoomna):

```cpp
camera.orbit(focus, 8.0f, yaw, pitch);   // distance, yaw, pitch (radians)
```

Follow (smoothing):

```cpp
camera.setFollowTarget(playerPosition);
camera.setFollowSmoothing(6.0f);
camera.update(dt);            // target + position dono saath chalte hain
camera.clearFollowTarget();
```

`worldToScreen` `false` deta hai jab point camera ke peeche ho (clip.w <= 0).

## Example

`examples/game_camera_example.cpp` — 2D camera (follow, zoom, world<->screen)
aur 3D camera (orbit, worldToScreen, screenToRay) ka demo.
