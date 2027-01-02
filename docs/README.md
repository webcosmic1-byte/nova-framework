# Nova docs

Nova ka poora reference yahan hai. Har page ek topic par hai:

| File | Kya hai |
|---|---|
| [http.md](http.md) | HTTP server, Router, Request, Response, Cookie, Session |
| [https.md](https.md) | HTTPS (TLS) — certificate, server config, security defaults |
| [websocket.md](websocket.md) | WebSocket server — handshake, frames, limits, protocol errors |
| [api.md](api.md) | Laravel-jaisa API layer — JSON responses, Validator, resource routes, middleware |
| [graphql.md](graphql.md) | `nova::GraphQL` — schema, query parser, executor, HTTP handler |
| [grpc.md](grpc.md) | `nova::Grpc` — framing, status codes, service registry, server over HTTP/2, client |
| [http3.md](http3.md) | `nova::Http3` — QUIC varints, HTTP/3 frames, QPACK, request/response mapping, transport interface |
| [client.md](client.md) | `nova::Http::Client` — bahar ki API ko call karna |
| [ai-client.md](ai-client.md) | `nova::Ai::AiClient` — OpenAI/Anthropic/Gemini, SSE streaming, tool calling, retry + usage, `PromptTemplate`, `Conversation` |
| [ai-media.md](ai-media.md) | `nova::Ai` — `EmbeddingsClient`, `SpeechClient` (STT/TTS), `ImageGenClient`, `ModerationClient` |
| [ai-local.md](ai-local.md) | `nova::Ai` local ML — `Tensor`, `Matrix`, `BpeTokenizer`, `VectorStore`, `Rag`, `Dataset`, `NeuralNet`, `OnnxModel` |
| [ai-agent.md](ai-agent.md) | `nova::Ai` — `ToolRegistry`, `Memory`, `Planner`, `Agent`, `McpClient` (MCP / JSON-RPC 2.0) |
| [view.md](view.md) | `nova::Template` (Blade-style), `nova::View`, `nova::CppTemplate` |
| [json.md](json.md) | `nova::Json` + JsonPointer, JsonPatch, JsonFile, JsonBuilder, JsonSchema, errors |
| [files.md](files.md) | `nova::File`, FileSystem, Directory, DirectoryIterator, DirectoryEntry, FileStatus, TempFile |
| [strings.md](strings.md) | `nova::Str`, `nova::StringBuilder`, `nova::StringView` |
| [paths.md](paths.md) | `nova::Path`, `nova::Wildcard`, `nova::Slug` |
| [math.md](math.md) | `nova::Math` — 200 fluent math methods |
| [date.md](date.md) | `nova::Date` — date + time, format/parse, arithmetic, diff |
| [uuid.md](uuid.md) | `nova::Uuid` — v3 / v4 / v5, parse, format |
| [version.md](version.md) | `nova::Version` — semantic version (semver 2.0.0) |
| [log.md](log.md) | `nova::Log`, `nova::Logger`, sinks, ProgressBar, Spinner, Stopwatch |
| [array.md](array.md) | `nova::Array` — Laravel Collection jaisa list |
| [map.md](map.md) | `nova::Map` — key-value map |
| [config.md](config.md) | `nova::Config` — config JSON files + `.env`, dot notation |
| [env.md](env.md) | `.env.example` template + saare `NOVA_*` defaults, TLS mode |
| [regex.md](regex.md) | `nova::Regex` — match, groups, find, replace, split |
| [testing.md](testing.md) | `nova::Test` — `NOVA_CHECK*` macros aur `NOVA_TEST_MAIN` |
| [random.md](random.md) | `nova::Random` — OS entropy, ranges, choice, shuffle, token, uuid |
| [encoding.md](encoding.md) | `nova::Base64`, `Base64Url`, `Hex`, `Url`, `Html`, `Punycode` |
| [crypto.md](crypto.md) | `nova::Sha256` / `Sha1` / `Md5`, `Hmac`, `Pbkdf2`, `Bcrypt`, `Argon2`, `Aes*`, `Password`, `Crypto` |
| [thread.md](thread.md) | `nova::Thread`, `ThreadPool`, `Mutex`/`Lock`, `RWLock`, `ConditionVariable`, `Semaphore`, `Latch`, `Barrier`, `Once`, `Atomic<T>` |
| [async.md](async.md) | `nova::Future<T>`, `Promise<T>`, `Task`, `EventLoop`, `async`, `whenAll`, `whenAny` |
| [cache.md](cache.md) | `nova::Cache` — memory/file driver, TTL, tags, `remember`, counters |
| [events.md](events.md) | `nova::EventDispatcher` — listen, once, wildcard, dispatch |
| [ratelimiter.md](ratelimiter.md) | `nova::RateLimiter` — per-key rate limit + `Api::rateLimit()` middleware |
| [jwt.md](jwt.md) | `nova::Jwt` — JWT (HS256) create, verify, refresh |
| [auth.md](auth.md) | API key, session auth (login/logout/remember), RBAC + gates, CSRF, CORS, security headers, HTML sanitizer |
| [queue.md](queue.md) | `nova::Queue` — in-memory/file jobs, delay, retry, failed jobs, worker; `nova::Scheduler` — cron-like schedules |
| [mail.md](mail.md) | `nova::Mail` — Message/MailBuilder, SMTP client, templates, attachments; `nova::Notification` channels |
| [storage.md](storage.md) | `nova::Storage` — local disk, signed URLs, S3-compatible driver (SigV4), upload/image helpers |
| [i18n.md](i18n.md) | `nova::I18n` (catalogs, locale switch, pluralisation) + `nova::Markdown::render` |
| [result.md](result.md) | `nova::Result<T, E>`, `Result<void, E>`, `nova::Error`, `ResultError` |
| [formats.md](formats.md) | `nova::Csv`, `Ini`, `Toml`, `Yaml`, `Xml`, `HtmlParser`, `Uri`, `QueryString`, `Mime`, `Gzip`, `Zip`, `Tar`, `Protobuf`, `Sql`, `Diff` |
| [database.md](database.md) | Database — `nova::Connection`, `SqliteDriver`, `PreparedStatement` (`?` binding), transactions + savepoints, `QueryLog`, `ResultSet`, `Value`, `Driver` interface + `SqliteDriver`/`PostgresDriver`/`MySqlDriver` (Postgres wire protocol v3: startup, cleartext/MD5/SCRAM-SHA-256 auth, simple + extended query, `?` -> `$n`; MySQL handshake v10, native + caching_sha2 fast-path auth, COM_QUERY text protocol, escaped-literal binding; koi libpq/libmysqlclient nahi, TLS unsupported), `Dsn` parser, `QueryBuilder` (SQL builder, `?` bindings only), `ConnectionPool` (RAII `PooledConnection`, reconnect), `Schema` builder (`Table` blueprint — column types + modifiers, alter/add/drop/rename column, `toSql()`), `Migration` + `Migrator` (migrate/rollback/reset/status, `migrations` version table, per-migration transaction), `Model` ORM (table mapping, save/find/delete, soft deletes, relations hasOne/hasMany/belongsTo/manyToMany, eager loading ek query me), `Faker` (seedable fake data), `Factory` (define/state/sequence + `make`/`create`), `Seeder` + `SeederRunner` (register + order me run, nested `call()`, `SeederError`) |
| [time.md](time.md) | `nova::Duration`, `Timer`, `Clock`, `Timezone` |
| [memory.md](memory.md) | `nova::ArenaAllocator`, `PoolAllocator`, `ObjectPool`, `SmallVector`, `RingBuffer` |
| [serialization.md](serialization.md) | `nova::BinaryWriter` / `BinaryReader`, `MessagePack`, `Cbor`, `Bson` |
| [argv.md](argv.md) | `nova::Argv` — command line parser |
| [filewatcher.md](filewatcher.md) | `nova::FileWatcher` — polling based file change events |
| [game.md](game.md) | `nova::Vec2`/`Vec3`/`Vec4`, `Mat3`, `Mat4`, `Quaternion`, `Transform`, `AABB`/`Sphere`/`Plane`/`Ray`/`OBB`, `PerlinNoise`/`SimplexNoise` |
| [engine.md](engine.md) | `nova::World`/`Entity` (ECS), `GameLoop`, `Tween`/`Easing`, `CountdownTimer`/`Cooldown`, `SceneNode` |
| [physics.md](physics.md) | `nova::PhysicsWorld`, `Body`, `Contact`, `SweepHit`, `Physics::*` — gravity, collision, swept collision, raycast |
| [pathfinding.md](pathfinding.md) | `nova::NavGrid`, `astar`, `dijkstra`, `bfs`, `lineOfSight`, `smoothPath`, `reachable` |
| [input.md](input.md) | `nova::Input` (keys, mouse, gamepad, text), `InputMap` + `Binding` (actions, bindings, deadzone) |
| [assets.md](assets.md) | `nova::AssetManager`, `AssetHandle<T>` — load, cache, manifest, hot reload, custom loaders |
| [savegame.md](savegame.md) | `nova::SaveManager`, `SaveInfo` — JSON + binary saves, slots, CRC32 checksum |
| [camera.md](camera.md) | `nova::Camera2D`, `Camera3D` — view/projection, world<->screen, orbit, follow, bounds |
| [animation.md](animation.md) | `nova::KeyframeTrack<T>`, `AnimationClip`, `AnimationPose`, `AnimationPlayer`, `AnimationStateMachine`, `blendPoses` |
| [particles.md](particles.md) | `nova::Particle`, `EmitterConfig`, `ParticleEmitter` — spawn rate + burst, gravity, size/colour over life, cap, seed |
| [tilemap.md](tilemap.md) | `nova::Tilemap` — layers, solid grid, world<->tile, `toNavGrid()`, Tiled `.tmx` loader |
| [sprite.md](sprite.md) | `nova::Image`, `Sprite`, `Canvas`, `SpriteAtlas`, `SpriteAnimation` — RGBA8 pixels, flip/tint/origin/scale, `blit` + clipping, atlas (grid + JSON), fps animation |
| [font.md](font.md) | `nova::BitmapFont`, `TtfFont` — 8x8 bitmap text (measure, align, wrap) aur TTF metrics (unitsPerEm, advance, cmap format 4, line height) |
| [ui.md](ui.md) | `nova::UiContext` — immediate-mode UI `Canvas` par: `label`, `button`, `checkbox`, `slider`, `textField`, `progressBar`, `panel`, `menu`, hot/active/focus, `UiTheme`, `UiRect` |
| [net.md](net.md) | `nova::NetAddress`, `UdpSocket`, `ReliableChannel` (seq + ack bitfield + resend), `Snapshot` + `SnapshotBuffer` interpolation — UDP socket, reliable-ordered channel, snapshot lerp |
| [eventbus.md](eventbus.md) | `nova::EventBus` — typed game events: `on`/`once`/`off`/`emit`, queued `dispatchQueued()`, dispatch ke beech listener add/remove, `onAny` debug hook |
| [audio.md](audio.md) | `nova::AudioClip` (`Sound`), `AudioLoader` (WAV decode 8/16/24/32-bit + 16-bit encode), `AudioMixer` — voices, equal-power pan, loop, sample-rate resample, 3D `playAt` + `update3D()` |
| [renderer.md](renderer.md) | `nova::Renderer`, `RenderTarget`, `CanvasTarget`, `RenderStats` — 2D primitives + sprites + text + clip + `Camera2D` + z-buffered 3D triangles, sab `Canvas` par |
| [navmesh.md](navmesh.md) | `nova::NavMesh` — convex polygons, neighbour links, `findPolygon`/`contains`/`closestPoint`, A* + funnel `findPath()`, `fromTilemap()` |

