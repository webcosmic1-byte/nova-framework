# Nova Roadmap

Chhota version — poori list `nova-framework-roadmap.txt` me hai.

## Ho gaya
- **Database Postgres + MySQL drivers** (`nova::PostgresDriver` — wire protocol v3 TCP par: startup, cleartext/MD5/SCRAM-SHA-256 auth, simple + extended query (`?` -> `$1..$n`), RowDescription/DataRow, CommandComplete, ErrorResponse, transactions + savepoints, best-effort `LASTVAL()`; `nova::MySqlDriver` — handshake v10, `mysql_native_password` + `caching_sha2_password` fast path, COM_QUERY text protocol, escaped-literal `?` binding, OK/ERR/EOF, COM_QUIT; `DriverFactory` ab `{"sqlite","postgres","mysql"}`, `Connection::openPostgres`/`openMySql`; koi libpq/libmysqlclient nahi, TLS support nahi) — `docs/database.md`
- **Database Seeder + Factory** (`nova::Faker` — seedable fake data; `nova::Factory` — `define`/`state`/`sequence`/`override`, `make()`/`create()` + id; `nova::Seeder` + `nova::SeederRunner` — registration order me run, nested `call()`, `SeederError` me fail hue seeder ka naam) — `docs/database.md`
- **Database ORM / Model** (`nova::Model` — table mapping, attribute bag, `save`/`find`/`all`/`where`/`remove`/`destroy`/`count`/`exists`, soft deletes + `restore`/`withTrashed`/`onlyTrashed`, relations `hasOne`/`hasMany`/`belongsTo`/`manyToMany`, eager loading `loadHasMany`/`loadHasOne`/`loadBelongsTo` + `groupBy` — ek query, N+1 nahi) — `docs/database.md`
- **Database core** (SQLite driver, prepared statements, transactions, query log) — `docs/database.md`
- **Database Schema builder + Migrations** (`Schema::create`/`table`/`drop`/`dropIfExists`/`hasTable`/`hasColumn`/`rename` + `Table` blueprint column types & modifiers, `toSql()` bina DB; `Migration` base + `Migrator` — `add`/`migrate`/`rollback`/`reset`/`status`, `migrations` version table with batch + `ran_at`, har migration apne transaction me) — `docs/database.md`
- **Database QueryBuilder + ConnectionPool** (Laravel jaisa builder — `?` bindings only, `toSql()`/`bindings()`, insert/update/delete/count/exists; pool with RAII `PooledConnection`, lazy open, reconnect, `closeAll`) — `docs/database.md`
- Core: Json, String, Math, Date, Uuid, Version, Log, Array, Map, Config, Regex, Test
- File, Http (server/client/router/websocket/TLS), Api layer, View
- **Crypto + Encoding + Random**
- **Threading + ThreadPool + Result**
- **Format** (CSV, INI, TOML, YAML, XML, HTML, URI, QueryString, MIME, gzip/zip/tar, protobuf, SQL parser, Diff)
- **Time** (Duration, Timer, Clock, Timezone)
- **Memory** (Arena, Pool, ObjectPool, SmallVector, RingBuffer)
- **Serial** (BinaryWriter/Reader, MessagePack, CBOR, BSON)
- **Game math** (Vec2/Vec3/Vec4, Mat3, Mat4, Quaternion, Transform, AABB/Sphere/Plane/Ray/OBB, Perlin/Simplex noise) — `docs/game.md`
- **Game engine core** (ECS `World`/`Entity`, `GameLoop`, `Easing` + `Tween`, `CountdownTimer`/`Cooldown`, `SceneNode` scene graph + JSON save/load) — `docs/engine.md`
- **Game physics + pathfinding** (2D bodies, collision + swept collision, raycast; `NavGrid` + A* / Dijkstra / BFS + path smoothing) — `docs/physics.md`, `docs/pathfinding.md`
- **Game input + assets** (`Input` + `InputMap` actions/bindings/deadzone; `AssetManager` load/cache/manifest/hot reload) — `docs/input.md`, `docs/assets.md`
- **Save game** (`SaveManager`: JSON + binary saves, slots, CRC32 checksum) — `docs/savegame.md`
- **Camera + animation** (`Camera2D`/`Camera3D` view/projection, world<->screen, orbit, follow; keyframe tracks, clips, player, state machine with blend) — `docs/camera.md`, `docs/animation.md`
- **Particles + tilemap** (`ParticleEmitter` rate/burst spawn, gravity, size + colour over life, cap, seed; `Tilemap` layers, solid grid, world<->tile, `toNavGrid()`, Tiled `.tmx` loader) — `docs/particles.md`, `docs/tilemap.md`
- **Sprite + font** (`Image` RGBA8 buffer + PPM, `Sprite` flip/tint/origin/scale, `Canvas` software blit + clipping, `SpriteAtlas` grid + JSON regions, `SpriteAnimation` fps/loop; `BitmapFont` 8x8 ASCII text + align + wrap, `TtfFont` metrics only — `head`/`hhea`/`hmtx`/`cmap` format 4/`maxp`) — `docs/sprite.md`, `docs/font.md`
- **Game UI + networking** (`UiContext` immediate-mode widgets `Canvas` par — label/button/checkbox/slider/textField/progressBar/panel/menu + hot/active/focus + theme; `UdpSocket`, `ReliableChannel` (seq + ack bitfield + resend), `Snapshot` + `SnapshotBuffer` interpolation) — `docs/ui.md`, `docs/net.md`
- **Game event bus + audio** (`EventBus`: typed events, `on`/`once`/`off`/`emit`, queued `dispatchQueued()`, snapshot dispatch, `onAny`; `AudioClip`/`Sound` float PCM, `AudioLoader` WAV decode 8/16/24/32-bit + 16-bit encode, `AudioMixer` voices + equal-power pan + loop + sample-rate resample, 3D `playAt` + listener attenuation/pan) — `docs/eventbus.md`, `docs/audio.md`
- **Game renderer + navmesh** (`Renderer` software 2D + 3D — line/rect/circle/triangle, clip, `Camera2D` world coords, sprite + bitmap text, z-buffered flat 3D triangles, `RenderStats`, `RenderTarget` backend interface; `NavMesh` convex polygons + `build()` neighbour links, `findPolygon`/`contains`/`closestPoint`, A* + funnel `findPath()`, `fromTilemap()`) — `docs/renderer.md`, `docs/navmesh.md`
- **Section C: auth & security** (`nova::ApiKey` multi-key middleware, `SessionAuth` login/logout + remember-me cookie, `Rbac` roles/permissions + gates, `Csrf` token + middleware, full `Cors`, `SecurityHeaders` (CSP/HSTS/...), `HtmlSanitizer`) — `docs/auth.md`
- **Section C: queue + scheduler** (`nova::Queue` in-memory + file drivers, `Job` delay/retry/failed store, `Worker`, `JobRegistry`; `nova::Scheduler` every-minute/hourly/daily/weekly + cron-like) — `docs/queue.md`
- **Section C: mail + notifications** (`nova::Mail::Message` RFC 5322 MIME builder, `MailBuilder` + template bodies, `SmtpClient` (AUTH LOGIN/PLAIN), `Transport` (log/sendmail), `nova::Notification` channels) — `docs/mail.md`
- **Section C: file storage** (`nova::Storage::Disk` local driver, HMAC `SignedUrl`, `S3Driver` (SigV4 signing + presigned URLs), `ImageInfo`, `storeUpload`) — `docs/storage.md`
- **Section C: HTTP upgrade** (middleware pipeline + `Router::use/useAfter/group`, regex + optional route params, named routes + route cache, `MultipartForm` upload parsing, chunked/SSE streaming, ETag/Last-Modified 304 cache, content negotiation, gzip middleware, graceful shutdown + signals, `Client` retry/timeout/proxy/cookie jar/multipart/download, `Bench`) — `docs/http.md`
- **Section C: API layer** (`Api::openApi()` OpenAPI 3.0 JSON from routes, `Resource` transformer, `Paginator`, API versioning (prefix + header), `Webhook` sign/verify/deliver/retry, Validator upgrade (dot notation, wildcards, custom messages, file/image, unique callback), error envelope + codes) — `docs/api.md`
- **Section C: HTTP/3 QUIC transport** (picoquic + picotls, `Http3::QuicServer`/`QuicClient`, `NOVA_ENABLE_HTTP3`) — `docs/http3.md`
- **Section C: HTTP/3 protocol layer** (QUIC varints, HTTP/3 frames, QPACK, request/response mapping, Alt-Svc, in-memory transport; real QUIC transport abhi baaki) — `docs/http3.md`
- **Section C: gRPC** (framing, status codes, service registry + server over HTTP/2, client, protobuf codec helpers) — `docs/grpc.md`
- **Section C: HTTP/2** (HPACK + frame codec + h2c server in the existing Server + client) — `docs/http.md`
- **Section C: GraphQL** (`nova::GraphQL::Schema` + parser + executor + HTTP handler) — `docs/graphql.md`
- **Section C: i18n + Markdown** (`nova::I18n` catalogs, locale switch, pluralisation, `Accept-Language` detect; `nova::Markdown::render`) — `docs/i18n.md`

