# <img src="mehttps://nova-site-7tks.onrender.com/assets/logo.png"> nova-framework

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

**Nova is a C++17 utility framework — the boring parts of a C++ project in one small library.**

Math, strings, JSON, files, logging, dates, UUIDs and semantic versions: one CMake library,
one namespace (`nova`), one include style (`#include <nova/...>`). No installer, no setup
script — add it to your build and start using it.

```cpp
#include <nova/Json/Json.hpp>
#include <nova/String/Str.hpp>
#include <nova/Uuid.hpp>
#include <nova/Version.hpp>

#include <iostream>

int main() {
    // JSON: parse, read, dump
    nova::Json cfg = nova::Json::parse(R"({"name": "nova", "port": 8080})");
    std::cout << cfg["name"].asString() << " listens on " << cfg["port"].toInt() << "\n";

    // Strings: fluent and chainable
    std::string text = nova::Str("  Hello, World!  ").trim().toLower().get();

    // UUIDs: v3 (MD5), v4 (random), v5 (SHA-1)
    nova::Uuid id = nova::Uuid::v5(nova::Uuid::dns(), "www.example.com");

    // Semantic versions: parse, compare, bump
    nova::Version v("1.2.3-beta.1");
    std::cout << text << " | " << id << " | " << v.bumpPatch() << "\n";
    return 0;
}
```

Output:

```
nova listens on 8080
hello, world! | 2ed6657d-e927-568b-95e1-2665a8aea6a2 | 1.2.4
```

## Build and test

Needs a C++17 compiler and CMake 3.16+. The first configure downloads
[nlohmann/json](https://github.com/nlohmann/json) v3.11.3 (it is private to the library —
your own code never includes it).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Install (headers + library + CMake package files):

```bash
cmake --install build --config Release --prefix ./install-test
```

## Use Nova in your own project

**CMake FetchContent** — no install needed:

```cmake
include(FetchContent)
FetchContent_Declare(nova
        GIT_REPOSITORY https://github.com/webcosmic1-byte/nova-framework.git
        GIT_TAG        v0.2.2)
FetchContent_MakeAvailable(nova)

add_executable(myapp src/main.cpp)
target_link_libraries(myapp PRIVATE Nova::nova)
```

**Installed package** — after `cmake --install`, point CMake at the prefix:

```cmake
find_package(Nova REQUIRED)          # prefix ko CMAKE_PREFIX_PATH me do
target_link_libraries(myapp PRIVATE Nova::nova)
```

Then in code:

```cpp
#include <nova/Math.hpp>
#include <nova/String/Str.hpp>

int main() {
    double x = nova::Math(10).add(5).multiply(2).sqrt().get();   // 5.477...
    std::string s = nova::Str("  Hello World  ").trim().toLower().get();
    return 0;
}
```

## What is inside

