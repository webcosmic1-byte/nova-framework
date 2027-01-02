# Chhota (minimal / embedded) build

Ye page batata hai ki Nova ko **chhote footprint** par kaise banate hain, kya
kya band hota hai, aur kya **nahi** hota.

## "Small footprint" ka matlab yahan kya hai

Seedhi baat: Nova ek poora web framework hai — SQLite, OpenSSL, picoquic,
ONNX Runtime, cpp-httplib, nlohmann/json, sab kuch. Unme se bhaari cheezein
**optional dependencies** hain jo configure ke waqt fetch/detect hoti hain.

`NOVA_MINIMAL` ka matlab yahi hai: **wahi optional bhaari dependencies band
karo jo network/compile par sabse zyada asar daalti hain**, taaki build tez ho,
configure me koi download na ho, aur binary chhota bane.

Iska matlab **ye nahi hai** ki Nova ek no-STL embedded library ban jaati hai.
Neeche "Kya nahi hota" padho — wo hissa imaandari se likha hai.

## Build command

```bash
cmake -S . -B build-min -G Ninja \
      -DCMAKE_BUILD_TYPE=MinSizeRel \
      -DNOVA_MINIMAL=ON \
      -DNOVA_BUILD_EXAMPLES=OFF
cmake --build build-min -j4
```

`MinSizeRel` (`-Os` / `/O1`) + `NOVA_MINIMAL=ON` — dono ek saath use karo.

`NOVA_MINIMAL` ka default **OFF** hai. OFF hone par neeche ka koi bhi code
chalta hi nahi — build bilkul pehle jaisa rehta hai.

## `NOVA_MINIMAL=ON` karne par kya hota hai

CMakeLists.txt me ek hi guarded block hai (library banne se pehle), jo ye karta hai:

| Kya | Kaise | Asar |
| --- | --- | --- |
| HTTP/3 over QUIC | `NOVA_ENABLE_HTTP3` OFF (cache me force) | picoquic/picotls fetch hi nahi hote; `QuicServer`/`QuicClient` stub ban jaate hain |
| HTTPS (TLS) | `NOVA_ENABLE_TLS` OFF (cache me force) | OpenSSL dhoondha hi nahi jaata; TLS stubs |
| ONNX Runtime | `NOVA_ENABLE_ONNXRUNTIME` OFF (cache me force) | `nova::Ai::OnnxModel` stub mode me, `runtimeAvailable()` false |
| Feature flags | `add_compile_definitions(NOVA_FEATURE_HTTP3=0 NOVA_FEATURE_TLS=0 NOVA_FEATURE_AI=0)` | `<nova/Config/Features.hpp>` inko 0 dikhata hai (aur `nova::features()` se ye naam gayab ho jaate hain) |

Do baatein dhyan se:

- **Force** ka matlab force hai — `-DNOVA_MINIMAL=ON -DNOVA_ENABLE_TLS=ON` do to
  bhi TLS off rahega (cache me `OFF` likh diya jaata hai). Baad me normal build
  chahiye to `-DNOVA_MINIMAL=OFF` ke saath `-DNOVA_ENABLE_TLS=ON` (aur
  `NOVA_ENABLE_HTTP3=ON`) dobara dena padega, kyunki cache me OFF para rehta hai.
- Compile definitions `add_compile_definitions(...)` se jaati hain, isliye wo is
  directory ke **saare targets** par lagti hain (`nova`, tests, examples) —
  library target us waqt tak banta hi nahi jab block chalta hai. Installed
  library ko use karne wale project ko ye definitions apne aap nahi milti
  (dekho "Kya nahi hota").

## Feature flags: `<nova/Config/Features.hpp>`

Ye header jaan-boojh kar bilkul halka hai — sirf `<cstddef>`, `<string>`,
`<string_view>`, `<vector>`; koi nova header nahi, koi third-party nahi. Kisi
bhi module me bina kuch bhaari pull kiye include kar sakte ho.

Har flag ek macro hai jo default `1` hai aur `#ifndef` se guarded hai, to build
me `-DNOVA_FEATURE_AI=0` (ya `target_compile_definitions(... NOVA_FEATURE_AI=0)`)
de kar band kar sakte ho.