- **Section F: AI client** (`AiClient` + `AiConfig`: OpenAI-compatible chat/completions/models, Anthropic + Gemini providers, SSE streaming, tool calling, retry/timeout/rate limit/token usage, `PromptTemplate`, `Conversation`) — `docs/ai-client.md`
- **Section F: media/data API clients** (`EmbeddingsClient`, `SpeechClient` STT+TTS, `ImageGenClient`, `ModerationClient`) — `docs/ai-media.md`
- **Section F: local AI/ML** (`Tensor`, `Matrix`, `BpeTokenizer`, `VectorStore`, `EmbeddingStore`+`Rag`, `Dataset`, `NeuralNet`, optional `OnnxModel`) — `docs/ai-local.md`
- **Section F: agent framework + MCP** (`ToolRegistry`, `Memory`, `Planner`, `Agent`, `McpClient` with memory/stdio/HTTP transports) — `docs/ai-agent.md`

- **Section K: Indian/utility layer** (`Money` paise + `NumberFormat`, `India` validators, `Cron` + business days, `Geo`, `Captcha`) — `docs/money.md`, `docs/india.md`, `docs/cron.md`, `docs/geo.md`, `docs/captcha.md`
- **Section K: data structures + text** (`Trie`, `LruCache`, `BloomFilter`, `Graph`, `UnionFind`, `PriorityQueue`, `Fuzzy`, `Unicode`, `Translit` 8 scripts) — `docs/structures.md`, `docs/fuzzy.md`, `docs/unicode.md`, `docs/translit.md`
- **Section K: system + terminal** (`Terminal` table/box/colour, `Progress` + `TaskRunner`, `SystemInfo`, `Process`, `Signals`, `Telemetry`, `Tracing`) — `docs/terminal.md`, `docs/progress.md`, `docs/systeminfo.md`, `docs/process.md`, `docs/signals.md`, `docs/telemetry.md`, `docs/tracing.md`
- **Section K: media + documents** (`Image` PNG/BMP/PPM + JPEG write, `Pdf` writer + reader, `Xlsx` read/write) — `docs/image.md`, `docs/pdf.md`, `docs/xlsx.md`
- **Section K: integrations** (`Otp`, `Sms`, `Push`, `Payment` Razorpay/Stripe, `MailTemplate`) — `docs/otp.md`, `docs/sms.md`, `docs/push.md`, `docs/payment.md`, `docs/mailtemplate.md`
- **Section K: app infra** (`Container` DI, `Plugin` registry, `DevServer` hot reload, `Admin` CRUD generator) — `docs/container.md`, `docs/plugin.md`, `docs/devserver.md`, `docs/admin.md`

