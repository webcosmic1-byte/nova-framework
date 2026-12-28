# Game sprite

Header: `#include <nova/Game/Sprite.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Software 2D sprite layer: RGBA8 pixel buffer, sprites (region + flip + tint + origin +
scale), named regions wala atlas, frame animation aur ek `Canvas` jahan sab draw hota
hai. Koi window system, koi SDL/OpenGL, koi external library nahi — sab kuch memory me
pixels hain, isliye unit test me seedha draw karke check kar sakte ho.

| Type | Kya hai |
|---|---|
| `nova::Rgba` | ek rang (r, g, b, a — sab 0..255) |
| `nova::SpriteRect` | image ke andar ka rectangle (x, y, w, h) |
| `nova::Image` | RGBA8 pixel buffer — `pixel`/`setPixel`/`fill`/`subImage`/`loadPPM` |
| `nova::Sprite` | ek image ka tukda (region) + flip / tint / origin / scale |
| `nova::Canvas` | jahan draw hota hai — `blit(sprite, x, y)`, `fillRect`, `clear` |
| `nova::SpriteAtlas` | ek image ke andar ke naam wale regions (grid ya JSON se) |
| `nova::SpriteAnimation` | frames + fps + loop — `play`/`stop`/`restart`/`update(dt)` |

## Jaldi shuru

```cpp
#include <nova/Game.hpp>

nova::Image sheet = nova::Image::fromSize(64, 32, nova::kTransparent);
sheet.fill(nova::Rgba(255, 0, 0, 255));            // laal sheet

nova::SpriteAtlas atlas = nova::SpriteAtlas::fromGrid(sheet, 16, 16);
atlas.regionNames();                               // "0" .. "7" (row-major)
atlas.region("2");                                 // {32, 0, 16, 16}

nova::Sprite sprite = atlas.sprite("2");           // image + region
sprite.setFlip(true, false);                       // mirror
sprite.setTint(nova::Rgba(255, 255, 255, 128));    // aadha transparent
sprite.setOrigin(8, 8);                            // beech me anchor
sprite.setScale(2.0f);                             // 2x bada

nova::Canvas canvas(80, 40);
canvas.blit(sprite, 40, 20);                       // origin (40, 20) par
canvas.pixel(40, 20);                              // jo ban gaya wo padho
```

## Coordinates aur pixel

- `(0, 0)` = top-left, `x` right ki taraf, `y` neeche ki taraf badhta hai.
- Har pixel 4 byte hai: `R, G, B, A` (row-major, `width * height * 4`).
- `a == 0` ka matlab poori tarah transparent, `a == 255` = solid.

## Rgba

```cpp
nova::Rgba c(255, 0, 0, 255);            // alpha chhod do to 255
nova::Rgba hex = nova::Rgba::fromHex(0x112233u, 128);
c.packed();                              // 0xRRGGBBAA ek uint32 me
nova::kWhite; nova::kTransparent;        // ready-made
```

## Image

```cpp
nova::Image img(4, 3);                   // khaali (transparent) image
nova::Image::fromSize(4, 3, nova::kWhite);
nova::Image::fromRGBA(2, 2, bytes);      // bytes = width * height * 4 (kam ho to khaali image)
nova::Image::fromPPM(bytes, &error);     // binary PPM (P6), maxval 255

img.width(); img.height(); img.empty();
img.pixel(x, y);                         // bahar ka (x, y) -> transparent
img.setPixel(x, y, color);               // bahar ka (x, y) -> chup-chaap ignore
img.fill(color);
img.subImage(x, y, w, h);                // bahar nikal jaye to clip
img.loadPPM(bytes);                      // fail -> false + lastError()
img.data();                              // const std::vector<std::uint8_t>&
```

`negative` ya `0` size wali image khaali hoti hai (`empty() == true`). Sab access
bounds-checked hai — out of bounds kabhi crash nahi karta.

## Sprite

```cpp
nova::Sprite s(image);                              // poori image
nova::Sprite s = nova::Sprite::fromImage(image);
nova::Sprite s = nova::Sprite::fromRegion(image, nova::SpriteRect(0, 0, 16, 16));
nova::Sprite s = atlas.sprite("2");                 // atlas se

s.source();                    // image me kaunsa rectangle
s.clippedSource();             // image ke andar jitna fit ho
s.valid();                     // image hai + clipped region khaali nahi
s.flipX(); s.flipY(); s.setFlip(true, false); s.setFlipX(true);
s.tint(); s.setTint(nova::Rgba(255, 0, 0, 255));
s.originX(); s.originY(); s.setOrigin(8, 8);
s.scale(); s.setScale(2.0f);
s.drawnWidth(); s.drawnHeight();                    // scale ke baad canvas par kitne pixel
```

Sprite image ki copy nahi rakhta — `std::shared_ptr<const Image>` se sheet share karta
hai, isliye ek sheet se sau sprite banane me memory ek hi lagti hai.

| Setting | Default | Matlab |
|---|---|---|
| `source()` | poori image | image ka kaunsa tukda |
| `flipX` / `flipY` | `false` | mirror |
| `tint` | `kWhite` | har pixel ka rang isse multiply (safed = koi change nahi) |
| `origin` | `(0, 0)` | anchor — `blit(s, x, y)` me `(x, y)` yahi point ban jaata hai |
| `scale` | `1.0` | kitna bada (`<= 0` ya NaN -> kuch draw nahi hota), nearest-neighbour |

`origin (0, 0)` + `scale 1` ho to `blit(sprite, x, y)` me `(x, y)` khud sprite ka
top-left hai.

## Canvas

```cpp
nova::Canvas canvas(80, 40);              // khaali (transparent)
nova::Canvas canvas(80, 40, nova::kWhite);

