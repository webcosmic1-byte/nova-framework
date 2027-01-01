# Pdf — chhota PDF writer + basic text reader (Section K, chunk 4)

Header: `#include <nova/Pdf.hpp>` (ya `#include <nova/Pdf/Pdf.hpp>`)

`nova::Pdf` ek hi class hai: ek PDF document banata hai (`addPage`, `text`,
`line`, `rect`, `wrappedText`, `bytes`, `save`) aur usi par static reader
functions hain (`extractText`, `extractPages`, `countPages`) jo apne hi writer
se bani PDF ka plain text wapas nikal dete hain.

Koi dependency nahi — PDF 1.4 khud likhte hain, FlateDecode ke liye repo ka
`src/Format/Deflate.hpp` use hota hai.

```cpp
#include <nova/Pdf.hpp>

nova::Pdf doc;                            // A4: 595 x 842 pt
doc.addPage();
doc.setFont(nova::Pdf::Font::HelveticaBold, 18);
doc.setTextColor({0.1, 0.2, 0.5});
doc.text(72, 760, "Hello Nova");
doc.line(72, 740, 520, 740);
doc.wrappedText(72, 700, 400, "lamba paragraph jo apne aap wrap ho jayega");
doc.save("out.pdf");

std::string text = nova::Pdf::extractTextFile("out.pdf");   // "Hello Nova\n..."
```

Coordinates PDF ki tarah: origin **neeche-left**, y upar ki taraf, unit = point
(1/72 inch). Galat use par `nova::PdfError` (`std::runtime_error`) throw hota hai.

---

## 1. Writer API

| Method | Matlab |
|---|---|
| `Pdf()` | A4 page size (595 x 842 pt) |
| `Pdf(w, h)` | apna page size |
| `Pdf::a4()` / `Pdf::letter()` | ready-made page sizes |
| `addPage()` | naya page, uska index return karta hai |
| `pageCount()` | kitne page |
| `selectPage(i)` | aage ki drawing us page par (galat index -> `PdfError`) |
| `currentPage()` | abhi kaun sa page |
| `setFont(font, size)` | font + size (default Helvetica 12) |
| `setTextColor(Color)` | text ka fill colour (0.0 - 1.0 per channel) |
| `setDrawColor(Color)` | line / stroke colour |
| `setFillColor(Color)` | `rect(..., true)` ka fill colour |
| `setLineWidth(w)` | line ki motai (pt) |
| `text(x, y, s)` | `(x, y)` baseline par ek line text |
| `wrappedText(x, y, maxWidth, s, lineHeight = 1.25)` | text ko `maxWidth` me todta hai; **aakhri line ka y** return karta hai |
| `line(x1, y1, x2, y2)` | seedhi line |
| `rect(x, y, w, h, fill = false)` | rectangle (stroke ya fill) |
| `moveTo(x, y)` / `lineTo(x, y)` / `strokePath()` | aadha-adhura path |
| `bytes()` | poori PDF `std::string` me |
| `save(path)` | file par likh do (`bool`, fail par `FileError`) |

Fonts (sab built-in Type1, WinAnsi encoding, `/F1`..`/F10`):

```
Helvetica  HelveticaBold  HelveticaOblique  HelveticaBoldOblique
TimesRoman TimesBold      TimesItalic       TimesBoldItalic
Courier    CourierBold
```

