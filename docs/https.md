# HTTPS (TLS)

Server-side TLS OpenSSL se hota hai, lekin OpenSSL user ko dikhta nahi (public headers me
koi openssl include nahi, koi extra link nahi).

```cpp
#include <nova/Http/Server.hpp>

nova::Server server(router);
server.setHost("0.0.0.0").setPort(8443);
server.setCertificate("cert.pem", "key.pem");   // dono chahiye

if (!server.startAsync()) {
    std::cout << server.tlsError();             // kya galat hua
    return 1;
}
std::cout << server.address();                  // "https://0.0.0.0:8443"
```

## Self-signed certificate (local test)

```bash
openssl req -x509 -newkey rsa:2048 -nodes -days 365 \
        -keyout key.pem -out cert.pem -subj "/CN=localhost"
```

## Security defaults

- Minimum protocol: **TLS 1.2** (TLS 1.3 supported)
- Compression off (`SSL_OP_NO_COMPRESSION`)
- Certificate + private key match check hota hai, warna `startAsync()` false + `tlsError()`
- Handshake non-blocking hai (event loop me, alag thread nahi)
- TLS band karna ho: `-DNOVA_ENABLE_TLS=OFF` se build karo

## Request side

```cpp
req.isSecure();          // true jab TLS par aaya ho
req.scheme();            // "https"
req.port();              // Host header ka port, warna 443
```

## Notes

- `startAsync()` false hone par `server.tlsError()` me asli reason hota hai
  (cert file nahi mili / key load nahi hui / key match nahi karti).
- `isTls()` batata hai ki server TLS par chalega ya nahi.

## .env se TLS on/off (NOVA_TLS_MODE)

`Config::loadEnv(".env")` ke baad `Server` ye keys khud padhta hai:

| Key | Default | Matlab |
| --- | --- | --- |
| `NOVA_TLS_MODE` | `auto` | `auto` = cert ho to HTTPS, HTTPS proxy ke peeche HTTP · `on` = HTTPS hi · `off` = plain HTTP |
| `NOVA_TLS_CERT` / `NOVA_TLS_KEY` | khali | certificate aur key file |
| `NOVA_BEHIND_PROXY` | khali | `1` = HTTPS pehle se upar sambhala hua hai |

- `auto` + cert diya + koi proxy nahi -> HTTPS
- `auto` + Render/Railway (ya `NOVA_BEHIND_PROXY=1`) -> TLS off, plain HTTP (HTTPS upar hi hai)
- `on` + certificate nahi -> `start()` `false`, lastError: `NOVA_TLS_MODE=on lekin NOVA_TLS_CERT / NOVA_TLS_KEY nahi diye`
- `off` -> cert ho to bhi plain HTTP

`server.setCertificate("cert.pem", "key.pem")` env ko override karta hai.