| Header | Class | What it does |
|---|---|---|
| `<nova/Math.hpp>` | `nova::Math` | 203 math methods: 200 fluent + `get`/`set`/`reset` (arithmetic, trig, stats, easing, primes, random) |
| `<nova/String/Str.hpp>` | `nova::Str` | 126 string methods (trim, case, replace, slice, encode, split, checks) |
| `<nova/String/StringBuilder.hpp>` | `nova::StringBuilder` | fast appending into one buffer |
| `<nova/String/StringView.hpp>` | `nova::StringView` | non-owning view (no copy) over a string |
| `<nova/String/Path.hpp>` | `nova::Path` | path join / normalize / fileName / extension |
| `<nova/String/Wildcard.hpp>` | `nova::Wildcard` | glob match with `*` and `?` |
| `<nova/String/Slug.hpp>` | `nova::Slug` | URL slug: `"Hello, World!"` -> `"hello-world"` |
| `<nova/Json/Json.hpp>` | `nova::Json` | JSON value: parse, dump, access, patch, diff (layer over nlohmann) |
| `<nova/Json/JsonPointer.hpp>` | `nova::JsonPointer` | RFC 6901 pointer: `/users/0/name`, back, pushBack |
| `<nova/Json/JsonPatch.hpp>` | `nova::JsonPatch` | RFC 6902 patch + RFC 7396 merge patch (diff / apply / mergePatch) |
| `<nova/Json/JsonFile.hpp>` | `nova::JsonFile` | read / write a JSON file |
| `<nova/Json/JsonBuilder.hpp>` | `nova::JsonBuilder` | fluent builder: `JsonBuilder::object().set("a", 1).build()` |
| `<nova/Json/JsonSchema.hpp>` | `nova::JsonSchema` | JSON Schema check: `validate()`, `errors()`, `check(value, schema)` |
| `<nova/Json/JsonError.hpp>` | `nova::JsonError` | error family: JsonParseError, JsonTypeError, JsonRangeError, ... |
| `<nova/File/File.hpp>` | `nova::File` | file handle: open/read/write/seek/truncate (fstream ka poora use) |
| `<nova/File/FileSystem.hpp>` | `nova::FileSystem` | static helpers: exists, size, copy, rename, list, space, paths (std::filesystem) |
| `<nova/File/Directory.hpp>` | `nova::Directory` | one folder: entries, files, subdirectories, create/remove |
| `<nova/File/DirectoryIterator.hpp>` | `nova::DirectoryIterator` | walk a folder (recursive too) |
| `<nova/File/DirectoryEntry.hpp>` | `nova::DirectoryEntry` | one entry: name, stem, extension, size, status |
| `<nova/File/FileStatus.hpp>` | `nova::FileStatus` | type, size, permissions, last write time |
| `<nova/File/TempFile.hpp>` | `nova::TempFile` | temporary file that removes itself |
| `<nova/File/FileMode.hpp>` | `OpenMode`, `SeekFrom`, `FileType`, `Perm`, `CopyOption` | the small enums / flags |
| `<nova/File/FileError.hpp>` | `nova::FileError` | error family: FileNotFoundError, FileAccessError, ... |
| `<nova/Log.hpp>` | `nova::Log`, `nova::Logger`, `nova::ProgressBar`, `nova::Spinner`, `nova::Stopwatch` | logging: levels, colours, sinks (console/file rotation/memory), patterns, progress bar |
| `<nova/Date.hpp>` | `nova::Date` | date + time: components, weekday, format/parse, addDays/addMonths, start/end of day/month/year, diff |
| `<nova/Uuid.hpp>` | `nova::Uuid` | UUID: v3 (MD5) / v4 (random) / v5 (SHA-1), parse/format, version/variant, nil |
| `<nova/Version.hpp>` | `nova::Version` | semantic version: parse/compare/bump (semver 2.0.0) + library version constants |
| `<nova/Http/Request.hpp>` | `nova::Http::Request` | HTTP request: method, path, query, headers, cookies, JSON/form body, route params, auth |
| `<nova/Http/Response.hpp>` | `nova::Http::Response` | HTTP response: status, headers, cookies, body, `json()`/`html()`/`text()`/`redirect()` factories, `toRaw()` |
| `<nova/Http/Cookie.hpp>` | `nova::Cookie` | cookie: parse/format, Path/Domain/Expires/Max-Age/Secure/HttpOnly/SameSite |
| `<nova/Http/Session.hpp>` | `nova::Session`, `nova::SessionStore` | session data, flash, expiry, JSON serialise, in-memory store |
| `<nova/Http/Router.hpp>` | `nova::Router` | routes, `{id}` params, optional/wildcard segments, middleware, groups, `url()` by name |
| `<nova/Http/Server.hpp>` | `nova::Server` | HTTP/1.1 + HTTPS + WebSocket server: poll() event loop + thread pool (hazaron concurrent connections), `start()` / `startAsync()` / `stop()` |
| `<nova/Http/WebSocket.hpp>` | `nova::WebSocket`, `nova::WebSocketConnection` | RFC 6455 WebSocket: upgrade handshake, text/binary frames, ping/pong, close, fragmentation |
| `<nova/Http/Client.hpp>` | `nova::Http::Client`, `nova::Http::ClientResponse` | HTTP client (Laravel ke `Http` facade jaisa): GET/POST/PUT/PATCH/DELETE, JSON body, token/basic auth, timeout, TLS verify |
| `<nova/Api/Api.hpp>` | `nova::Api` | Laravel-jaisa API layer: JSON response helpers, `Validator` (required/string/email/min/max/in/regex...), `resource()` REST routes, `cors()`/`requireJson()`/`bearerAuth()`/`apiKey()` middleware, `paginated()` |
| `<nova/Http/Http2.hpp>` | `nova::Http2` — HPACK, frames, `ServerSession`, `Client` | HTTP/2 (h2c): HPACK header compression, frame codec, stream multiplexing, flow control, h2c server in `nova::Server`, small client |
| `<nova/Grpc.hpp>` | `nova::Grpc` — `Status`, `Message` framing, `Service`/`Registry`, `Server`, `Client`, `Codec` | gRPC over the HTTP/2 layer: framing, status codes + trailers, service dispatch, client call, protobuf helpers |
| `<nova/Http3.hpp>` | `nova::Http3` — varint, frames, QPACK, `Message`, `Transport`, `Client`/`Server` | HTTP/3 protocol layer: QUIC varints, HTTP/3 frame codec, QPACK (static table + dynamic table), request/response mapping, Alt-Svc, in-memory transport |
| `<nova/Http3/QuicTransport.hpp>` | `nova::Http3::QuicServer`, `QuicClient` | real QUIC transport via picoquic + picotls (TLS 1.3, minicrypto, CMake FetchContent, `NOVA_ENABLE_HTTP3`) |
| `<nova/GraphQL.hpp>` | `nova::GraphQL::Schema`, `Type`, `Parser`, `Executor`, `handle` | GraphQL: schema + resolvers, query parser (variables, fragments, directives), executor (validation, null propagation), HTTP handler |
| `<nova/View/Template.hpp>` | `nova::Template` | Blade-style templates (`views/*.nova`, `.tpl` aur `.html` bhi chalta hai): `{{ }}`, `{!! !!}`, `@if`, `@foreach`, `@for`, `@while`, `@set`, `@include` |
| `<nova/View/View.hpp>` | `nova::View` | template + data: `with()`, `share()`, `render()`, `toResponse()` |
| `<nova/View/CppTemplate.hpp>` | `nova::CppTemplate` | HTML ke andar `@cpp{ ... }` blocks -> C++ source (build ke waqt `nova-tpl` se) |
| `<nova/Array.hpp>` | `nova::Array` | Laravel Collection jaisa list: map, filter, sort, groupBy, pluck, join, chunk, zip, ... |
| `<nova/Map.hpp>` | `nova::Map` | key-value map: get/set/has/merge/filter/map/only/except/flip |
| `<nova/Config.hpp>` | `nova::Config` | config JSON files (dot notation) + `.env` load/env helpers |
| `<nova/Regex.hpp>` | `nova::Regex` | regex wrapper: matches, find, findAll, groups, replace, split |
| `<nova/Test.hpp>` | `nova::Test` | chhote assert macros: `NOVA_CHECK`, `NOVA_CHECK_EQ`, `NOVA_CHECK_THROWS`, `NOVA_TEST_MAIN` |
| `<nova/Random.hpp>` | `nova::Random` | random: OS-entropy seed, `nextInt(1,6)`, `nextDouble`, `bytes`, `hex`, `token`, `choice`, `shuffle`, `sample`, `uuid()` |
| `<nova/Encoding.hpp>` | `nova::Base64`, `Base64Url`, `Hex`, `Url`, `Html`, `Punycode` | encode/decode: Base64 (RFC 4648), hex, URL percent-encoding, HTML escape, Punycode / IDN (`xn--`) |
| `<nova/Crypto.hpp>` | `nova::Sha256`, `Sha1`, `Md5`, `Hmac`, `Pbkdf2`, `Bcrypt`, `Argon2`, `Aes`, `AesCbc`, `AesCtr`, `AesGcm`, `Password`, `Crypto` | hashes, HMAC, PBKDF2, bcrypt + Argon2 password hash, AES (CBC / CTR / GCM), `constantTimeEquals`, `wipe` |
| `<nova/Thread.hpp>` | `nova::Thread`, `ThreadPool`, `Mutex`, `Lock`, `RWLock`, `ReadLock`, `WriteLock`, `ConditionVariable`, `Semaphore`, `Latch`, `Barrier`, `Once`, `Atomic<T>` | concurrency: threads, thread pool with futures, mutex/lock, reader-writer lock, condition variable, semaphore, latch, barrier, once, atomic helpers |
| `<nova/Async.hpp>` | `nova::Future<T>`, `Promise<T>`, `Task`, `EventLoop`, `async`, `whenAll`, `whenAny` | async: future/promise (shared state, `then`, `catchError`), `async()` on a thread, `whenAll`/`whenAny`, cancellable `Task`, single-threaded `EventLoop` with `post` + timers |
| `<nova/Cache.hpp>` | `nova::Cache`, `CacheDriver`, `MemoryCache`, `FileCache` | cache: memory + file drivers, TTL, tags (`flushTag`), `remember`, `increment`/`decrement`, `pull`, `add`, `ttl` |
| `<nova/Events.hpp>` | `nova::EventDispatcher`, `nova::Event` | events/listeners: `listen`, `once`, wildcard `user.*`, `dispatch`, `forget`, `forgetEvent`, `flush`, `listenerCount` |
| `<nova/RateLimiter.hpp>` | `nova::RateLimiter`, `RateLimitResult` | rate limit per key (IP/user): `attempt`, `hit`, `attempts`, `remaining`, `tooManyAttempts`, `availableIn`, `clear` + `Api::rateLimit()` middleware (429 + `Retry-After`) |
| `<nova/Auth.hpp>` | `nova::Jwt`, `JwtError` | JWT (HS256): `create`, `sign`, `verify`, `tryVerify`, `decode`, `decodeHeader`, `refresh` — `exp`/`nbf` check, `alg:none` reject |
| `<nova/Auth.hpp>` (security) | `nova::ApiKey`, `SessionAuth`, `Rbac`/`Gate`, `Csrf`, `Cors`, `SecurityHeaders`, `HtmlSanitizer` | API key middleware, session login/logout/remember-me, roles/permissions/policies, CSRF, full CORS, security headers (CSP/HSTS/...), HTML sanitizer |
| `<nova/Queue.hpp>` | `nova::Queue`, `Job`, `Worker`, `JobRegistry`, `nova::Scheduler` | jobs: in-memory + file driver, delay/retry/failed, worker; cron-like scheduler |
| `<nova/Mail.hpp>` | `nova::Mail::Message`, `MailBuilder`, `SmtpClient`, `Transport`, `nova::Notification` | MIME message + templates + attachments, SMTP client, notifications (mail + custom channels) |
| `<nova/Storage.hpp>` | `nova::Storage::Disk`, `SignedUrl`, `S3Driver`, `ImageInfo`, `storeUpload` | local disk driver, HMAC signed URLs, S3-compatible (SigV4), image info + upload helper |
| `<nova/Ai.hpp>` | `nova::Ai::AiClient`, `EmbeddingsClient`, `SpeechClient`, `ImageGenClient`, `ModerationClient`, `Tensor`, `Matrix`, `BpeTokenizer`, `VectorStore`, `Rag`, `Dataset`, `NeuralNet`, `ToolRegistry`, `Agent`, `McpClient` | AI client (OpenAI/Anthropic/Gemini, streaming, tools), embeddings/speech/image/moderation, local ML (tensor, tokenizer, vector store, RAG, neural net), agent framework + MCP client |
| `<nova/Money.hpp>` | `nova::Money`, `nova::NumberFormat` | paise money type (Indian grouping, words, GST), number formatting (lakh/crore) |
| `<nova/India.hpp>` | `nova::India` | PIN, GSTIN, PAN, IFSC, Aadhaar, mobile, vehicle, UPI validators |
| `<nova/Cron.hpp>` | `nova::Cron` | cron expression parser + next run, business days |
| `<nova/Geo.hpp>` | `nova::Geo` | haversine distance, geohash, bounding box, point-in-polygon |
| `<nova/Captcha.hpp>` | `nova::Captcha` | arithmetic/word captcha + signed token verify |
| `<nova/Structures.hpp>` | `nova::Structures` | Trie, LRU, Bloom filter, Graph, UnionFind, PriorityQueue, Deque |
| `<nova/Fuzzy.hpp>` | `nova::Fuzzy` | Levenshtein, Jaro-Winkler, similarity, best matches |
| `<nova/Unicode.hpp>` | `nova::Unicode` | UTF-8 helpers, case fold, grapheme, display width |
| `<nova/Translit.hpp>` | `nova::Translit` | 8 Indian scripts -> Latin + reverse, slugify |
| `<nova/Terminal.hpp>` | `nova::Terminal` | ANSI colour, Table, Box, Spinner |
| `<nova/Progress.hpp>` | `nova::Progress` | progress bar + parallel task runner |
| `<nova/SystemInfo.hpp>` | `nova::SystemInfo` | OS, CPU, RAM, disk, uptime info |
| `<nova/Process.hpp>` | `nova::Process` | run/spawn child processes, pipes, `which` |
| `<nova/Signals.hpp>` | `nova::Signals` | SIGINT/SIGTERM handlers + shutdown hooks |
| `<nova/Telemetry.hpp>` | `nova::Telemetry` | counters, gauges, histograms, Prometheus text |
| `<nova/Tracing.hpp>` | `nova::Tracing` | request id, spans, timing |
| `<nova/Image.hpp>` | `nova::Image` | PNG/BMP/PPM codecs, resize/crop/thumbnail/blur, JPEG write |
| `<nova/Pdf.hpp>` | `nova::Pdf` | PDF writer + basic text reader |
| `<nova/Xlsx.hpp>` | `nova::Xlsx` | XLSX workbook read/write |
| `<nova/Otp.hpp>` | `nova::Otp` | OTP tokens (HMAC), expiry, attempts, resend throttle |
| `<nova/Sms.hpp>` | `nova::Sms` | SMS client (Twilio-like + generic HTTP) |
| `<nova/Push.hpp>` | `nova::Push` | push notifications (FCM v1, webhook) |
| `<nova/Payment.hpp>` | `nova::Payment` | Razorpay + Stripe orders/payment intents + signature verify |
| `<nova/MailTemplate.hpp>` | `nova::MailTemplate` | email templates + queue job |
| `<nova/Container.hpp>` | `nova::Container` | dependency injection container |
| `<nova/Plugin.hpp>` | `nova::Plugin` | dynamic library plugin registry |
| `<nova/DevServer.hpp>` | `nova::DevServer` | hot reload dev server (file watch + SSE) |
| `<nova/Admin.hpp>` | `nova::Admin` | CRUD admin panel generator from a resource description |
| `<nova/Live.hpp>` | `nova::Live` | Livewire-jaisa reactive components: Component, snapshot+checksum, `@live`, LiveServer, client JS, uploads, pagination, LiveTest |
| `<nova/Dusk.hpp>` | `nova::Dusk` | browser testing (W3C WebDriver): `WebDriver`/`Selector`/`Element`, fluent `Browser` + assertions + waits + page objects + Live helpers, `DomBrowser` (bina Chrome) |
| `<nova/Ffmpeg.hpp>` | `nova::Ffmpeg` | ffmpeg/ffprobe wrapper: fluent `Command` + `Filters`, `probe`/`MediaInfo`, progress + `Job`, ready-made ops (thumbnail, gif, hls, concat, two-pass, …) |
| `<nova/Reflect.hpp>` | `nova::Reflect` | macro-based reflection — `NOVA_REFLECT`, field names, `toJson`/`fromJson` |
| `<nova/Serialize.hpp>` | `nova::Serialize` | struct ↔ Json / MessagePack / CBOR / binary, versioned envelope, `diffFields` |
| `<nova/TickScheduler.hpp>` | `nova::TickScheduler` | game/app tick scheduler — intervals, priority, one-shot, pause, time scale, stats |
| `<nova/Config/Features.hpp>` | `nova::Config` | `NOVA_FEATURE_*` flags + `NOVA_MINIMAL` small-footprint build |
| `<nova/I18n.hpp>` | `nova::I18n`, `nova::Markdown` | translations (catalogs, locale switch, pluralisation), Markdown -> HTML renderer |
| `<nova/Result.hpp>` | `nova::Result<T, E>`, `Result<void, E>`, `Error`, `ResultError` | value ya error — exception-free error handling (std::expected jaisa) |
| `<nova/Format.hpp>` | `nova::Csv`, `Ini`, `Toml`, `Yaml`, `Xml`, `HtmlParser`, `Uri`, `QueryString`, `Mime`, `Gzip`, `Zip`, `Tar`, `Protobuf`, `Sql`, `Diff` | data formats: CSV/INI/TOML/YAML parsers, XML + XPath, HTML + CSS selector, URI + query string, MIME lookup, gzip/zip/tar, protobuf wire, basic SQL parser, text diff/patch/merge |
| `<nova/Database.hpp>` | `nova::Connection`, `SqliteDriver`, `PreparedStatement`, `ResultSet`, `Value`, `QueryLog`, `Driver`, `DbError`, `QueryBuilder`, `QueryRow`, `ConnectionPool`, `PooledConnection`, `Schema`, `Table`, `Column`, `Migration`, `CallbackMigration`, `Migrator`, `MigrationStatus`, `Model`, `Faker`, `Factory`, `Seeder`, `SeederRunner`, `SeederError` | database core: open/exec/query, `?` prepared statements (SQL injection safe), transactions + savepoints, query log + profiling, driver interface + teen drivers — `SqliteDriver` (sqlite3), `PostgresDriver` (`postgres://user:pass@host:port/db`, wire protocol v3 over TCP — startup/auth (cleartext, MD5, SCRAM-SHA-256), simple + extended query (`?` -> `$1..$n`), RowDescription/DataRow, CommandComplete, ErrorResponse, transactions/savepoints, best-effort `lastInsertId` via `LASTVAL()`), `MySqlDriver` (`mysql://user:pass@host:port/db`, handshake v10, `mysql_native_password` + `caching_sha2_password` fast path, COM_QUERY text protocol, escaped-literal `?` binding, OK/ERR/EOF, COM_QUIT); koi libpq/libmysqlclient nahi; **TLS (sslmode)** — OpenSSL (`NOVA_HAS_TLS`) se, cloud DB (Neon/Render/RDS) ke liye `sslmode=require`/`verify-full`, MySQL `ssl-mode=REQUIRED`, `connect_timeout`/`read_timeout`/`write_timeout` DSN params; `Dsn` parser + `PgProtocol`/`MySqlProtocol` helpers public; `Dialect` (sqlite/postgres/mysql) — Schema builder aur Migrator driver ke hisaab se SQL banate hain (types, `AUTOINCREMENT`/`BIGSERIAL`/`AUTO_INCREMENT`, `datetime('now')`/`CURRENT_TIMESTAMP`/`NOW()`, identifier quote, `information_schema`/`sqlite_master` catalog queries); `QueryBuilder` (Laravel jaisa — `table`/`select`/`where`/`whereIn`/`whereRaw`/`join`/`groupBy`/`having`/`orderBy`/`limit`, `insert`/`update`/`remove`/`count`/`exists`, `toSql()` + `bindings()` bina DB); `ConnectionPool` (lazy open, RAII `PooledConnection`, reconnect, max size, `closeAll`); `Schema` schema builder (`create`/`table`/`drop`/`dropIfExists`/`hasTable`/`hasColumn`/`rename`, `Table` blueprint — `increments`/`integer`/`bigInteger`/`string`/`text`/`boolean`/`floatType`/`doubleType`/`decimal`/`timestamp`/`datetime`/`json`/`blob`, modifiers `nullable`/`defaultTo`/`unique`/`primary`/`index`/`autoIncrement`/`references`/`onDelete`, table-level `primary`/`unique`/`index`/`foreign`, `toSql()` bina DB); `Migration` + `Migrator` (`add`, `migrate`, `rollback`, `reset`, `status`, `pendingCount`/`appliedCount`, `migrations` version table with name/batch/ran_at, har migration apne transaction me); `Model` ORM (`table`/`primaryKey`/`timestamps`/`softDeletes` override, attribute bag `set`/`get`/`fill`/`toJson`/`isDirty`/`isNew`, `save`/`find`/`all`/`where`/`query`/`remove`/`destroy`/`count`/`exists`, soft deletes `restore`/`trashed`/`withTrashed`/`onlyTrashed`, relations `hasOne`/`hasMany`/`belongsTo`/`manyToMany`, eager loading `loadHasMany`/`loadHasOne`/`loadBelongsTo` + `groupBy` — ek query, N+1 nahi); `Faker` (seedable fake data — word/sentence/paragraph, name/email/phone, integer/decimal/boolean, pick, date/dateTime, uuid); `Factory` (table ka fake-row blueprint — `define` static ya generator, `count`, `make`/`makeOne` DB ke bina, `create`/`createOne` INSERT + id wapas, `override`, named `state`/`useState`, `sequence`, seed se deterministic); `Seeder` + `SeederRunner` (`add` lambda/subclass/`addShared`, `run()` registration order me, `run(name)`, nested `call()` + loop check, throw -> `SeederError` me seeder ka naam, `list`/`count`/`has`/`ran`) — `docs/database.md` |
| `<nova/Time.hpp>` | `nova::Duration`, `Timer`, `Clock`, `Timezone` | time: durations, stopwatch, system/mock clock, timezone (fixed / local / IANA tzdata) |
| `<nova/Memory.hpp>` | `nova::ArenaAllocator`, `PoolAllocator`, `ObjectPool<T>`, `SmallVector<T,N>`, `RingBuffer<T>` | memory: bump arena, fixed-size pool, object pool, inline small vector, ring buffer |
| `<nova/Serial.hpp>` | `nova::BinaryWriter`, `BinaryReader`, `MessagePack`, `Cbor`, `Bson` | serialization: binary format + MessagePack / CBOR / BSON <-> `Json` |
| `<nova/Argv.hpp>` | `nova::Argv` | command line arguments parser (`--flag`, `--key=value`, `-k value`, positional) |
| `<nova/File/FileWatcher.hpp>` | `nova::FileWatcher` | polling based file change detection (Created / Modified / Deleted) |
| `<nova/Game.hpp>` | `nova::Vec2`, `Vec3`, `Vec4`, `Mat3`, `Mat4`, `Quaternion`, `Transform`, `AABB`, `Sphere`, `Plane`, `Ray`, `OBB`, `PerlinNoise`, `SimplexNoise` | game math: vectors, 2D/3D matrices, quaternion + slerp, transform (T*R*S), collision shapes (SAT OBB), Perlin/Simplex noise + fbm |
| `<nova/Game.hpp>` | `nova::World`, `Entity`, `GameLoop`, `Easing`, `Tween`/`TweenVec2`/`TweenVec3`, `CountdownTimer`, `Cooldown`, `SceneNode` | game engine core: ECS (entity + component + system), fixed-timestep loop with alpha, tween + 23 easings, timer/cooldown, scene graph with JSON save/load |
| `<nova/Game.hpp>` | `nova::PhysicsWorld`, `Body`, `Contact`, `SweepHit`, `Physics::*`, `NavGrid`, `PathResult`, `PathOptions` | 2D physics: circle/AABB bodies, gravity, impulse resolution, swept collision, raycast; pathfinding: A* / Dijkstra / BFS on a tile grid, line of sight, path smoothing |
| `<nova/Game.hpp>` | `nova::Input`, `Key`, `MouseButton`, `GamepadButton`, `GamepadAxis`, `InputMap`, `Binding`, `AssetManager`, `AssetHandle<T>` | input system: keyboard/mouse/gamepad state, actions + bindings, deadzone, typed text; asset manager: load, cache, manifest, ref-counted handles, hot reload, custom loaders |
| `<nova/Game.hpp>` | `nova::SaveManager`, `SaveInfo` | save game: JSON + binary saves, slots, CRC32 checksum, list/info/remove/clear, safe slot names |
| `<nova/Game.hpp>` | `nova::Camera2D`, `Camera3D` | cameras: 2D pan/zoom/rotate + follow + bounds, 3D lookAt/perspective + orbit + follow, `worldToScreen`/`screenToWorld`/`screenToRay` |
| `<nova/Game.hpp>` | `nova::KeyframeTrack<T>`, `AnimationClip`, `AnimationPose`, `AnimationPlayer`, `AnimationStateMachine` | animation: float/Vec3 keyframe tracks, clips, pose blending, clip player, state machine with transitions + blend |
| `<nova/Game.hpp>` | `nova::Particle`, `EmitterConfig`, `ParticleEmitter` | particles: rate + burst spawn, lifetime/speed/spread, gravity, size + colour/alpha over life, rotation, fixed max cap, deterministic seed |
| `<nova/Game.hpp>` | `nova::Tilemap` | tilemap: named tile layers, solid collision grid, world<->tile coordinates, `toNavGrid()` for pathfinding, Tiled `.tmx` loader (csv / `<tile>` data, objectgroup collision, `collides` property) |
| `<nova/Game.hpp>` | `nova::Rgba`, `SpriteRect`, `Image`, `Sprite`, `Canvas`, `SpriteAtlas`, `SpriteAnimation` | sprites: RGBA8 image buffer (`pixel`/`setPixel`/`fill`/`subImage`, binary PPM), sprite region + flip/tint/origin/scale, software canvas (`blit`, `fillRect`, source-over alpha, edge clipping), named atlas regions (grid + JSON), frame animation (fps, loop, play/stop/restart, finished) |
| `<nova/Game.hpp>` | `nova::BitmapFont`, `TtfFont` | font: built-in 8x8 ASCII bitmap font (`glyph`, `measureText`, `drawText` + left/centre/right align, `drawTextWrapped`, newline), TTF metrics only (`head`/`hhea`/`hmtx`/`cmap` format 4/`maxp` — unitsPerEm, ascender/descender/lineGap, advance widths, glyph index, pixel-size helpers, `lastError()`) |
| `<nova/Game.hpp>` | `nova::UiContext`, `UiId`, `UiRect`, `UiTheme`, `UiAlign` | immediate-mode UI on a software `Canvas`: `beginFrame(input, canvas, dt)` / `endFrame()`, widget ids (FNV-1a hash), hot/active/focus tracking, `label`, `button` (clicked this frame, enabled/disabled), `checkbox`, `slider` (drag + clamp), `textField` (focus, typing, backspace, Enter/Escape), `progressBar` / health bar, `panel`, `menu` (vertical list), dark + light `UiTheme` |
| `<nova/Game.hpp>` | `nova::NetAddress`, `UdpSocket`, `ReliableChannel`, `ReliableConfig`, `Snapshot`, `SnapshotEntity`, `SnapshotBuffer` | game networking: `NetAddress` (`toString`/`parse`/`localhost`/`any`), `UdpSocket` (POSIX + Winsock, `bind(0)` = OS port, non-blocking `recvFrom`, `sendTo`, `lastError`), `ReliableChannel` (sequence + ack bitfield + timeout resend + duplicate/out-of-order handling, window, transport callback so it tests without sockets), `Snapshot` (tick/time + entities, binary `toBytes`/`fromBytes`), `SnapshotBuffer` (`add`, `sample(time)` lerp, clamp + velocity extrapolation with limit, `sampleEntity`) |
| `<nova/Game.hpp>` | `nova::AudioClip` (`Sound`), `AudioLoader`, `AudioMixer`, `AudioVoice`, `AudioListener` | software audio: float PCM clip (mono/stereo), WAV decode (8-bit unsigned + 16/24/32-bit signed, mono + stereo) + 16-bit `writeWav`, `lastError()`, mixer voices (`play`/`stop`/`stopAll`, volume, equal-power pan, loop, finished voices free), `mix()` into an interleaved stereo buffer, sample-rate resampling (linear), 3D `playAt` + listener (linear distance attenuation, pan from right vector, `update3D()`) |
| `<nova/Game.hpp>` | `nova::EventBus` | typed game event bus: `on<Event>`/`once<Event>`/`off(id)`/`off<Event>()`/`emit<Event>` (immediate) + `queue`/`dispatchQueued` (deferred, FIFO), `listenerCount`/`hasListeners`/`totalListeners`/`queuedCount`/`clear`, snapshot-based dispatch (add/remove listener inside a handler is safe), `onAny` debug hook; `nova::EventDispatcher` se alag, saath coexist karta hai |
| `<nova/Game.hpp>` | `nova::Renderer`, `RenderTarget`, `CanvasTarget`, `RenderStats` | software renderer on a `nova::Canvas`: `clear`, clip rect, `drawLine`/`drawRect`/`fillRect`, `drawCircle`/`fillCircle`, filled `drawTriangle`, `drawSprite` (flip/tint/alpha/scale), `drawText` (bitmap font, align), `Camera2D` world-coordinate mode, z-buffered 3D flat triangles (`begin3D`/`drawTriangle3D`/`end3D`, behind-camera reject, depth test), `RenderStats` (`triangles`/`pixels`/`drawCalls`), `RenderTarget` interface so an SDL/OpenGL backend can plug in |
| `<nova/Game.hpp>` | `nova::NavMesh` | navmesh: convex polygons (`addPolygon`), `build()` shared-edge neighbour links, `findPolygon`/`contains`/`closestPoint`, `findPath` = A* over the polygon graph + funnel string pulling, `fromTilemap()` (one quad per walkable tile, optional layer name) |