Text ka encoding: input UTF-8 hota hai, andar **WinAnsi** me badal kar likha
jata hai (ASCII + Latin-1 `U+00A0`..`U+00FF`). Baaki characters `?` ban jate hain.
`(`, `)` aur `\` khud escape hote hain, isliye text me aane wale bracket se PDF
tooti nahi.

`wrappedText` ki width approximation hai (per-character avg width table:
Helvetica/Times ~0.5 em, Courier 0.6 em) — asli font metrics nahi hain, isliye
line thoda aage-peeche ho sakta hai.

File ka structure: `%PDF-1.4` header, catalog, pages tree, per page ek Page
object + ek uncompressed content stream, 10 font objects, `xref` table,
`trailer`, `%%EOF`.

---

## 2. Reader API (basic)

| Method | Matlab |
|---|---|
| `Pdf::extractText(bytes)` | saare pages ka text, `\n` se juda |
| `Pdf::extractTextFile(path)` | wahi, file se |
| `Pdf::extractPages(bytes)` | ek-ek content stream ka text (`vector<string>`) |
| `Pdf::countPages(bytes)` | `/Type /Page` objects ki ginti (approx) |

Kaam kaise karta hai:

1. file me `stream ... endstream` blocks dhoondhe jate hain (dictionary se
   `endstream` me `stream` wale shabd alag kiye jate hain),
2. dictionary me `/FlateDecode` ho to stream zlib header hata kar inflate hota hai,
   warna raw bytes hi content stream hain,
3. content stream me `(...)` literal string (escapes + octal), `<hex>` string
   aur array `[...]` ke andar ke strings nikale jate hain; `Tj` / `TJ` / `'` / `"`
   par text jod diya jata hai, `Td` / `TD` / `T*` / `Tm` / `BT` / `ET` par nayi line,
4. bytes wapas UTF-8 me (ASCII direct, `0xA0`-`0xFF` Latin-1, baaki `?`).

```cpp
std::string pdf = doc.bytes();
nova::Pdf::countPages(pdf);                     // 2
std::vector<std::string> pages = nova::Pdf::extractPages(pdf);
std::string all = nova::Pdf::extractText(pdf);  // "Hello Nova\n..."
```

---

## 3. Kya support NAHI hai (honest list)

Writer:

- **Compression nahi** — content streams uncompressed hote hain (file bada hota hai).
- **Embedded / TrueType / TTF fonts nahi**, sirf 14 standard Type1 fonts me se 10.
  Isliye **Devanagari / Hindi / Tamil / emoji nahi** — non-Latin-1 characters `?` ban jate hain.
- **Images nahi** (koi XObject/JPEG embed nahi), **links/annotations nahi**,
  **forms / AcroForm nahi**, **bookmarks/outline nahi**, **metadata/Info dictionary nahi**.
- **Encryption / password nahi**, **linearization nahi**, **PDF/A nahi**.
- Text measurement asli font metrics se nahi hoti (upar dekho).
- Sirf text, line, rectangle aur simple path — circle/bezier helper nahi
  (`moveTo`/`lineTo` se khud bana sakte ho), rotation/transformation matrix ka
  koi helper nahi, table layout engine nahi.

Reader:

- **Sirf apne writer jaisi simple PDFs ke liye bana hai.** Acrobat/Chrome ki
  PDFs par bharosa nahi kar sakte.
- Object streams (`/ObjStm`), cross-reference streams, `/XRef` parsing — kuch nahi.
  `xref` table padhi hi nahi jaati; objects linear scan se dhoondhe jate hain.
- **Sirf FlateDecode** support hai. LZW, ASCII85, RunLength, DCT (JPEG) wale
  streams decode nahi hote (chhod diye jate hain).
- **Fonts ka ToUnicode CMap nahi padha jata** — text bytes WinAnsi maan kar
  UTF-8 me badle jate hain. Isliye subset/embedded font wali PDFs me text
  kachra aa sakta hai.
- Text ka **layout/position recover nahi hota** (koi `Tm` matrix maths nahi) —
  line breaks operator ke hisaab se lagte hain, isliye ek hi line ke tukde
  alag lines me aa sakte hain.
- Har content-stream jaisa stream text ke liye scan hota hai (form XObject,
  annotation appearance stream bhi ginti me aa sakte hain), aur khaali text
  wale pages `extractPages` me nahi aate.
- **Images / tables / shapes / annotations** ka koi extraction nahi.
- `countPages` `/Page` substring ginata hai — text me aaya `/Page` bhi ginti me aa sakta hai.
- Bahut badi ya kharab file par ye "best effort" hai: kharab stream chupchap
  chhod di jati hai, poora reader kabhi crash nahi karta (par galat text de sakta hai).

---

## 4. Test

`tests/Media/MediaKitTest.cpp` — multi-page PDF likhta hai (text, escaping,
UTF-8 -> WinAnsi -> UTF-8, `wrappedText`, line, rect), phir `extractText` /
`extractPages` / `countPages` se wahi text wapas check karta hai, aur file par
save -> `extractTextFile` bhi. Sab offline.