- **nova::Live (Livewire-jaisa, roadmap se bahar)** — `Component` (properties, hooks, actions, computed, validation, events, snapshot + HMAC checksum), `@live/@this/@entangle/@script/@assets/@teleport/@persist/@island/@liveStyles/@liveScripts` directives, `LiveServer` (`/live/message`, `/live/upload`, `/live/live.js`, `/live/ws`, CSRF, rate limit, HTML diff), client runtime `resources/live.js` (morph, `$wire`, `wire:*`), uploads, pagination, URL sync, lazy, authorise gates, `LiveTest` — `docs/live-core.md`, `docs/live-directives.md`, `docs/live-transport.md`, `docs/live-client.md`, `docs/live-extras.md`

- **nova::Dusk (Dusk/Panther jaisa, roadmap se bahar)** — W3C WebDriver client (`WebDriver`, `Selector`, `Element`), fluent `Browser` (26 assertions, waits, page objects, failure screenshots, Live helpers), aur `DomBrowser` (bina Chrome, CI me chalne wala HTML mode) — `docs/dusk-webdriver.md`, `docs/dusk-browser.md`, `docs/dusk-dom.md`

- **nova::Ffmpeg (ffmpeg wrapper, roadmap se bahar)** — fluent `Command` + `Filters` builder, `probe()` → `MediaInfo`, progress parsing + async `Job`, aur 21 ready-made ops (transcode, thumbnail, gif, hls, concat, two-pass, watermark, subtitles, loudnorm, …) — `docs/ffmpeg-core.md`, `docs/ffmpeg-ops.md`

- **Section K ke bache hue** — `nova::Reflect` (NOVA_REFLECT macro) + `nova::Serialize` (Json/MessagePack/CBOR/binary, envelope), `nova::TickScheduler`, `NOVA_FEATURE_*` + `NOVA_MINIMAL` small-footprint build, Dockerfile + devcontainer, emscripten/android-ndk toolchains, CI artifacts — `docs/reflect.md`, `docs/serialize-struct.md`, `docs/tick-scheduler.md`, `docs/embedded.md`, `docs/docker.md`, `docs/wasm.md`, `docs/mobile.md`, `docs/ci.md`

## Aage
- nova CLI (`nova new`, `nova serve`, `nova make:*`, `nova test`, `nova doctor`)
- Desktop app (SDL3 window/event loop, dialogs, UI toolkit, packaging)
- Testing & quality (mocks, fuzz, benchmark, coverage, CI matrix, clang-tidy)
- Docs website, getting-started tutorial, cookbook, API reference
