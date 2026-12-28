# .env (NOVA_* defaults)

Nova har setting **process env** se padhta hai. Framework repo ka `.env` sirf framework ke
build/tests ke liye hai — aapke project me wo use nahi hota.

## Template: `.env.example`

Repo root me `.env.example` rakha hai (Laravel jaisa). Apne project me use karo:

1. `.env.example` ko apne project ki root me `.env` naam se copy karo
2. jo key nahi chahiye hata do (ya khali chhod do)
3. `main()` ke shuru me load karo:

```cpp
#include <nova/Config.hpp>
#include <nova/Http/Server.hpp>

int main()
{
    nova::Config::loadEnv(".env");        // .env -> process env

    nova::Server server;
    // NOVA_HOST / NOVA_PORT / NOVA_TLS_MODE ... yahan se apne aap lag gaye
    server.start();
}
```

Ya `.env` file ke bina: OS/shell me `export NOVA_PORT=3000`, ya platform ke dashboard me
(Render → Environment) daal do. Jo key set nahi karte, uske liye code ka default chalta hai.

## Keys

| Key | Default | Kahan lagta hai |
| --- | --- | --- |
| `NOVA_HOST` | `127.0.0.1` | `Server` host |
| `NOVA_PORT` | `8080` | `Server` port — `NOVA_PORT` na ho to platform ka `PORT`, phir 8080 |
| `NOVA_SERVER_HEADER` | `nova` | `Server:` header |
| `NOVA_BACKLOG` | `1024` | listen backlog |
| `NOVA_TIMEOUT` | `30` | idle connection timeout (seconds) |
| `NOVA_MAX_BODY` | `8388608` | max request body (bytes) |
| `NOVA_THREADS` | `0` | `Server` + `ThreadPool` worker threads (0 = auto) |
| `NOVA_MAX_CONNECTIONS` | `4096` | `Server` max connections |
| `NOVA_TLS_MODE` | `auto` | `auto` / `on` / `off` — neeche dekho |
| `NOVA_TLS_CERT`, `NOVA_TLS_KEY` | khali | TLS certificate + key file |
| `NOVA_BEHIND_PROXY` | khali | `1` = HTTPS pehle se upar sambhala hua hai |
| `NOVA_SESSION_LIFETIME` | `1800` | `Session` lifetime (seconds) |
| `NOVA_CLIENT_TIMEOUT` | `10` | `Http::Client` read timeout (seconds) |
| `NOVA_CLIENT_CONNECT_TIMEOUT` | `10` | `Http::Client` connect timeout (seconds) |
| `NOVA_LOG_LEVEL` | `info` | `Log` level: trace / debug / info / warn / error / fatal |

## TLS mode

| Value | Kya hota hai |
| --- | --- |
| `auto` (default) | certificate ho to HTTPS; Render/Railway jaise HTTPS proxy ke peeche TLS off |
| `on` | HTTPS hi — certificate nahi to `start()` `false`, `lastError()` me wajah |
| `off` | plain HTTP, certificate ho to bhi |

`auto` me proxy detect: `NOVA_BEHIND_PROXY=1`, ya platform khud jo set karta hai —
`RENDER`, `RENDER_EXTERNAL_URL`, `RAILWAY_PUBLIC_DOMAIN`.
`server.setCertificate("cert.pem", "key.pem")` env ko override karta hai.

## Priority

1. code me setter (`server.setPort(3000)`)
2. `NOVA_*` env (`.env` ya platform dashboard)
3. `PORT` (sirf port ke liye — Render/Heroku/Railway)
4. code ka default

## Version

`NOVA_VERSION` framework ke repo `.env` me hai; CMake `project(VERSION)` aur
`nova::Version` usi se aate hain. Aapke project me iski zarurat nahi.

Example: `examples/config_example.cpp`