canvas.fillRect(x, y, w, h, color);       // canvas ke bahar clip
canvas.clear(nova::kTransparent);
canvas.blit(sprite, x, y);                // return = kuch draw hua ya nahi
canvas.blitImage(image, x, y);            // scale 1, no tint — shortcut
canvas.pixel(x, y); canvas.setPixel(x, y, c);
canvas.image(); canvas.toImage();
```

`blit()` ka blend "source over" hai:

| Situation | Result |
|---|---|
| src alpha `0` | kuch draw nahi (neeche wala waisa hi) |
| src alpha `255` | seedha src |
| dst alpha `0` | seedha src (uska alpha src ka alpha) |
| dono beech me | dono ka mix |

Clipping: sprite ka jo hissa canvas ke bahar padta hai wo chup-chaap kaat diya jaata
hai. Poora sprite bahar ho, sprite khaali ho ya `scale == 0` ho to `blit()` `false`
deta hai.

## SpriteAtlas

```cpp
nova::SpriteAtlas atlas = nova::SpriteAtlas::fromGrid(image, 16, 16);       // naam: "0", "1", ...
nova::SpriteAtlas atlas = nova::SpriteAtlas::fromGrid(image, 16, 16, "tile_");   // "tile_0", ...

atlas.addRegion("hero", 0, 0, 16, 32);
atlas.addRegion("hero", nova::SpriteRect(0, 0, 16, 32));    // wahi naam -> rect update
atlas.removeRegion("hero");

atlas.hasRegion("hero"); atlas.region("hero");
atlas.regionCount(); atlas.regionNames();          // insertion order
atlas.regionIndex("hero");                         // -1 = nahi mila
atlas.regionName(0);                               // galat index -> ""
atlas.sprite("hero"); atlas.sprite("hero", nova::Rgba(255, 0, 0, 255));
atlas.image();
```

`fromGrid()` row-major chalta hai (pehli row pehle) aur aakhri adhoora row/column
chhod deta hai: `20x8` image aur `8x8` cell -> sirf 2 region. Cell size `<= 0` ho to
koi region nahi banta.

### JSON se regions

```cpp
nova::SpriteAtlas atlas(sheet);
if (!atlas.loadJson(text)) {
    std::string err = atlas.lastError();
}
```

```json
{ "regions": { "hero": { "x": 0, "y": 0, "w": 16, "h": 32 },
               "enemy": { "x": 16, "y": 0, "w": 16, "h": 32 } } }
```

ya array ke roop me (naam har item me):

```json
{ "frames": [ { "name": "hero", "x": 0, "y": 0, "w": 16, "h": 32 } ] }
```

`"frames"` bhi `"regions"` ki tarah object ya array ho sakta hai. Galat JSON, khaali
region (`w`/`h <= 0`), missing `x/y/w/h` ya ek bhi region na hone par `loadJson()`
`false` deta hai aur `lastError()` me wajah hoti hai.

## SpriteAnimation

```cpp
nova::SpriteAnimation anim(4.0f, true);        // 4 fps, loop
anim.addFrame(atlas, "0");
anim.addFrame(atlas, "1");
anim.addFrame(atlas, "2");
anim.restart();                                // time 0 + frame 0 + play

anim.update(1.0f / 60.0f);                     // har frame
anim.currentFrame();                           // 0..frameCount()-1 (frames khaali -> -1)
anim.currentRegion();                          // current frame ka rect
anim.currentSprite();                          // jo abhi draw karna hai
anim.finished();                               // loop=false aur khatam
```

| Method | Matlab |
|---|---|
| `addFrame(sprite)` / `addFrame(atlas, region)` | frame jodo; khaali/invalid -> `false` |
| `clearFrames()` | sab frames hatao |
| `frame(i)` | index wala sprite (galat index -> khaali sprite) |
| `setFps(f)` / `fps()` | frame ka waqt = `1 / fps`; `fps <= 0` -> static (pehla frame) |
| `setLoop(b)` / `loop()` | aakhir ke baad wapas pehla frame ya ruk jao |
| `play()` / `stop()` / `restart()` | chalu / ruko (frame wahi) / shuru se |
| `isPlaying()` / `finished()` | chal raha hai? khatam? |
| `update(dt)` | `dt <= 0` (ya NaN) -> kuch nahi |
| `elapsed()` / `duration()` | ab tak ka waqt / `frameCount() / fps` |

- `loop = true`: aakhri frame ke baad phir pehla frame; `elapsed()` apne aap mod ho
  jaata hai, `finished()` kabhi `true` nahi hota.
- `loop = false`: aakhri frame par ruk jaata hai (`playing = false`, `finished = true`,
  `elapsed = duration`).
- `play()` khatam hone ke baad dobara chalu karne par shuru se (time 0) chalta hai.
- Bada `dt` (ek hi update me kai frames) chalta hai — seedha aakhri frame par pahunch
  jaata hai.

## Example

`examples/game_sprite_example.cpp` — image, atlas (grid + JSON), animation aur canvas
par draw karke ASCII art me dikhata hai.
