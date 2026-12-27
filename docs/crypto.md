# Crypto

Header: `#include <nova/Crypto.hpp>` (ya alag-alag: `nova/Crypto/Sha256.hpp`, ...)

Ek jagah: SHA-256 / SHA-1 / MD5, HMAC, PBKDF2, bcrypt, Argon2, AES (CBC / CTR / GCM),
`Password` facade aur `Crypto` helpers. Kuch bhi galat -> `nova::CryptoError`.

Sab kuch pure C++17 me hai — koi external crypto library nahi chahiye.

## Sha256 / Sha1 / Md5

```cpp
#include <nova/Crypto/Sha256.hpp>
#include <nova/Crypto/Sha1.hpp>
#include <nova/Crypto/Md5.hpp>

nova::Sha256::hex("hello");
// "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824"
auto raw = nova::Sha256::digest("hello");      // std::array<uint8_t, 32>

// streaming (bade file ke liye)
nova::Sha256 h;
h.update("hello ");
h.update("world");
std::string hex = h.hexDigest();
h.reset();

nova::Sha1::hex("abc");   // "a9993e364706816aba3e25717850c26c9cd0d89d"
nova::Md5::hex("abc");    // "900150983cd24fb0d6963f7d28e17f72"
```

| Class | Size | Note |
|---|---|---|
| `nova::Sha256` | 32 bytes | naye kaam ke liye yahi |
| `nova::Sha1` | 20 bytes | purana / legacy — safe nahi hai |
| `nova::Md5` | 16 bytes | checksum / legacy — safe nahi hai |

Teeno me same API: `update()`, `digest()`, `hexDigest()`, `reset()`,
`digestOf()`, `hex()`.

## Hmac (RFC 2104)

```cpp
#include <nova/Crypto/Hmac.hpp>

nova::Hmac::sha256Hex("key", "The quick brown fox jumps over the lazy dog");
// "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8"
nova::Hmac::sha1Hex("key", "message");
nova::Hmac::compute(nova::Hmac::Algorithm::Sha256, key, message);   // raw bytes
nova::Hmac::hex(nova::Hmac::Algorithm::Sha1, key, message);

nova::Hmac::equals(sigA, sigB);    // constant-time compare (webhook verify ke liye)
```

## Pbkdf2 (RFC 8018)

```cpp
#include <nova/Crypto/Pbkdf2.hpp>

auto key = nova::Pbkdf2::derive("password", "salt", 100000, 32);       // HMAC-SHA256
std::string hex = nova::Pbkdf2::deriveHex("password", "salt", 100000, 32);

nova::Pbkdf2::verify("password", "salt", 100000, 32, savedHex);        // true / false

// purana HMAC-SHA1 wala format
nova::Pbkdf2::derive(password, salt, 4096, 20, nova::Pbkdf2::Hash::Sha1);
```

## Bcrypt

```cpp
#include <nova/Crypto/Bcrypt.hpp>

std::string hash = nova::Bcrypt::hash("mera-password");        // cost 10 (default)
// "$2b$10$N9qo8uLOickgx2ZMRZoMyeIjZAgcfl7p92ldGxad68LJZdL17lhWy"

nova::Bcrypt::verify("mera-password", hash);    // true
nova::Bcrypt::verify("galat", hash);            // false

nova::Bcrypt::hash("mera-password", 12);        // cost 12 — zyada slow, zyada safe
nova::Bcrypt::isHash(hash);                     // true
nova::Bcrypt::costOf(hash);                     // 10   (valid hash nahi -> -1)
```

- cost 4..31 (2^cost rounds), 10-12 practical hai.
- Salt (16 random bytes) har baar naya — same password ka hash har baar alag.
- 72 byte se aage ka password bcrypt ignore karta hai.
- `$2a$` / `$2b$` / `$2y$` teeno hash verify ho jaate hain.

## Argon2 (RFC 9106)

