# Fuzzy string matching

Header: `#include <nova/Fuzzy.hpp>`

Spelling mistakes, "aasa-paas ka naam", autocomplete — sab ke liye.
Sab kuch offline aur deterministic hai.

```cpp
#include <nova/Fuzzy.hpp>

nova::Fuzzy::levenshtein("kitten", "sitting");       // 3
nova::Fuzzy::damerauLevenshtein("ab", "ba");         // 1 (transposition)
nova::Fuzzy::jaroWinkler("martha", "marhta");        // 0.9611...
nova::Fuzzy::similarity("Namaste", "  namast ");     // 0.857...
```

## API

| Method | Kya deta hai |
|---|---|
| `levenshtein(a, b, maxDistance = kUnlimited)` | insert/delete/substitute ka min edit count |
| `damerauLevenshtein(a, b)` | upar wala + adjacent swap = 1 edit (OSA version) |
| `jaro(a, b)` | 0..1 similarity |
| `jaroWinkler(a, b, prefixScale = 0.1)` | Jaro + common prefix ka bonus |
| `similarity(a, b)` | 0..1 = `1 - levenshtein/max(len)` (normalize ke baad) |
| `normalize(text)` | lowercase + trim + multiple space → ek space |
| `bestMatches(query, candidates, k = 3, threshold = 0.0, normalizeFirst = true)` | ranked `Match{value, score, distance}` list |
| `Fuzzy::kUnlimited` | "koi limit nahi" sentinel |

### levenshtein ka early exit

`maxDistance` de doge to function **jaldi nikal jaata hai**: agar asli distance
`maxDistance` se zyada hai to `maxDistance + 1` return hota hai (exact value
nahi).

```cpp
nova::Fuzzy::levenshtein("kitten", "sitting", 2);   // 3  (= 2 + 1, "zyada hai")
nova::Fuzzy::levenshtein("kitten", "sitting", 3);   // 3  (exact)
nova::Fuzzy::levenshtein("kitten", "sitting");      // 3  (limit nahi)
```

Row ka minimum `maxDistance` se aage nikalte hi return ho jata hai — badi
strings par ye kaafi tez hai.

### bestMatches

- `normalizeFirst = true` (default) → query aur candidates dono `normalize()` hote hain,
  isliye `"Namaste"` aur `" namaste "` ek hi maane jaate hain.
- `score < threshold` wale nikal jaate hain.
- Ranking: score ghatta hua → distance badhta hua → naam (deterministic).
- `k == 0` → saare (threshold ke andar wale).
- `Match.distance` un strings par levenshtein hota hai jo compare hui hain
  (default me normalize ke baad wali). `Match.value` me candidate ka
  **original** text hi rehta hai.

```cpp
const std::vector<std::string> dict = {"namaste", "namaskar", "dhanyavad"};
for (const auto& m : nova::Fuzzy::bestMatches("namast", dict, 2, 0.5)) {
    // namaste (0.857), namaskar (0.625)
}
```

## Limitations

- `damerauLevenshtein` **restricted (OSA)** version hai: `"ca"` → `"abc"` par 3
  deta hai (asli Damerau 2 hota hai). Rozmarra ke transposition (ek swap) theek
  chalte hain.
- `similarity()` normalized Levenshtein par based hai — Jaro nahi. Jaro-Winkler
  chahiye to wo alag se call karo.
- Byte-level hai (UTF-8 bytes), akshar-level nahi. Devanagari ke liye pehle
  `nova::Translit::transliterate()` kar lo, tab match behtar hoga.

Test: `tests/Text/TextKitTest.cpp`.