## .env (version + defaults)

Repo ka `.env` sirf is framework ke build/tests ke liye hai — aapke project me iski zarurat nahi.
Nova har value **process env** se padhta hai, isliye aapke paas 3 tarike hain:

- apne project ki root me `.env` rakho (`NOVA_PORT=3000`) aur `main()` ke shuru me `nova::Config::loadEnv(".env");`
- ya OS / shell me set karo (`export NOVA_PORT=3000`)
- ya platform ke dashboard me daalo (Render → Environment → `NOVA_PORT`, `NOVA_TLS_MODE` ...)

Template: repo root ka `.env.example` apne project me `.env` naam se copy karo (Laravel jaisa),
phir jo key nahi chahiye hata do — jo set nahi karte uske liye code ka default chalta hai.
FetchContent wala project framework ke repo ka `.env` kabhi nahi padhta, sirf aapka env.
`NOVA_PORT` na ho to platform ka standard `PORT` (Render/Heroku/Railway khud dete hain) utha liya jaata hai.

| Key | Default | Kahan lagta hai |
| --- | --- | --- |
| `NOVA_VERSION` | `0.2.2` | CMake `project(VERSION)`, `nova::Version` |
| `NOVA_HOST` | `127.0.0.1` | `Server` host |
| `NOVA_PORT` | `8080` | `Server` port (`NOVA_PORT` na ho to platform ka `PORT`, phir 8080) |
| `NOVA_SERVER_HEADER` | `nova` | `Server:` header |
| `NOVA_BACKLOG` | `1024` | listen backlog |
| `NOVA_TIMEOUT` | `30` | idle connection timeout (seconds) |
| `NOVA_MAX_BODY` | `8388608` | max request body (bytes) |
| `NOVA_THREADS` | `0` | `Server` + `ThreadPool` worker threads (0 = auto) |
| `NOVA_MAX_CONNECTIONS` | `4096` | `Server` max connections |
| `NOVA_TLS_MODE` | `auto` | `auto` = cert ho to HTTPS, HTTPS proxy ke peeche HTTP · `on` = HTTPS hi · `off` = plain HTTP |
| `NOVA_TLS_CERT`, `NOVA_TLS_KEY` | khali | `Server` TLS cert / key file |
| `NOVA_BEHIND_PROXY` | khali | `1` = HTTPS pehle se upar hai (Render/Railway khud detect hote hain) |
| `NOVA_SESSION_LIFETIME` | `1800` | `Session` lifetime (seconds) |
| `NOVA_CLIENT_TIMEOUT` | `10` | `Http::Client` read timeout (seconds) |
| `NOVA_CLIENT_CONNECT_TIMEOUT` | `10` | `Http::Client` connect timeout (seconds) |
| `NOVA_LOG_LEVEL` | `info` | `Log` level (`trace`/`debug`/`info`/`warn`/`error`/`fatal`) |

