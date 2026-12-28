# Save game

Header: `#include <nova/Game/SaveGame.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Save slots: JSON save (poore khel ka state ek `Json` me) ya binary save (apna
byte format), har save me CRC32 checksum. Koi external dependency nahi.

| Type | Kya hai |
|---|---|
| `nova::SaveManager` | folder, prefix, game version, save / load / list / remove |
| `nova::SaveInfo` | ek slot ki info: slot, label, gameVersion, formatVersion, timestamp, checksum, size, binary |

## Save + load (JSON)

```cpp
#include <nova/Game.hpp>

nova::SaveManager saves("saves");       // folder (na ho to ban jaata hai)
saves.setGameVersion("0.2.2");          // "kis version me save hua" ke liye

nova::Json state = nova::Json::object();
state["level"] = 3;
state["coins"] = 250;
state["name"] = "hero";

saves.saveJson("slot1", state, "Chapter 2");   // slot, data, label (optional)

nova::Json loaded;
if (saves.loadJson("slot1", loaded)) {
    loaded["level"].toInt();        // 3
}
```

File: `<dir>/<prefix>_<slot>.json` — ek envelope:

```json
{
  "format": 1,
  "slot": "slot1",
  "label": "Chapter 2",
  "gameVersion": "0.2.2",
  "timestamp": 1767000000,
  "checksum": 305419896,
  "data": { "coins": 250, "level": 3, "name": "hero" }
}
```

## Save + load (binary)

```cpp
std::vector<std::uint8_t> bytes = {1, 2, 3, 250};
saves.saveBinary("quick", bytes, "Quick save");

std::vector<std::uint8_t> raw;
if (saves.loadBinary("quick", raw)) {
    raw.size();     // 4
}
```

File: `<dir>/<prefix>_<slot>.sav` — little-endian binary container:
magic `NOVASAVE`, format version, checksum, timestamp, slot, label,
gameVersion, payload size, payload.

Ek slot ya JSON hai ya binary — ek format me save karne par doosri file hat
jaati hai.

## Slots

```cpp
saves.exists("slot1");
saves.info("slot1", info);      // SaveInfo
saves.list();                   // saare saves, naya pehle (timestamp desc)
saves.remove("slot1");          // true = kuch hataya
saves.clear();                  // is prefix ke saare save files, count return

saves.pathFor("slot1");         // .../save_slot1.json
saves.binaryPathFor("slot1");   // .../save_slot1.sav

saves.setDirectory("saves2");
saves.setPrefix("game");        // file: game_slot1.json
```

`SaveInfo`: `slot`, `label`, `gameVersion`, `formatVersion`, `timestamp`
(epoch seconds), `checksum`, `size` (payload bytes), `binary`.

## Checksum

Har save me payload ka CRC32 hota hai. File me data badla (ya corrupt hua) to
load `false` deta hai aur `saves.lastError()` me `"corrupt save (checksum
mismatch or bad format)"` aata hai.

```cpp
nova::SaveManager::checksum(std::string("123456789"));   // 0xCBF43926 (CRC32)
nova::SaveManager::checksum(bytes);                      // vector<uint8_t>
```

Format version (`SaveManager::kFormatVersion`) mismatch hone par bhi load
fail hota hai.

## Rules

- Slot naam me sirf `A-Z a-z 0-9 _ -` chalte hain (max 64 chars). Galat naam par
  `saveJson`/`saveBinary` `false` deta hai aur `lastError()` set karta hai —
  isse `../` jaisi cheezein folder ke bahar nahi likh sakti.
- `list()` / `clear()` folder na hone par crash nahi karte (khali list / 0).
- Corrupt save (checksum mismatch / galat file) `list()` me nahi aata aur
  `info()` uske liye `false` deta hai — file wahi rehti hai jab tak aap
  `remove()` na karo.
- `loadJson` slot na mile to `false` + `lastError()`.

## Example

`examples/game_save_example.cpp` — save, load, list, binary, tamper check aur
remove/clear ka chalne wala demo.