| Flag | Naam (`featureEnabled`) | Default | Kya band hota hai |
| --- | --- | --- | --- |
| `NOVA_FEATURE_CORE` | `core` | 1 (hamesha) | — (kabhi band nahi hota) |
| `NOVA_FEATURE_HTTP` | `http` | 1 | HTTP server/client, router |
| `NOVA_FEATURE_HTTP3` | `http3` | 1 | HTTP/3 over QUIC |
| `NOVA_FEATURE_TLS` | `tls` | 1 | HTTPS (OpenSSL) |
| `NOVA_FEATURE_AI` | `ai` | 1 | AI (prompts, `OnnxModel` wrapper) |
| `NOVA_FEATURE_GAME` | `game` | 1 | Game module (ECS, GameLoop, TickScheduler, ...) |
| `NOVA_FEATURE_DATABASE` | `database` | 1 | SQLite driver, query builder, ORM |
| `NOVA_FEATURE_GRPC` | `grpc` | 1 | gRPC-style services |
| `NOVA_FEATURE_GRAPHQL` | `graphql` | 1 | GraphQL |
| `NOVA_FEATURE_VIEW` | `view` | 1 | `@cpp` template view engine |
| `NOVA_FEATURE_LIVE` | `live` | 1 | `nova::Live` |
| `NOVA_FEATURE_DUSK` | `dusk` | 1 | Dusk browser/DOM testing |
| `NOVA_FEATURE_FFMPEG` | `ffmpeg` | 1 | ffmpeg wrapper |
| `NOVA_FEATURE_CRYPTO` | `crypto` | 1 | hashing / AES / passwords |
| `NOVA_FEATURE_CACHE` | `cache` | 1 | file/array cache |

### API

```cpp
#include <nova/Config/Features.hpp>

nova::featureEnabled("ai");          // constexpr bool — compile time par hi pata
nova::featureEnabled("kuch-bhi");    // anjaan naam -> false

nova::features();                    // std::vector<std::string> — jo ON hain
nova::disabledFeatures();            // jo OFF hain
nova::featureCount();                // table me kitne flags
nova::featureAt(i);                  // {name, enabled} — index se
NOVA_FEATURE_AI                      // raw macro (0 ya 1), namespace ke bahar
```

```cpp
if constexpr (nova::featureEnabled("ai")) {
    // AI wala code
}
```

Table `nova::kFeatureFlags` me hai (order = upar wali table ka order), isliye
naya flag jodna = ek `#ifndef` block + table me ek line.

**Imaandari se**: ye flags **sirf compile-time pehchan** hain. Flag 0 karne se
code apne aap compile se hat nahi jaata — `NOVA_ENABLE_*` CMake options hi tay
karte hain ki kya sach me build hota hai. Flags ka kaam hai aapke code ko
poochhne dena "is build me ye feature hai kya", aur logs me saaf dikhana.

## Kya NAHI hota (honest list)

- **No-STL port nahi hai.** Poore framework me `std::string`, `std::vector`,
  `std::function`, `std::map`, `std::thread` wagairah har jagah use hote hain.
  `NOVA_MINIMAL` inhe nahi badalta — ye ek "kam dependencies wala" build hai,
  `-fno-exceptions`/`-fno-rtti` wala ya freestanding embedded port **nahi**.
- **Exceptions aur RTTI off nahi hote.** Code `try`/`catch` aur `typeid` par
  bharosa karta hai (dekho `TickScheduler` ka exception safety).
- **Compile definitions installed library ke saath nahi jaati.** `add_compile_definitions`
  se di gayi `NOVA_FEATURE_*` values sirf is project ke targets ko milti hain;
  aapka apna project Nova ko `find_package(Nova)` se use kare to use apne aap
  default (`1`) dikhengi. Chahiye to apne target par wahi
  `target_compile_definitions(myapp PRIVATE NOVA_FEATURE_AI=0 ...)` de do.
- **`NOVA_MINIMAL` sirf 3 cheezein band karta hai** (HTTP/3, TLS, ONNX Runtime).
  SQLite, nlohmann/json, cpp-httplib abhi bhi build hote hain — wo halke hain aur
  kai modules unpar depend karte hain, isliye unhe band karne ka koi switch
  abhi nahi hai. Chahte ho to `-DNOVA_ENABLE_HTTP3=OFF -DNOVA_ENABLE_TLS=OFF`
  manually bhi de sakte ho (wahi asar).
- **Static library ka size chhoti nahi hoti apne aap** — `NOVA_MINIMAL` se
  configure fast hota hai aur fetch/dependency hat-ti hai; binary size tab
  kam hota hai jab linker sirf use hue object files khinchta hai (static
  library me ye apne aap hota hai). `MinSizeRel` + `-ffunction-sections
  -fdata-sections` + `-Wl,--gc-sections` (ya MSVC par `/OPT:REF`) se aur kam
  hota hai.
- **Koi cross-compile / wasm / mobile toolchain yahan nahi hai** — wo alag kaam
  hai.
- **`NOVA_MINIMAL=ON` ke saath tests chalane ki salah nahi hai** — kuch tests
  TLS/HTTP3 maangte hain (unke liye guard hai, par poori ctest is build me
  kaam ki nahi).

## Jaldi recipe

```bash
# chhota build
cmake -S . -B build-min -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DNOVA_MINIMAL=ON
cmake --build build-min -j4

# flags dekhna
cat > /tmp/check.cpp <<'EOF'
#include <nova/Config/Features.hpp>
#include <iostream>
int main() {
    for (const auto& f : nova::features()) std::cout << f << " ";
    std::cout << "\n";
}
EOF
c++ -std=c++17 -Iinclude /tmp/check.cpp -o /tmp/check && /tmp/check
```