## Folder layout

```
include/nova/          public headers   ->  #include <nova/Math.hpp>
src/                   implementations (built into the `nova` library)
tests/                 self-check programs (one executable per file, run by CTest)
examples/              chhote chalne wale programs (cmake -DNOVA_BUILD_EXAMPLES=ON)
docs/                  guides: har module ka page (index: docs/README.md)
cmake/                 CMake package config (NovaConfig.cmake.in) + nova_add_views() (NovaViews.cmake)
tools/                 nova-tpl (HTML @cpp blocks -> .cpp compiler)
```

Code style: repo root me `.clang-format` hai (`clang-format -i <file>` chalao).

## HTTPS, WebSocket aur hazaaron connections

```cpp
#include <nova/Http/Server.hpp>
#include <nova/Http/WebSocket.hpp>

nova::Server server(router);
server.setPort(8443)
      .setThreads(8)            // worker threads
      .setMaxConnections(10000) // ek saath itne connections
      .setCertificate("cert.pem", "key.pem");   // HTTPS (TLS)

server.onWebSocket("/chat", [](nova::WebSocketConnection& ws, const nova::Http::Request& req) {
    ws.onMessage = [&ws](const nova::WebSocketMessage& msg) {
        ws.sendText("echo: " + msg.data);
    };
    ws.sendText("welcome!");
});

server.startAsync();   // address() ab "https://..." deta hai
```

