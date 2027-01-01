# OTP — One Time Password (Section K)

Numeric OTP banane aur verify karne ka chhota engine. Code server par plain
store nahi hota: token ke andar sirf `HMAC-SHA256(secret, code)` ka hash,
expiry aur attempts jaate hain, aur poora token HMAC se signed hota hai —
isliye ye **stateless** hai (DB me sirf token rakho).

```cpp
#include <nova/Otp.hpp>

nova::OtpConfig cfg;
cfg.secret = "otp-secret";        // .env se aaye
cfg.digits = 6;
cfg.ttlSeconds = 300;
cfg.maxAttempts = 5;

nova::Otp otp(cfg);

nova::Otp::Issued issued = otp.issueNew(now);      // issued.code + issued.token
// SMS/email se issued.code bhejo, issued.token apne DB me rakho

nova::OtpVerifyResult r = otp.verify(savedToken, userCode, now);
if (r.ok) {
    // login kar do
} else if (r.reason == "mismatch") {
    // r.token = naya token (attempts +1) — ise save karo
}
```

## Token format

```
base64url(payloadJson) "." hex(HMAC-SHA256(secret, payloadJson))

payloadJson = {"c":"<codeHash>","i":<issuedAt>,"e":<expiresAt>,"a":<attempts>}
```

Code token me plain nahi jaata, aur token ke ek byte badalne par signature
verify fail ho jaata hai. Signature compare constant-time hota hai
(`nova::Hmac::equals`).

## API — `nova::Otp`

| Method | Kaam |
|---|---|
| `Otp(const OtpConfig&)` | config validate karta hai; galat config par `OtpError` throw |
| `generateCode()` | CSPRNG (`Random::secureBytes` + rejection sampling) se numeric code |
| `hashCode(code)` / `static hashCode(secret, code)` | `HMAC-SHA256(secret, code)` ka hex |
| `issue(code, now)` | diye hue code ka signed token |
| `issueNew(now)` | naya code + token + expiry (`Issued`) |
| `parse(token, out)` | signature verify karke payload `OtpToken` me |
| `expiresAt(token)` | expiry epoch; `-1` = token galat |
| `attemptsLeft(token)` | bache hue attempts; `-1` = token galat |
| `verify(token, code, now)` | `OtpVerifyResult{ok, reason, attemptsLeft, token}` |
| `canResend(key, now)` / `resendWait(key, now)` | resend throttle (key = phone/email) |
| `markSent(key, now)` | bhej diya — throttle clock chalu |
| `clearThrottle(key)` / `clearAllThrottles()` | throttle hatao |
| `config()` | jo config laga hai |

### `OtpConfig`

| Field | Default | Matlab |
|---|---|---|
| `secret` | — | HMAC secret (khaali = `OtpError`) |
| `digits` | `6` | code ki lambai, 4..10 |
| `ttlSeconds` | `300` | code kitni der zinda |
| `maxAttempts` | `5` | galat code kitni baar chala |
| `resendCooldownSeconds` | `30` | do SMS ke beech minimum gap |

### `OtpVerifyResult`

| Field | Matlab |
|---|---|
| `ok` | `true` = code sahi tha |
| `reason` | `""` / `"invalid_token"` / `"expired"` / `"too_many_attempts"` / `"mismatch"` |
| `attemptsLeft` | bachi koshishein |
| `token` | mismatch par naya token (attempts +1) — **save karna zaroori hai**, warna attempt limit kabhi nahi lagegi |

`OtpToken` me `codeHash`, `issuedAt`, `expiresAt`, `attempts`, aur helpers
`expired(now)` / `secondsLeft(now)` hain.

## Kya configure karna padega

- `OtpConfig::secret` — `.env` me rakho (e.g. `OTP_SECRET`), code me hardcode na karo.
  Secret badalne par purane saare token invalid ho jaate hain.
- `digits`, `ttlSeconds`, `maxAttempts`, `resendCooldownSeconds` — apne product ke hisaab se.
- SMS bhejne ke liye `nova::Sms::SmsClient` (docs/sms.md) chahiye; email ke liye `nova::Mail`.
- Token ko DB/redis me store karna aapka kaam hai (verify ke baad naya token save karo).

## Dhyan rakhne wali baatein

- Throttle **process ke andar** hai (in-memory map). Multi-instance setup me key
  ko shared cache me rakho ya `canResend`/`markSent` ko apne store se replace karo.
- `verify` ke baad `ok == true` hone par bhi token ko consume karna aapka kaam hai
  (dobara use na ho — naya token issue karo ya DB se hata do).
- Har galat koshish naya token deti hai; use save na karo to limit bekaar hai.

## Example

`examples/integrations_kit.cpp` me OTP + SMS (fake provider) ka poora flow hai.
