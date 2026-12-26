# nova::Http::Client (API call karna)

Header: `#include <nova/Http/Client.hpp>`

```cpp
nova::Http::Client api("https://api.example.com");
api.withToken("my-token").timeout(5).connectTimeout(3);

const nova::Http::ClientResponse res = api.get("/users/42", {{"page", "2"}});
if (res.hasError()) {
    std::cout << "failed: " << res.error();     // connection/timeout/SSL error
} else if (res.ok()) {                          // 200..299
    nova::Json user = res.json();
    std::cout << res.header("Content-Type");
}
```

## Methods

| Method | Kya karta hai |
|---|---|
| `get(path, query)` | GET + query map |
| `head(path)` | HEAD |
| `post(path, Json)` / `put` / `patch` | JSON body (`Content-Type: application/json`) |
| `del(path)` | DELETE |
| `request(method, path, body, contentType)` | koi bhi method |

## Settings (chainable)

`setBaseUrl(url)`, `withHeader(name, value)`, `withToken(token)` (Bearer),
`withBasicAuth(user, pass)`, `timeout(seconds)` (read/write), `connectTimeout(seconds)`,
`verifyTls(bool)` (default **true**), `followRedirects(bool)` (default true).

## ClientResponse

`status()`, `ok()`, `isSuccessful()`, `failed()` (error ya 4xx/5xx), `hasError()`,
`body()`, `error()`, `header(name, default)`, `headers()`, `json()`, `tryJson(out)`.

## Notes

- HTTPS ke liye OpenSSL support ON hona chahiye (`NOVA_ENABLE_TLS=ON`, default).
- Andar ki HTTP library user ko dikhti nahi — public headers me uska koi include nahi.
- Transport error par `status()` 0 hota hai aur `error()` me reason.
