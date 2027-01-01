# Captcha

Header: `#include <nova/Captcha.hpp>` (ya `nova/Captcha/Captcha.hpp`)

**Store-free** captcha: server par kuch save nahi karna padta. Token ke andar hi
answer ka hash, issue time aur expiry hota hai, aur poora payload
`nova::Hmac::sha256` se sign hota hai (signature `nova::Hmac::equals` se
constant-time compare hota hai).

```cpp
#include <nova/Captcha.hpp>

const std::string secret = "server-ka-secret";

nova::Captcha::Challenge c = nova::Captcha::generateArithmetic(secret, 300);
c.id;         // public id ("3f9a1c2b")
c.question;   // "What is 7 + 5?"
c.token;      // client ko bhejo — "<hex payload>.<hmac sha256>"
c.expiresAt;  // epoch seconds

// user ne "12" type kiya:
nova::Captcha::verify("12", c.token, secret, 300);   // true
```

| API | Kaam |
| --- | --- |
| `generateArithmetic(secret, ttl = 300, now = 0, rng = nullptr, maxOperand = 12)` | `+` / `-` / `x` ka sawaal (negative answer nahi aata) |
| `generateWord(secret, length = 6, ttl = 300, now = 0, rng = nullptr)` | random letters ka word (length 3..24), 0/O/1/l jaise confusing character nahi |
| `verify(answer, token, secret, maxAgeSeconds = 300, nowEpoch = 0)` | signature + expiry + maxAge + answer, sab sahi to `true` |
| `decodePayload(token, secret)` | token ke andar ka payload (`"v1:id:issued:expires:hash"`), galat signature par `""` |
| `expiryOf(token, secret)` | expiry epoch, galat token par `0` |
| `normalizeAnswer(text)` | trim + lowercase + andar ke space hata do |
| `answerHash(text)` | normalized answer ka sha256, pehle 16 hex char |

`Challenge` ke fields: `id`, `question`, `token`, `answer`, `issuedAt`, `expiresAt`.

`answer` field sirf debug/test ke liye hai (word captcha me image render karne
ke liye bhi kaam aata hai) — **client ko plain text me mat bhejo**, sirf
`token` aur `question` bhejo.

## Token format

```
payload  = "v1:<id>:<issuedAt>:<expiresAt>:<answerHash16>"
token    = hex(payload) + "." + HMAC-SHA256(secret, hex(payload))
```

Token ka koi bhi character badla, secret badla, ya `maxAgeSeconds` se purana
token aaya -> `verify()` false. Answer compare karne se pehle normalize hota
hai, isliye `" Mango "` aur `"mango"` dono chalte hain.

## Options

- `ttlSeconds <= 0` -> default 300.
- `nowEpoch == 0` -> current clock (`std::time`). Test me fixed epoch do, phir
  result deterministic rehta hai.
- `maxAgeSeconds <= 0` -> sirf token ki expiry dekhi jaati hai.
- `rng != nullptr` -> apna `nova::Random` do (seeded), warna process-wide
  `Random::shared()` use hota hai.

```cpp
// deterministic test
nova::Random rng(2026);
auto c = nova::Captcha::generateArithmetic("s", 300, 1700000000, &rng);
nova::Captcha::verify(c.answer, c.token, "s", 300, 1700000010);   // true
nova::Captcha::verify(c.answer, c.token, "s", 300, 1700000301);   // false (expire)
```
