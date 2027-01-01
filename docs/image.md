# Image — in-memory image processing (Section K, chunk 4)

Header: `#include <nova/Image.hpp>` (ya sirf `#include <nova/Image/Image.hpp>`)

`nova::Image` ek simple in-memory RGBA image hai — pixels `std::vector<std::uint8_t>`
me, 4 channel (R, G, B, A), row-major, upar se neeche. Koi third-party library
nahi: PNG/BMP/PPM ka codec aur JPEG encoder sab repo ke andar hi likha hai,
DEFLATE ke liye repo ka hi `src/Format/Deflate.hpp` use hota hai.

```cpp
#include <nova/Image.hpp>

nova::Image img(64, 64, nova::Image::Color{20, 120, 255, 255});   // solid blue

img.setPixel(0, 0, {255, 0, 0, 255});
std::string png = img.toPng();          // PNG bytes
nova::Image back = nova::Image::load(png);

nova::Image small = back.thumbnail(32, 32);   // aspect barqarar
small.savePng("thumb.png");
```

Galat data / galat dimensions par `nova::ImageError` (`std::runtime_error`) throw hota hai.

---

## 1. Data

| Member | Matlab |
|---|---|
| `int width` | pixels me width (0 = khali image) |
| `int height` | pixels me height |
| `int channels` | hamesha `4` (RGBA) — memory me sab RGBA hi rehta hai |
| `std::vector<std::uint8_t> pixels` | `width * height * 4` bytes, row-major |

| Method | Matlab |
|---|---|
| `Image()` | khali image |
| `Image(w, h)` | naya image, sab pixel kaale `(0, 0, 0, 255)` |
| `Image(w, h, Color{...})` | naya image, sab pixel us rang se bhare |
| `empty()` / `pixelCount()` | khali hai? / kitne pixel |
| `Color getPixel(x, y)` | bounds ke bahar -> `ImageError` |
| `void setPixel(x, y, Color)` | bounds ke bahar -> `ImageError` |
| `Color getPixelClamped(x, y)` | bounds clamp karke deta hai (throw nahi) |
| `void fill(Color)` | poora image ek rang se bhar do |

`Image::Color` = `{r, g, b, a}` (har ek `uint8_t`, alpha default 255).

---

## 2. Operations

Sab `const` hain aur **naya `Image`** return karte hain — original waisa hi rehta hai.

| Method | Kya karta hai |
|---|---|
| `resize(newW, newH)` | bilinear scaling (pixel centre par sample, edge clamp) |
| `crop(x, y, w, h)` | tukda — bounds se bahar ka hissa clip ho jata hai |
| `thumbnail(maxW, maxH)` | aspect barqarar rakhte hue andar fit; **upscale nahi** karta |
| `rotate90()` | 90° clockwise |
| `flipH()` / `flipV()` | left<->right / upar<->neeche |
| `grayscale()` | ITU-R BT.601 luminance (`0.299r + 0.587g + 0.114b`), alpha waisa hi |
| `blur(radius)` | box blur, `(2*radius+1)^2` window, edge clamp; `radius <= 0` = kuch nahi |

In-place (ye `this` ko badalte hain):

| Method | Kya karta hai |
|---|---|
| `paste(src, x, y)` | `src` ko (x, y) par chipkao — straight-alpha "over" composite |
| `blend(src, x, y, opacity)` | wahi, par poore `src` par extra opacity (0.0 - 1.0) |

`paste`/`blend` image ke bahar wale pixels chhod dete hain (clip), crash nahi karte.

```cpp
nova::Image canvas(200, 100, nova::Image::Color{0, 0, 0, 255});
canvas.paste(logo, 10, 10);            // logo ka alpha respect hota hai
canvas.blend(logo, 10, 10, 0.4);       // 40% opacity
nova::Image grey = canvas.grayscale().blur(2);
```

---

## 3. Codecs

| Method | Padhna | Likhna |
|---|---|---|
| PNG | `load()` / `loadFile()` | `toPng()` / `savePng(path)` |
| BMP | `load()` / `loadFile()` | `toBmp()` / `saveBmp(path)` |
| PPM | `load()` / `loadFile()` (P6 + P3) | `toPpm()` / `savePpm(path)` |
| JPEG | **nahi** — `ImageError` | `toJpeg(quality)` / `saveJpeg(path, quality)` |

```cpp
std::string png  = img.toPng();          // bytes
img.savePng("a.png");                    // file
img.save("a.bmp");                       // extension se format (.png/.bmp/.ppm/.jpg/.jpeg)
nova::Image x = nova::Image::loadFile("a.png");
std::string b64 = img.toBase64Png();     // base64 PNG (data URL ke liye)
nova::Image y = nova::Image::fromBase64Png(b64);
```

- **PNG**: 8-bit aur 16-bit (16-bit me high byte), colour type 0 / 2 / 3 / 4 / 6
  (grey, RGB, palette, grey+alpha, RGBA), saare 5 filters, `tRNS` (transparency) —
  non-interlaced. Likhne par hamesha 8-bit RGBA, filter 0.
- **BMP**: likhne par 24-bit (BI_RGB, bottom-up). Padhne par 24-bit aur 32-bit
  BI_RGB (32-bit ka alpha byte ignore hota hai). Top-down (`height < 0`) bhi chalta hai.
- **PPM**: P6 binary likhte hain; P6 aur P3 (ASCII) padhte hain, `#` comments,
  `maxval != 255` scale ho jata hai.
- **JPEG**: baseline (SOF0), 8-bit, 4:4:4 (koi chroma subsampling nahi), single scan,
  `quality` 1-100 (quant tables Annex K ke base values se scale hote hain).
  Huffman tables file me hi likhi hoti hain (DHT), isliye koi bhi decoder padh leta hai.
- Format `nova::Storage::ImageInfo` se pehchana jata hai (PNG/JPEG), baaki magic
  bytes se (BMP ka `BM`, PPM ka `P3`/`P6`).

---

## 4. Kya support NAHI hai (honest list)

- **JPEG padhna**: nahi. `Image::load()` JPEG bytes par `ImageError` throw karta hai.
  (JPEG *likhna* chalta hai — aur woh file PIL/libjpeg, browsers, sab me khulti hai.)
- **GIF / WebP / TIFF**: nahi (format pehchana hi nahi jata).
- **PNG**: interlaced (Adam7) nahi, 1/2/4-bit nahi, APNG nahi, iCCP/gAMA/pHYs jaise
  metadata chunks padhe nahi jate (chhod diye jate hain). 16-bit PNG 8-bit ban jata hai.
- **BMP**: RLE compressed, 1/4/8-bit palette wale, BITMAPV4/V5 headers nahi.
- **Alpha**: memory me sirf straight (non-premultiplied) alpha. `blur`/`resize`
  alpha ko bhi average karta hai — premultiplied alpha wali accuracy nahi hai.
- **Colour management**: koi ICC/gamma handling nahi — bytes jaise hain waise hi.
- **EXIF orientation**: nahi (JPEG likhte waqt bhi nahi).
- **resize** sirf bilinear hai (bicubic/Lanczos nahi), **blur** sirf box blur.
- Bahut badi image (jaise 65535+ px) par memory ka koi special handling nahi —
  PNG me 65535 se badi dimension par error aata hai.

---

## 5. Test

`tests/Media/MediaKitTest.cpp` — in-code image banake PNG/BMP/PPM round trip,
resize/crop/thumbnail/blur/grayscale/paste/blend ke exact pixel values, base64,
file save/load, aur JPEG header/EOI check. Sab offline.