Sabse pehle [README](../README.md) padho: build, install aur "use in your own project".

Examples: [`../examples/`](../examples) — har module ke chhote chalne wale programs
(`math_example`, `json_example`, `file_example`, `view_example`, ... — poori list
[examples/README.md](../examples/README.md) me hai).
| [money.md](money.md) | `nova::Money` + `NumberFormat` — paise money type, Indian grouping, words, GST |
| [india.md](india.md) | `nova::India` — PIN, GSTIN, PAN, IFSC, Aadhaar, mobile, vehicle, UPI validators |
| [cron.md](cron.md) | `nova::Cron` — cron expression parser + next run, business days |
| [geo.md](geo.md) | `nova::Geo` — haversine, geohash, bounding box, point-in-polygon |
| [captcha.md](captcha.md) | `nova::Captcha` — arithmetic/word challenge + signed token |
| [structures.md](structures.md) | `nova::Structures` — Trie, LRU, Bloom, Graph, UnionFind, PriorityQueue |
| [fuzzy.md](fuzzy.md) | `nova::Fuzzy` — Levenshtein, Jaro-Winkler, best matches |
| [unicode.md](unicode.md) | `nova::Unicode` — UTF-8 helpers, case fold, graphemes, width |
| [translit.md](translit.md) | `nova::Translit` — Indian scripts -> Latin, slugify |
| [terminal.md](terminal.md) | `nova::Terminal` — ANSI colour, Table, Box, Spinner |
| [progress.md](progress.md) | `nova::Progress` — progress bar + parallel task runner |
| [systeminfo.md](systeminfo.md) | `nova::SystemInfo` — OS, CPU, RAM, disk info |
| [process.md](process.md) | `nova::Process` — run/spawn processes, pipes, which |
| [signals.md](signals.md) | `nova::Signals` — signal handlers + shutdown hooks |
| [telemetry.md](telemetry.md) | `nova::Telemetry` — counters, gauges, histograms, Prometheus |
| [tracing.md](tracing.md) | `nova::Tracing` — request ids, spans, timing |
| [image.md](image.md) | `nova::Image` — PNG/BMP/PPM codecs, resize/crop/blur, JPEG write |
| [pdf.md](pdf.md) | `nova::Pdf` — PDF writer + basic text reader |
| [xlsx.md](xlsx.md) | `nova::Xlsx` — XLSX workbook read/write |
| [otp.md](otp.md) | `nova::Otp` — OTP tokens, expiry, attempts, resend throttle |
| [sms.md](sms.md) | `nova::Sms` — SMS client (Twilio-like + generic HTTP) |
| [push.md](push.md) | `nova::Push` — push notifications (FCM v1, webhook) |
| [payment.md](payment.md) | `nova::Payment` — Razorpay + Stripe + signature verification |
| [mailtemplate.md](mailtemplate.md) | `nova::MailTemplate` — email templates + queue job |
| [container.md](container.md) | `nova::Container` — dependency injection container |
| [plugin.md](plugin.md) | `nova::Plugin` — dynamic library plugin registry |
| [devserver.md](devserver.md) | `nova::DevServer` — hot reload dev server (SSE) |
| [admin.md](admin.md) | `nova::Admin` — CRUD admin panel generator |
| [live-core.md](live-core.md) | `nova::Live` core — Component, properties, hooks, actions, validation, snapshot + checksum |
| [live-directives.md](live-directives.md) | `@live`, `@this`, `@entangle`, `@script`, `@assets`, `@teleport`, `@persist`, `@island`, `@liveStyles`, `@liveScripts` |
| [live-transport.md](live-transport.md) | `LiveServer` — /live/message, /live/upload, /live/live.js, /live/ws, CSRF, rate limit, HTML diff |
| [live-client.md](live-client.md) | browser runtime — `window.Live`, `$wire`, `wire:*` directives, morph, transport |
| [live-extras.md](live-extras.md) | uploads, pagination, URL sync, lazy components, authorise gates, `LiveTest` |
| [dusk-webdriver.md](dusk-webdriver.md) | `nova::Dusk` protocol layer — `WebDriver`, `Selector`, `Element` (W3C WebDriver) |
| [dusk-browser.md](dusk-browser.md) | fluent `Browser` — assertions, waits, page objects, Live helpers, screenshots |
| [dusk-dom.md](dusk-dom.md) | `DomBrowser` — bina Chrome, static HTML par Dusk assertions |
| [ffmpeg-core.md](ffmpeg-core.md) | `nova::Ffmpeg` core — `Command`, `Filters`, `probe`/`MediaInfo`, progress, `Job` |
| [ffmpeg-ops.md](ffmpeg-ops.md) | ready-made ffmpeg ops — thumbnail, gif, hls, concat, two-pass, watermark, … |
| [reflect.md](reflect.md) | `nova::Reflect` — `NOVA_REFLECT` macro, field names, get/set |
| [serialize-struct.md](serialize-struct.md) | `nova::Serialize` — struct ↔ Json / MessagePack / CBOR / binary |
| [tick-scheduler.md](tick-scheduler.md) | `nova::TickScheduler` — game/app tick scheduler |
| [embedded.md](embedded.md) | small-footprint build — `NOVA_FEATURE_*` + `NOVA_MINIMAL` |
| [docker.md](docker.md) | Docker image + devcontainer/Codespaces |
| [wasm.md](wasm.md) | WebAssembly (Emscripten) target |
| [mobile.md](mobile.md) | Android NDK / iOS build notes |
| [ci.md](ci.md) | CI + release workflows |
