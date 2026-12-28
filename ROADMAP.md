# Nova Roadmap

Chhota version — poori list `nova-framework-roadmap.txt` me hai.

## Ho gaya
- Core: Json, String, Math, Date, Uuid, Version, Log, Array, Map, Config, Regex, Test
- File, Http (server/client/router/websocket/TLS), Api layer, View
- **Crypto + Encoding + Random**
- **Threading + ThreadPool + Result**
- **Format** (CSV, INI, TOML, YAML, XML, HTML, URI, QueryString, MIME, gzip/zip/tar, protobuf, SQL parser, Diff)
- **Time** (Duration, Timer, Clock, Timezone)
- **Memory** (Arena, Pool, ObjectPool, SmallVector, RingBuffer)
- **Serial** (BinaryWriter/Reader, MessagePack, CBOR, BSON)
- **Game math** (Vec2/Vec3/Vec4, Mat3, Mat4, Quaternion, Transform, AABB/Sphere/Plane/Ray/OBB, Perlin/Simplex noise) — `docs/game.md`

## Aage
- Game: ECS, scene graph, game loop, physics, pathfinding, renderer
- Database (SQLite/Postgres/MySQL) + Query Builder + Migrations + ORM
- Auth (JWT, sessions, RBAC), Rate limiter, CSRF
- Cache, Queue/Jobs, Events, Scheduler, Mail
- HTTP upgrade (streaming, SSE, multipart upload, middleware pipeline)
- OpenAPI, pagination, API resources, webhooks
- nova CLI (`nova new`, `nova serve`, `nova make:*`, `nova test`, `nova doctor`)
- Game: ECS, scene graph, physics, pathfinder, renderer
- AI client (OpenAI-compatible + streaming)
- i18n, Markdown renderer