```cpp
#include <nova/Crypto/Argon2.hpp>

std::string hash = nova::Argon2::hash("mera-password");
// "$argon2id$v=19$m=65536,t=3,p=1$<salt>$<hash>"

nova::Argon2::verify("mera-password", hash);    // true

nova::Argon2::Params p;
p.memoryKiB = 16384;      // 16 MiB
p.iterations = 2;
p.parallelism = 1;
p.hashLength = 32;
std::string h2 = nova::Argon2::hash("mera-password", p);

auto key = nova::Argon2::derive("password", "salt-16-bytes..", p);   // raw bytes
```

| Param | Default | Matlab |
|---|---|---|
| `memoryKiB` | 65536 | memory (64 MiB), `>= 8 * parallelism` hona chahiye |
| `iterations` | 3 | passes |
| `parallelism` | 1 | lanes (abhi sequential chalta hai — same output) |
| `hashLength` | 32 | tag length (bytes) |

Variant: `Argon2id` (default, best), `Argon2i`, `Argon2d`.
Salt kam se kam 8 byte (`hash()` khud 16-byte random salt banata hai).

## Aes

```cpp
#include <nova/Crypto/Aes.hpp>

nova::Aes aes(key);                          // key 16 / 24 / 32 byte
std::uint8_t out[16];
aes.encryptBlock(in, out);
aes.decryptBlock(out, in);
aes.keySize();   // 16 / 24 / 32
aes.rounds();    // 10 / 12 / 14
```

### AesCbc (PKCS#7 padding)

```cpp
std::string key = nova::Crypto::randomKey(32);
std::string iv  = nova::Crypto::randomKey(16);

std::string ct = nova::AesCbc::encrypt("secret text", key, iv);
std::string pt = nova::AesCbc::decrypt(ct, key, iv);   // "secret text"
```

Galat key / galat IV / galat padding -> `CryptoError`.

### AesCtr (stream, no padding)

```cpp
std::string nonce = nova::Crypto::randomKey(16);        // 16-byte initial counter block
std::string ct = nova::AesCtr::encrypt("secret text", key, nonce);
std::string pt = nova::AesCtr::decrypt(ct, key, nonce);
```

### AesGcm (AEAD — sabse safe)

```cpp
std::string nonce = nova::Crypto::randomKey(12);        // 12-byte nonce

auto r = nova::AesGcm::encrypt("secret text", key, nonce, "aad");
r.ciphertext;   // plaintext jitna hi lamba
r.tag;          // 16-byte auth tag

std::string pt = nova::AesGcm::decrypt(r.ciphertext, r.tag, key, nonce, "aad");
// tag / aad / ciphertext me ek bit badla -> CryptoError

// ek string me ciphertext + tag
std::string sealed = nova::AesGcm::seal("secret text", key, nonce);
std::string opened = nova::AesGcm::open(sealed, key, nonce);
```

Nonce 12 byte se alag bhi chalega (GCM spec ka J0 banta hai) — par 12 byte hi
recommend hai, aur kabhi repeat mat karna.

## Password (bcrypt + argon2, ek darwaza)

```cpp
#include <nova/Crypto/Password.hpp>

std::string hash = nova::Password::hash("mera-password");   // bcrypt cost 10
nova::Password::verify("mera-password", hash);              // true
nova::Password::verify("galat", hash);                      // false
nova::Password::needsRehash(hash);                          // false
```

`verify()` hash text dekh kar khud pata karta hai: `$2b$`/`$2a$`/`$2y$` -> Bcrypt,
`$argon2id$`/`$argon2i$`/`$argon2d$` -> Argon2. Kuch aur / galat -> `false` (throw nahi).

## Crypto helpers

```cpp
#include <nova/Crypto/Crypto.hpp>

nova::Crypto::randomBytes(32);              // std::vector<uint8_t> (OS CSPRNG)
nova::Crypto::randomKey(32);                // binary string key
nova::Crypto::randomHex(16);                // 32 hex chars

nova::Crypto::constantTimeEquals(sigA, sigB);   // timing-safe compare

std::string secret = "...";
nova::Crypto::wipe(secret);                 // memory zero (best effort)
```
