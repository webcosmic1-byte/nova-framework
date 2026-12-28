# Config (config files + .env, dot notation)

Header: `#include <nova/Config.hpp>`

```cpp
#include <nova/Config.hpp>

nova::Config cfg;
cfg.loadDirectory("config");          // config/*.json -> "app", "db" sections
cfg.get("app.name");                  // "Nova"
cfg.getInt("app.port", 8080);
cfg.set("app.debug", true);

nova::Config::loadEnv(".env");        // KEY=VALUE lines -> process env
nova::Config::env("APP_NAME", "nova");
```

## Load / save

| Method | Kya karta hai |
|---|---|
| `loadFile(path, section="")` | ek JSON file (optional section ke andar) |
| `loadDirectory(dir)` | har `.json` file ek section (`app.json` -> `app.*`) |
| `loadText(jsonText, section="")` | string se |
| `save(path)` | file me likho |
| `Config::fromFile(path)` / `fromText(text)` | seedha Config |
| `clear()`, `merge(other)` | saaf / milao |

## Dot notation

`has(key)`, `get(key, default)`, `getString`, `getInt`, `getDouble`, `getBool`,
`getArray(key)` (`std::vector<Json>`), `section(name)`, `set(key, value)` (bool),
`remove(key)`, `all()`, `keys()`, `size()`, `isEmpty()`.

```cpp
cfg.get("db.host");          // nested key
cfg.set("db.port", 5432);
cfg.section("db");           // nested object copy
```

## .env

```cpp
auto env = nova::Config::parseEnv(text);   // std::map<string, string>
nova::Config::loadEnv(".env");             // file -> process env
nova::Config::env("KEY", "default");
nova::Config::envInt("PORT", 8080);
nova::Config::envDouble("RATE", 0.5);
nova::Config::envBool("DEBUG", false);
nova::Config::hasEnv("KEY");
nova::Config::setEnv("KEY", "value");
nova::Config::unsetEnv("KEY");
```

Khali value (`KEY=`) ka matlab "set nahi hai" hai — `Config::setEnv` use unset kar deta hai,
Windows aur POSIX dono par same.

Example file: `examples/config_example.cpp`

## NOVA_* defaults (.env.example)

Repo root ka `.env.example` apne project me `.env` naam se copy karo, phir
`nova::Config::loadEnv(".env")` call karo — `Server`, `Session`, `Http::Client`,
`ThreadPool` aur `Log` ke defaults env se lag jaate hain. Poori list, TLS mode aur
priority order: [env.md](env.md).
