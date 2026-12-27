# Random

Header: `#include <nova/Random.hpp>`

`nova::Random` — OS entropy se seed hone wala random number generator, plus range,
shuffle, token, UUID v4 jaise helpers.

```cpp
#include <nova/Random.hpp>

nova::Random rng;                       // OS entropy se seed

rng.next();                             // 64 random bits
rng.nextInt(1, 6);                      // 1..6 (dono taraf, bias ke bina)
rng.nextIntBelow(10);                   // 0..9
rng.nextDouble();                       // [0, 1)
rng.uniform(10.0, 20.0);                // [10, 20)
rng.chance(0.25);                       // 25% chance -> true
rng.nextBool();                         // 50/50

rng.bytes(16);                          // 16 random bytes
rng.hex(16);                            // 32 lowercase hex chars
rng.token(32);                          // 32 alphanumeric chars
rng.digits(6);                          // "0"-"9" — OTP jaisa
rng.alphanumeric(32);                   // A-Z a-z 0-9

rng.choice(names);                      // vector se ek random item
rng.shuffle(deck);                      // vector ko in-place shuffle
rng.sample(deck, 5);                    // 5 alag-alag random items
rng.uuid();                             // random UUID v4
```

## Seed

- `Random rng;` — OS ka CSPRNG (`/dev/urandom` / `BCryptGenRandom`) se seed.
- `Random rng(12345);` — fixed seed, har baar same output (test / game replay).
- `rng.seed(42)` / `rng.reseed()` — dobara seed karo.
- `Random::shared()` — ek process-wide instance (thread-local).
- `Random::secureBytes(n)` — seed ke bina, seedha OS CSPRNG se bytes
  (key / nonce / token ke liye yahi use karo).

## Kya-kya

| Method | Kya deta hai |
|---|---|
| `next()` | `uint64_t` — 64 random bits |
| `next32()`, `nextByte()` | 32 / 8 random bits |
| `nextBool()` | true / false (50-50) |
| `chance(p)` | `p` probability par true (0.0 -> kabhi nahi, 1.0 -> hamesha) |
| `nextInt(min, max)` | min..max dono included, unbiased (rejection sampling) |
| `nextIntBelow(bound)` | 0..bound-1 |
| `nextDouble()` / `nextFloat()` | [0, 1) |
| `uniform(min, max)` | [min, max) double |
| `fill(ptr, n)` | buffer me n random bytes |
| `bytes(n)` | `std::vector<uint8_t>` |
| `hex(byteCount)` | 2*byteCount hex chars |
| `token(length, alphabet)` | alphabet se random string (default: A-Za-z0-9) |
| `digits(length)` | sirf 0-9 |
| `alphanumeric(length)` | A-Z a-z 0-9 |
| `uuid()` | `nova::Uuid` v4 |
| `choice(container)` | ek random item (khaali container -> `std::out_of_range`) |
| `shuffle(container)` | in-place Fisher-Yates |
| `sample(container, n)` | n alag-alag items (n > size -> `std::out_of_range`) |

## Note

- `nextInt(min, max)` bias-free hai — modulo bias ke liye values reject hoti hain.
- `Random` object fast `mt19937_64` engine rakhta hai; uski seed OS entropy se aati hai.
- Crypto key / nonce ke liye `Random::secureBytes()` lo (ya `nova::Crypto::randomBytes()`).