Server ek poll()-based event loop + thread pool chalata hai, isliye hazaron connections
ek saath khule reh sakte hain (default 4096, `setMaxConnections()` se badlo).

## API banao aur API call karo (Laravel jaisa)

```cpp
#include <nova/Api/Api.hpp>
#include <nova/Http/Client.hpp>

// ---- server side: API banana ----
nova::Router router;
router.use("cors", nova::Api::cors());          // Access-Control-Allow-* headers
router.use("json", nova::Api::requireJson());   // POST/PUT/PATCH JSON hi -> warna 415

router.post("/api/users", [](const nova::Http::Request& req, nova::Http::Response& res) {
    const nova::Json body = req.json();
    const nova::Api::Validator v = nova::Api::Validator::make(body, {
        {"name", "required|string|min:3|max:50"},
        {"email", "required|email"},
    });
    if (v.fails()) { res = nova::Api::validationError(v.errors()); return; }   // 422 JSON
    res = nova::Api::created(v.validated(), "User created");                 // 201 JSON
}).middleware(std::vector<std::string>{"cors", "json"});

// RESTful resource routes (index / show / store / update / destroy)
nova::Api::resource(router, "/api/users", {indexFn, showFn, storeFn, updateFn, destroyFn}, "users");

// ---- client side: API use karna ----
nova::Http::Client api("https://api.example.com");
api.withToken("my-token").timeout(5);

const nova::Http::ClientResponse res = api.get("/users/42", {{"page", "2"}});
if (res.ok()) {
    nova::Json user = res.json();
}
api.post("/users", {{"name", "nova"}});
```

Validator ke rules: `required`, `nullable`, `string`, `integer`, `numeric`, `boolean`, `array`,
`min:N`, `max:N`, `size:N`, `between:A,B`, `in:a,b,c`, `email`, `regex:<pattern>` (aur bhi `|` se jod sakte ho).
Response envelope: `{"success": true, "message": ..., "data": ...}` aur error me `{"success": false, "message": ..., "errors": {...}}`.

## Requirements

- C++17 compiler (GCC 9+, Clang 10+, MSVC 2019+)
- CMake 3.16+
- Network on the first configure only, to fetch nlohmann/json v3.11.3 and cpp-httplib v0.20.1
- OpenSSL (libssl-dev / openssl-devel) — sirf HTTPS (TLS) ke liye; `-DNOVA_ENABLE_TLS=OFF` se band kar sakte ho.
  OpenSSL, nlohmann/json aur cpp-httplib teeno library ke andar hi rehte hain: public headers me unka koi include nahi aata,
  user ko unka include path ya link nahi milta (teeno PRIVATE hain).

## License

MIT — see [LICENSE](LICENSE).
