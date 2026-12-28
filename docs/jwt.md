# JWT (Auth)

Header: `#include <nova/Auth.hpp>` (ya `nova/Auth/Jwt.hpp`)

`nova::Jwt` — HS256 (HMAC-SHA256) JSON Web Token: banao, verify karo, refresh karo.
`nova::JwtError` (std::runtime_error se) galat token par throw hota hai.

## Token banana

```cpp
nova::Json claims = nova::Json::object();
claims["sub"]  = nova::Json("user-42");
claims["role"] = nova::Json("admin");

std::string token = nova::Jwt::create(claims, "secret", 3600);   // exp = 1 ghante baad
```

- `create(claims, secret, expiresInSeconds = 3600, notBeforeSeconds = 0)` — `iat` + `exp` khud daal deta hai (agar claims me pehle se na ho)
- `sign(payload, secret)` — bilkul waisa hi token, bina `iat`/`exp` jode (header `{"alg":"HS256","typ":"JWT"}`)
- `sign(payload, secret, header)` — apna header

## Verify

```cpp
nova::Json payload = nova::Jwt::verify(token, "secret");   // galat -> nova::JwtError
payload["sub"].asString();                                 // "user-42"
```

- `verify(token, secret, leewaySeconds = 0)` — signature (constant-time), `exp` aur `nbf` check karta hai
- `tryVerify(token, secret, payload, &error, leewaySeconds = 0)` — throw nahi, `false` + error text
- Sirf **HS256** chalta hai; `"alg":"none"` ya koi aur alg reject hota hai

## Bina verify padhna

```cpp
nova::Json data   = nova::Jwt::decode(token);        // payload
nova::Json header = nova::Jwt::decodeHeader(token);  // {"alg":"HS256","typ":"JWT"}
```

Ye signature check nahi karta — sirf dikhane/log ke liye. Bharosa mat karo.

## Refresh

```cpp
std::string fresh = nova::Jwt::refresh(oldToken, "secret", 3600);
```

Purana token verify karke wahi claims ke saath naya `iat`/`exp` wala token deta hai.

## Errors

| Error text | Kab |
| --- | --- |
| `token must have 3 parts` | token me 3 hisse nahi |
| `bad header` / `bad payload` | Base64Url galat |
| `header is not valid JSON` | header/payload JSON nahi |
| `only HS256 is supported` | alg HS256 nahi |
| `signature mismatch` | galat secret ya token badla hua |
| `token expired` | `exp` nikal gaya |
| `token not active yet` | `nbf` abhi aaya nahi |

`leewaySeconds` clock skew ke liye hai — `verify(token, secret, 30)`.
