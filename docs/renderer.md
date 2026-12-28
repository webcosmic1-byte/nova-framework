# Game renderer

Header: `#include <nova/Game/Renderer.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Software renderer: ek hi `nova::Canvas` par 2D primitives (line, rect, circle, triangle),
sprites, bitmap text aur ek z-buffered 3D triangle rasteriser. Koi SDL/OpenGL, koi window
system, koi external library nahi — sab kuch memory me pixels hai, isliye unit test me
seedha pixel padh ke check kar sakte ho.

| Type | Kya hai |
|---|---|
| `nova::RenderTarget` | pixel sink ka interface (aaj `CanvasTarget`, kal SDL/OpenGL backend) |
| `nova::CanvasTarget` | software backend — `nova::Canvas` par likhta hai |
| `nova::RenderStats` | `triangles`, `pixels`, `drawCalls` — ek frame ka hisaab |
| `nova::Renderer` | 2D primitives + sprite + text + clip + `Camera2D` + z-buffered 3D |

## Jaldi shuru

```cpp
#include <nova/Game.hpp>

nova::Canvas canvas(160, 120);
nova::Renderer r(canvas);

r.clear(nova::Rgba(20, 20, 30, 255));
r.drawLine(0, 0, 159, 119, nova::kWhite);
r.fillRect(8, 8, 40, 20, nova::Rgba(255, 0, 0, 255));
r.drawRect(8, 8, 40, 20, nova::kWhite);              // sirf outline
r.fillCircle(120, 40, 12, nova::Rgba(0, 200, 255, 255));
r.drawCircle(120, 40, 16, nova::kWhite);             // outline
r.drawTriangle(nova::Vec2(10, 100), nova::Vec2(60, 100),
               nova::Vec2(35, 60), nova::kWhite);    // bhara hua
r.drawSprite(sprite, 70, 80);                        // flip/tint/alpha sab chalta hai
r.drawText(nova::BitmapFont::standard(), "score: 10", 4, 4, nova::kWhite);

canvas.pixel(10, 10);                                // jo bana wo padho
r.stats();                                           // {triangles, pixels, drawCalls}
```

## Coordinates

- `(0, 0)` = top-left, `x` daaye, `y` neeche (bilkul `Canvas` jaisa).
- Sab pixel RGBA8 hain aur `Canvas` jaisa hi **source-over** blend hota hai: alpha 255
  = seedha rang, beech ka alpha = neeche wale ke saath mix.
- Canvas ke bahar ki drawing clip ho jaati hai — kabhi out-of-bounds write nahi.

## Clipping

```cpp
r.setClip(nova::SpriteRect(20, 20, 60, 40));   // is rectangle ke andar hi sab kuch
r.fillRect(0, 0, 200, 200, nova::kGreen);      // sirf clip wala hissa banta hai
r.drawLine(0, 30, 200, 30, nova::kWhite);      // line bhi clip
r.drawSprite(sprite, 10, 10);                  // sprite bhi clip
r.drawText(font, "hello", 0, 0, nova::kWhite); // text bhi clip
r.clearClip();                                 // wapas poora canvas
```

`setClip` canvas ke bounds ke saath intersect hota hai. Khaali (0 width/height) clip ka
matlab hai — kuch bhi nahi banega. `hasClip()` / `clipRect()` se dekh sakte ho ki clip
laga hai ya nahi.

## Camera2D — world coordinates

```cpp
nova::Camera2D camera;
camera.setViewport(160.0f, 120.0f);
camera.position = nova::Vec2(100.0f, 50.0f);   // camera kis world point par hai
camera.zoom = 2.0f;

r.setCamera(camera);
r.fillRect(100.0f, 50.0f, 10.0f, 10.0f, nova::kWhite);   // ab sab WORLD coordinates
r.fillCircle(120.0f, 50.0f, 4.0f, nova::kRed);           // radius bhi zoom hota hai
r.drawSprite(sprite, 105.0f, 55.0f);                     // sprite ka scale * zoom
r.clearCamera();
```

- Position `camera.worldToScreen()` se convert hota hai, isliye `Camera2D` ka y-up world
  aur screen ka y-down apne aap sambhal jaate hain.
- `fillCircle`/`drawCircle` ka radius `zoom` se guna hota hai, `drawSprite` ka scale bhi.
- `drawText` sirf position convert karta hai (text ka size zoom se nahi badalta) aur
  rotation ignore hota hai.

## Sprite aur text

```cpp
nova::Sprite s = atlas.sprite("hero");
s.setFlip(true, false);
s.setTint(nova::Rgba(255, 255, 255, 160));
s.setScale(2.0f);
r.drawSprite(s, 40, 30);      // return = kuch draw hua ya nahi

