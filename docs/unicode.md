# Unicode helpers (UTF-8)

Header: `#include <nova/Unicode.hpp>`

Indic text ke saath kaam karne ke liye zaroori chhote helpers: codepoint
ginti, slicing, validation, case, grapheme cluster aur display width.

```cpp
#include <nova/Unicode.hpp>

const std::string s = "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87";  // नमस्ते

nova::Unicode::length(s);          // 6   (bytes 18 hain)
nova::Unicode::graphemeLength(s);  // 4   (na | ma | s+virama | ta+e)
nova::Unicode::width(s);           // 4   (terminal columns)
nova::Unicode::isValidUtf8(s);     // true
```

## API

| Method | Kya deta hai |
|---|---|
| `codepoints(text)` | `std::vector<char32_t>`; invalid byte → `U+FFFD` (ek byte aage) |
| `length(text)` / `codepointLength(text)` | codepoints me lambai |
| `substr(text, startCodepoint, count = npos)` | codepoint boundary par slice |
| `encode(cp)` | codepoint → UTF-8 string |
| `isValidUtf8(text)` | poora valid UTF-8? |
| `replaceInvalid(text, replacement = U+FFFD)` | invalid bytes ki jagah replacement |
| `toLower(text)` / `toUpper(text)` | ASCII + Latin-1 + Latin Extended-A |
| `caseFold(text)` | lowercase + ß→ss, İ→i, final sigma→sigma |
| `isCombiningMark(cp)` | combining mark? (matra, virama, anusvara, accents, ZWJ) |
| `graphemes(text)` | cluster-wise `std::vector<std::string>` |
| `graphemeLength(text)` | clusters ki ginti |
| `codepointWidth(cp)` / `width(text)` | 0, 1 ya 2 (terminal columns) |
| `stripDiacritics(text)` | Latin accents hata ke base ASCII |
| `Unicode::npos` | "aakhir tak" |

## Validation ke rules

Strict UTF-8 check: overlong forms reject, surrogates (`U+D800..U+DFFF`) reject,
`U+10FFFF` ke aage reject, adhure multibyte sequence reject. Invalid byte par
decode `U+FFFD` deta hai aur **ek byte** aage badhta hai (isliye
`replaceInvalid` har kharab byte ke liye ek replacement deta hai).

```cpp
nova::Unicode::isValidUtf8("\xFF");              // false
nova::Unicode::isValidUtf8("\xC0\xAF");          // false (overlong)
nova::Unicode::isValidUtf8("\xED\xA0\x80");      // false (surrogate)
nova::Unicode::replaceInvalid("a\xFF" "b");      // "a\uFFFDb"
```

## Case

- ASCII `A-Z`, Latin-1 (`À-Þ`), Latin Extended-A ke basic even/odd pairs.
- Greek aur Cyrillic ka basic block bhi (bonus).
- **Devanagari/Indic me case nahi hota** — `toLower("नमस्ते")` waisa hi rehta hai
  (safe hai, kuch bigadta nahi).
- `caseFold()` lowercase ke saath `ß → ss`, `İ → i`, `ς → σ` bhi karta hai.

## Grapheme clusters — simple rule

Poora UAX #29 implement nahi kiya. Rule ye hai:

> Ek base codepoint, aur uske baad aane wale saare **combining marks**
> (Indic matra/virama/anusvara/visarga, Latin accents, variation selectors,
> ZWJ) usi cluster me jaate hain.

Isliye `"नमस्ते"` ke 4 clusters bante hain: `न | म | स् | ते`.

**Limitations:**

- Emoji ZWJ sequences (👨‍👩‍👧), flags (🇮🇳), skin-tone modifiers — sab alag-alag
  clusters ban sakte hain.
- Indic me "conjunct" ke andar ka cluster alag ho sakta hai: `स्त` me `स्` aur `त`
  do clusters hain (asli akshar ek hota hai). Isliye `graphemeLength` display
  units nahi, "base + marks" units deta hai.
- CRLF ko ek cluster nahi maana jaata.

## Display width

`codepointWidth`: control characters 0, combining marks 0, zero-width
(U+200B..U+200F, U+FEFF) 0, CJK/Hangul/fullwidth/emoji wide 2, baaki 1.

Devanagari ka base akshar 1 column ginta hai (matra 0) — ye ek **approximation**
hai; actual rendering me conjunct ka width alag ho sakta hai.

## stripDiacritics

Latin-1 Supplement (0xC0–0xFF) aur Latin Extended-A (0x100–0x17F) ka poora
table hai:

```cpp
nova::Unicode::stripDiacritics("café");   // "cafe"
nova::Unicode::stripDiacritics("naïve");  // "naive"
nova::Unicode::stripDiacritics("śrī");    // "sri"
nova::Unicode::stripDiacritics("नमस्ते");  // waise hi (Indic ko chhua nahi)
```

Test: `tests/Text/TextKitTest.cpp`.
