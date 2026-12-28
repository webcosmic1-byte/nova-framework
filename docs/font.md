# Game font

Header: `#include <nova/Game/Font.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Do cheezein hain:

| Type | Kya hai |
|---|---|
| `nova::BitmapFont` | built-in 8x8 ASCII bitmap font — `Canvas` par seedha text likhta hai |
| `nova::TtfFont` | `.ttf` ke **metrics** (unitsPerEm, ascender/descender, advance width, cmap) — koi rasterising nahi |

Koi external library nahi, koi platform code nahi. Bitmap font `nova::Canvas`
(`nova/Game/Sprite.hpp`) par likhta hai.

## BitmapFont

```cpp
#include <nova/Game.hpp>

const nova::BitmapFont& font = nova::BitmapFont::standard();   // built-in 8x8 font
nova::Canvas canvas(160, 40);

font.measureText("Hello");                    // {width: 40, height: 8}
font.measureWidth("Hello");                   // 40
font.measureHeight("Hello");                  // 8

font.drawText(canvas, "Hello", 4, 4, nova::kWhite);
font.drawText(canvas, "Right", 156, 20, nova::kWhite, nova::BitmapFont::Align::Right);
font.drawTextWrapped(canvas, "ek lamba vaakya jo wrap ho jayega", 4, 4, 80,
                     nova::kWhite);
```

### Glyph ka data

- har glyph **8x8**: 8 byte, ek byte = ek row (upar se neeche), byte ka **MSB (0x80)**
  sabse left pixel.
- 128 glyph hote hain — ASCII `0..127`.
- `0..127` ke bahar ka char -> `'?'` glyph. `'\t'` ek space ki tarah draw hota hai
  (chaudai bhi 1 advance).

Built-in font public domain 8x8 bitmap font (`font8x8_basic`, Daniel Hepper; original
IBM VGA 8x8 font Marcel Sondaar se) hai.

```cpp
nova::BitmapFont::Glyph g = font.glyph('A');   // 8 rows
font.hasGlyph('A');                            // 0..127 -> true
font.setGlyph('X', rows);                      // apna glyph daal do
font.resetGlyphs();                            // built-in font wapas
```

`BitmapFont::Glyph` = `std::array<std::uint8_t, 8>`.

### Layout

| Cheez | Default | Matlab |
|---|---|---|
| `advance()` | `8` | ek glyph kitne pixel aage badhta hai |
| `lineSpacing()` | `8` | ek line ki unchai |
| `setAdvance(n)` / `setLineSpacing(n)` | — | `1..64` ke bahar ki value ignore hoti hai |

- `'\n'` se nayi line shuru hoti hai (line spacing ke hisaab se neeche).
- `measureText()` sabse lambi line ki chaudai aur `lines * lineSpacing` deta hai;
  khaali text = ek line (width 0, height 8).
- `BitmapFont::lineCount(text)` -> lines ki ginti (khaali text -> 1).

### Alignment

```cpp
enum class Align { Left, Center, Right };
```

| Align | `x` ka matlab |
|---|---|
| `Left` | text ka left edge |
| `Center` | text ka beech |
| `Right` | text ka right edge |

Alignment **har line par** lagta hai — multi-line text ki har line apne hisaab se
left/center/right ho jaati hai.

### Likhna

```cpp
int lines = font.drawText(canvas, text, x, y, color, Align::Left);
int lines = font.drawTextWrapped(canvas, text, x, y, maxWidth, color, Align::Left);
font.drawGlyph(canvas, 'A', x, y, color);       // ek glyph
```

- return = kitni lines likhi gayi.
- canvas ke bahar ka hissa clip ho jaata hai (kabhi crash nahi).
- `color.a == 0` -> kuch nahi likha jaata; alpha 255 se kam ho to neeche wale pixel ke
  upar blend hota hai (`blendOver`).
- `drawTextWrapped()`:
  - `maxWidth` pixel me hai; `maxChars = maxWidth / advance()` (kam se kam 1).
  - shabd beech me nahi tootta — space par wrap hota hai.
  - ek hi shabd `maxWidth` se lamba ho to letter-by-letter toota jaata hai.
  - `'\n'` bhi chalta hai (paragraph ke andar wrap, phir nayi line).
  - `maxWidth <= 0` -> wrap nahi, seedha `drawText()`.

## TtfFont (metrics only)

```cpp
nova::TtfFont ttf;
if (!ttf.loadFile("font.ttf")) {
    std::string err = ttf.lastError();
}
if (!ttf.load(bytes)) {          // ya poore file ke bytes de do
    std::string err = ttf.lastError();
}
```

Kaunse tables padhe jaate hain:

| Table | Kya nikalta hai |
|---|---|
| `head` | `unitsPerEm` (16..16384), magic number `0x5F0F3CF5` check |
| `hhea` | `ascender`, `descender`, `lineGap`, `numberOfHMetrics` |
| `hmtx` | har glyph ki advance width (units) |
| `cmap` | **format 4** (Unicode BMP) subtable — char -> glyph id |
| `maxp` | `numGlyphs` |

Rasterising nahi hota — sirf naapne ke liye: text kitna chauda, line kitni unchi.

### Raw metrics (font units)

```cpp
ttf.loaded(); ttf.lastError();
ttf.unitsPerEm(); ttf.numGlyphs();
ttf.ascenderUnits(); ttf.descenderUnits();      // descender aksar negative
ttf.lineGapUnits(); ttf.numberOfHMetrics();
```

### Char -> glyph aur advance

```cpp
ttf.glyphIndex(U'A');          // glyph id; nahi mila (ya BMP ke bahar) -> 0 (.notdef)
ttf.hasGlyph(U'A');            // glyphIndex != 0
ttf.advance(U'A');             // us char ke glyph ka advance, font units
ttf.advanceUnits(glyphId);     // seedha glyph id se (galat id -> 0)
```

`numberOfHMetrics` ke baad wale glyphs aakhri hMetrics ki advance width use karte hain
(monospace tail — jaisa TTF spec kehta hai). Jo char cmap me nahi hai uska advance
`.notdef` (glyph 0) ka hota hai.

### Pixel size ke hisaab se

```cpp
ttf.scaleFor(16.0f);                    // 16 / unitsPerEm
ttf.advanceFor(U'A', 16.0f);            // pixels
ttf.ascender(16.0f); ttf.descender(16.0f);
ttf.lineHeight(16.0f);                  // (ascender - descender + lineGap) * scale
ttf.measureText("Hello", 16.0f);        // UTF-8 string ki total chaudai (pixels)
```

- `sizePx <= 0` -> sab `0` (crash nahi).
- `measureText()` UTF-8 padhta hai; `'\n'` width me nahi judta.
- cmap sirf BMP (format 4) hai — `U+FFFF` se upar ke codepoints ka glyph 0 aata hai.

### Failure

`load()` / `loadFile()` `false` dete hain aur `lastError()` me wajah hoti hai — khaali
file, sfnt version galat, table file ke bahar, `head` ka magic galat, `maxp`/`hmtx`
missing, `cmap` me format 4 nahi, ya `unitsPerEm` range ke bahar. Fail hone par font ki
saari state saaf ho jaati hai (`loaded() == false`, sab metrics 0). `clear()` bhi wahi
karta hai.

### utf8Decode

```cpp
std::vector<char32_t> cps = nova::utf8Decode("A\xC3\xA9");   // {65, 0xE9}
```

Galat ya adhoora byte -> `U+FFFD` (replacement character).

## Example

`examples/game_font_example.cpp` — bitmap text, alignment, wrapping, apna glyph, aur
(agar command line par `.ttf` ka path do) TTF metrics.