int lines = r.drawText(nova::BitmapFont::standard(), "line1\nline2", 4, 4,
                       nova::kWhite, nova::BitmapFont::Align::Center);
```

`drawSprite` sprite ke apne flip/tint/origin/scale/alpha sab `Canvas::blit` jaisa hi
sambhalta hai. Invalid sprite (image nahi / khaali region) par `false` deta hai.

## 3D — z-buffered flat triangles

```cpp
nova::Camera3D camera3;
camera3.position = nova::Vec3(0.0f, 0.0f, 5.0f);
camera3.target = nova::Vec3(0.0f, 0.0f, 0.0f);
camera3.setViewport(160.0f, 120.0f);

r.begin3D(camera3);                                  // z-buffer allocate + reset
r.drawTriangle3D(nova::Vec3(-1, -1, 0), nova::Vec3(1, -1, 0),
                 nova::Vec3(0, 1, 0), nova::kWhite);
r.drawTriangle3D(a, b, c, nova::kRed);               // current 3D camera
r.drawTriangle3D(a, b, c, nova::kRed, otherCamera);  // ya kisi bhi camera se
r.end3D();
```

- Vertex `camera.viewProjection()` se project hote hain, phir NDC se pixels me.
- Jis triangle ka koi bhi vertex camera ke peeche hai (`w <= 0`) — poora triangle chhod
  diya jaata hai (clip nahi hota, skip hota hai).
- Depth test: har pixel ka depth (view-space `w`) z-buffer se compare hota hai, **chhota
  depth (nazdeek) jeetta hai** — draw order se farak nahi padta. Depth perspective-correct
  hai (1/w linearly interpolate hota hai).
- Flat colour shading — koi texture/light nahi.
- `clearDepth()` z-buffer wapas khali karta hai, `depthAt(x, y)` us pixel ka depth deta
  hai (`0` = wahan kuch draw nahi hua).
- `begin3D()` ke bina `drawTriangle3D(a, b, c, color)` kuch nahi karta; `end3D()` ke baad
  bhi wahi.

3D triangle bhi `setClip()` ke andar hi banta hai, aur 2D + 3D ek hi canvas par mix ho
sakte hain (jaise 3D duniya ke upar 2D HUD).

## Stats

```cpp
r.beginFrame(nova::Rgba(0, 0, 0, 255));   // clear + stats reset + depth reset
// ... draw ...
r.stats().drawCalls;    // kitni draw call lagi
r.stats().triangles;    // kitne filled triangle (2D + 3D)
r.stats().pixels;       // kitne pixel likhe gaye
r.resetStats();
```

## RenderTarget — backend alag rakhne ka tarika

`Renderer` sirf `RenderTarget` interface se baat karta hai (`width`, `height`, `clear`,
`putPixel`, `getPixel`, `blitSprite`, `drawText`). Aaj ek hi backend hai — `CanvasTarget`
— jo software `nova::Canvas` par likhta hai. Aage chal ke SDL/OpenGL backend isi interface
ko implement kar sakta hai aur `Renderer` ka baaki code (projection, rasteriser, z-buffer,
clip) waise hi rehta hai.

```cpp
nova::Canvas canvas(64, 64);
nova::CanvasTarget target(canvas);
nova::Renderer r(target);          // external backend (ownership Renderer ke paas nahi)
r.target();                        // -> &target
r.setTarget(otherCanvas);          // naya software Canvas
```

Backend na ho (default `Renderer()`) to saari draw calls chup-chaap kuch nahi karti —
crash nahi hoti.

## Kya kya test hota hai

`tests/Game/RendererTest.cpp`: line/rect/circle/triangle ke pixel, clipping (shape, sprite,
text, 3D sab par), `Camera2D` world<->screen (zoom bhi), sprite flip/tint/scale/alpha,
bitmap text (align + multi-line), `RenderStats`, 3D projection + z-buffer (nazdeek wala
jeetta hai, dono order me), camera ke peeche wala triangle reject, `CanvasTarget` +
source-over blend, aur khaali target par safe behaviour.
