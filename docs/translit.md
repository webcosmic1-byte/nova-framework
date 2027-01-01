# Transliteration (Indian scripts → Latin) aur slug

Header: `#include <nova/Translit.hpp>`

8 scripts: **Devanagari, Bengali, Gurmukhi, Gujarati, Tamil, Telugu, Kannada,
Malayalam**. Har script ka apna table hai — independent vowels, consonants,
matras, virama/halant, anusvara, visarga, aur us script ke digits.

```cpp
#include <nova/Translit.hpp>

nova::Translit::transliterate("नमस्ते दुनिया");   // "namaste duniyaa"
nova::Translit::transliterate("தமிழ்");          // (Tamil) "tamizh"
nova::Translit::transliterateToDevanagari("bhaarat");   // "भारत"
nova::Translit::slugify("नमस्ते भारत!");         // "namaste-bhaarat"
```

## API

| Method | Kya karta hai |
|---|---|
| `transliterate(text)` | auto-detect: har script-run apni table se, baaki text waise hi |
| `transliterate(text, Script)` | ek hi script force karo |
| `transliterateToDevanagari(latin)` | Latin → Devanagari (greedy longest match) |
| `slugify(text, separator = '-')` | romanize → diacritics hatao → `nova::Slug::make()` |
| `scriptOf(cp)` | codepoint ka `Script` (Indic block se) |
| `scriptName(s)` / `scriptByName("tamil")` / `scriptNames()` | naam ↔ enum |
| `Script::{Devanagari, Bengali, Gurmukhi, Gujarati, Tamil, Telugu, Kannada, Malayalam, Unknown}` | enum |

`scriptByName` me aliases bhi chalte hain: `hindi` → Devanagari,
`bangla` → Bengali, `punjabi` → Gurmukhi. Naam case/space-insensitive hai.

## Romanization scheme

Devanagari-style ASCII (ITRANS/IAST ka ASCII roop):

```
अ a    आ aa   इ i    ई ii   उ u    ऊ uu   ऋ ri   ए e    ऐ ai   ओ o    औ au
क k    ख kh   ग g    घ gh   ङ ng   च ch   छ chh  ज j    झ jh   ञ ny
ट T    ठ Th   ड D    ढ Dh   ण N    त t    थ th   द d    ध dh   न n
प p    फ ph   ब b    भ bh   म m    य y    र r    ल l    ळ L    व v
श sh   ष Sh   स s    ह h    ं n (anusvara)   ः h (visarga)   ् = kuch nahi
```

Retroflex capital me (`T Th D Dh N`), dental lowercase me (`t th d dh n`) —
isliye `ट` aur `त` alag rehte hain.

### Rules

1. Consonant ka **inherent "a"** agle akshar ke saath likha jaata hai.
2. Matra aa jaaye to inherent "a" nahi lagta (`कि` → `ki`).
3. Virama/halant aaye to inherent "a" mar jaata hai (`क्` → `k`).
4. **Word/run ke aakhir ka inherent "a" gir jaata hai** (Hindi convention):
   `कमल` → `kamal` (kamala nahi), `राम` → `raam`.
5. Anusvara/visarga se pehle inherent "a" aa jaata hai: `सं` → `san`.
6. Script ke digits ASCII digits ban jaate hain: `पानी २` → `paanii 2`.
7. Script ke bahar ka text (ASCII, space, punctuation, dusri script) waise hi
   rehta hai, aur wo run ko tod deta hai.

### Examples (sab tests me cover hain)

| Input | Output |
|---|---|
| नमस्ते | `namaste` |
| भारत | `bhaarat` |
| कमल | `kamal` |
| राम | `raam` |
| संस्कृत | `sanskrit` |
| हिन्दी | `hindii` |
| है | `hai` |
| मैं | `main` |
| देवनागरी | `devanaagarii` |
| নমস্কার (Bengali) | `namaskaar` |
| தமிழ் (Tamil) | `tamizh` |
| తెలుగు (Telugu) | `telugu` |
| ಕನ್ನಡ (Kannada) | `kannaD` |
| മലയാളം (Malayalam) | `malayaaLan` |
| ગુજરાત (Gujarati) | `gujaraat` |
| ਪੰਜਾਬ (Gurmukhi) | `panjaab` |

## slugify

`nova::Slug` (already repo me hai) ke upar bana hai — teen step:

1. `transliterate(text)` (auto script),
2. `Unicode::stripDiacritics()` (Latin accents, jaise `café` → `cafe`),
3. `nova::Slug::make(latin, separator)` (lowercase, non-alnum → separator).

```cpp
nova::Translit::slugify("नमस्ते भारत");         // "namaste-bhaarat"
nova::Translit::slugify("Hello, World! 2026"); // "hello-world-2026"
nova::Translit::slugify("café");               // "cafe"
nova::Translit::slugify("भारत", '_');          // "bhaarat"
```

## transliterateToDevanagari (reverse)

Latin → Devanagari, greedy longest match (`chh` pehle, `ch` baad me).
Do consonant bina vowel ke lagatar aayein to pehle wale par virama lag jaata
hai (`st` → `स्त`), aur `a` consonant ke baad aaye to matra nahi lagti
(inherent "a" hi hai).

```cpp
nova::Translit::transliterateToDevanagari("namaste");   // "नमस्ते"
nova::Translit::transliterateToDevanagari("bhaarat");   // "भारत"
nova::Translit::transliterateToDevanagari("raam");      // "राम"
```

**Lossy hai** — ye wapas paane layak nahi:

- Anusvara reverse nahi hota: `n` hamesha `न` banta hai, isliye
  `sanskrit` → `सन्स्क्रित` (asli `संस्कृत`).
- Schwa deletion reverse nahi hoti: `hindi` → `हिन्दि` (asli `हिंदी`).
- `aa`/`ii` wali spelling hi wapas aati hai (yahi scheme consistent hai).
- Ye sirf Devanagari deta hai — dusri scripts ke liye reverse table nahi hai.

## Limitations (transliterate)

- Anusvara ko hamesha `n` likhte hain — Bengali ka `ং` asal me "ng" jaisa
  sunai deta hai, isliye `বাংলা` → `baanlaa` (bangla nahi).
- Conjunct ka exact pronunciation nahi (schwa deletion sirf run ke aakhir me).
- Chandrabindu (ँ), nukta wale akshar (क़, ड़), aur Gurmukhi ka addak
  (ੑ gemination) special handling nahi paate — wo chhod diye jaate hain.
- Oriya (0B00–0B7F) aur dusri scripts support nahi hain (`Script::Unknown` →
  text waise hi rehta hai).
- Output ASCII hai (diacritics nahi) — DB/URL/log ke liye seedha use ho jata hai.

Example: `examples/text_kit.cpp`. Test: `tests/Text/TextKitTest.cpp`.
