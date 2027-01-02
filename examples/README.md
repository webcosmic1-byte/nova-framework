# Nova examples

Chhote chalne wale programs. Build karne ke liye:

```bash
cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
cmake --build build
```

Ya ek hi target:

```bash
cmake --build build --target example_math_example
```

Har file ka target `example_<file name>` hota hai (e.g. `math_example.cpp` ->
`example_math_example`).

## HTTP, API, WebSocket

| File | Kya dikhata hai | Run |
|---|---|---|
| `hello_server.cpp` | HTTP server + router basics | `./build/example_hello_server` |
| `api_server.cpp` | Laravel-jaisa API: JSON responses, Validator, resource routes, middleware | `./build/example_api_server` |
| `websocket_echo.cpp` | WebSocket echo server | `./build/example_websocket_echo` |
| `https_server.cpp` | HTTPS (TLS) server | `./build/example_https_server cert.pem key.pem` |
| `api_client.cpp` | `nova::Http::Client` se API call | `./build/example_api_client http://127.0.0.1:8080` |

## JSON

| File | Kya dikhata hai | Run |
|---|---|---|
| `json_example.cpp` | `nova::Json`: parse, read, change, iterate, dump, errors | `./build/example_json_example` |
| `json_pointer_example.cpp` | `nova::JsonPointer` (RFC 6901): `/users/0/name`, tokens, back, pushBack | `./build/example_json_pointer_example` |
| `json_patch_example.cpp` | `nova::JsonPatch`: diff, apply, mergePatch (RFC 6902 / 7396) | `./build/example_json_patch_example` |
| `json_file_example.cpp` | `nova::JsonFile`: read, write, tryRead, tryWrite | `./build/example_json_file_example` |
| `json_builder_example.cpp` | `nova::JsonBuilder`: object() / array() step by step | `./build/example_json_builder_example` |
| `json_schema_example.cpp` | `nova::JsonSchema`: validate, errors, firstError | `./build/example_json_schema_example` |

## Strings, paths

| File | Kya dikhata hai | Run |
|---|---|---|
| `str_example.cpp` | `nova::Str`: trim, case, replace, slice, encode, split, checks | `./build/example_str_example` |
| `string_builder_example.cpp` | `nova::StringBuilder`: `<<`, append, insert, take | `./build/example_string_builder_example` |
| `string_view_example.cpp` | `nova::StringView`: bina copy view, trim, split, compare | `./build/example_string_view_example` |
| `path_example.cpp` | `nova::Path`: join, normalize, fileName, extension, components | `./build/example_path_example` |
| `wildcard_example.cpp` | `nova::Wildcard`: `*` / `?` glob match | `./build/example_wildcard_example` |
| `slug_example.cpp` | `nova::Slug`: text -> URL slug | `./build/example_slug_example` |

## Files, directories

| File | Kya dikhata hai | Run |
|---|---|---|
| `file_example.cpp` | `nova::File`: open, write, read, lines, seek, append | `./build/example_file_example` |
| `file_system_example.cpp` | `nova::FileSystem`: exists, read/write, copy, rename, list, paths | `./build/example_file_system_example` |
| `directory_example.cpp` | `nova::Directory`: entries, files, subdirectories, create/remove | `./build/example_directory_example` |
| `directory_iterator_example.cpp` | `nova::DirectoryIterator`: hasNext/next, recursive walk | `./build/example_directory_iterator_example` |
| `directory_entry_example.cpp` | `nova::DirectoryEntry`: name, stem, extension, size, status | `./build/example_directory_entry_example` |
| `file_status_example.cpp` | `nova::FileStatus`: type, size, permissions, last write time | `./build/example_file_status_example` |
| `temp_file_example.cpp` | `nova::TempFile`: khud delete hone wali temp file | `./build/example_temp_file_example` |

## Views, templates

| File | Kya dikhata hai | Run |
|---|---|---|
| `template_example.cpp` | `nova::Template`: `{{ }}`, `@if`, `@foreach`, `@include`, helpers | `./build/example_template_example` |
| `view_example.cpp` | `nova::View`: with, share, render, toResponse, `nova::view()` | `./build/example_view_example` |
| `cpp_template_example.cpp` | `nova::CppTemplate`: HTML ke andar `@cpp{ ... }` -> C++ source | `./build/example_cpp_template_example` |

## Baaki modules

| File | Kya dikhata hai | Run |
|---|---|---|
| `math_example.cpp` | `nova::Math`: fluent chaining, rounding, clamp, lerp, stats | `./build/example_math_example` |
| `array_example.cpp` | `nova::Array`: map, filter, sort, pluck, where, groupBy, chunk | `./build/example_array_example` |
| `map_example.cpp` | `nova::Map`: get/set, has, only/except, filter, map, merge | `./build/example_map_example` |
| `config_example.cpp` | `nova::Config`: config files (dot notation), save, `.env` | `./build/example_config_example` |
| `regex_example.cpp` | `nova::Regex`: matches, find + groups, findAll, replace, split | `./build/example_regex_example` |
| `log_example.cpp` | `nova::Log` / `Logger` / sinks, ProgressBar, Spinner, Stopwatch | `./build/example_log_example` |
| `date_example.cpp` | `nova::Date`: components, format, parse, add*, diff | `./build/example_date_example` |
| `uuid_example.cpp` | `nova::Uuid`: v3 / v4 / v5, parse, text forms, compare | `./build/example_uuid_example` |
| `version_example.cpp` | `nova::Version`: parse, bump, compare, ranges | `./build/example_version_example` |
| `test_example.cpp` | `nova::Test`: `NOVA_CHECK*` macros aur `NOVA_TEST_MAIN` | `./build/example_test_example` |
| `random_example.cpp` | `nova::Random`: nextInt, nextDouble, choice, shuffle, sample, token, uuid | `./build/example_random_example` |
| `encoding_example.cpp` | `nova::Base64`, `Hex`, `Url`, `Html`, `Punycode` | `./build/example_encoding_example` |
| `crypto_example.cpp` | `nova::Sha256`, `Hmac`, `Pbkdf2`, `Bcrypt`, `Argon2`, `AesGcm`, `Password` | `./build/example_crypto_example` |
| `thread_example.cpp` | `nova::Thread`, `ThreadPool`, `Mutex`, `Atomic`, `ConditionVariable`, `Semaphore`, `Latch`, `Barrier`, `Once` | `./build/example_thread_example` |
| `result_example.cpp` | `nova::Result` / `nova::Error` | `./build/example_result_example` |
| `formats_example.cpp` | `nova::Csv`, `Ini`, `Toml`, `Yaml`, `Xml`, `HtmlParser`, `Uri`, `QueryString`, `Mime`, `Gzip`, `Zip`, `Tar`, `Protobuf`, `Sql`, `Diff` | `./build/example_formats_example` |
| `time_example.cpp` | `nova::Duration`, `Timer`, `Clock`, `Timezone` | `./build/example_time_example` |
| `memory_example.cpp` | `nova::ArenaAllocator`, `PoolAllocator`, `ObjectPool`, `SmallVector`, `RingBuffer` | `./build/example_memory_example` |
| `serial_example.cpp` | `nova::BinaryWriter`, `MessagePack`, `Cbor`, `Bson` | `./build/example_serial_example` |
| `argv_example.cpp` | `nova::Argv` — command line parsing | `./build/example_argv_example` |
| `game_math_example.cpp` | `nova::Game`: Vec2/Vec3/Vec4, Mat3/Mat4, Quaternion, Transform, AABB/Sphere/Plane/Ray/OBB, Perlin/Simplex noise | `./build/example_game_math_example` |
| `game_engine_example.cpp` | `nova::World` (ECS), `GameLoop`, `Tween`/`Easing`, `CountdownTimer`/`Cooldown`, `SceneNode` | `./build/example_game_engine_example` |
| `game_physics_example.cpp` | `nova::PhysicsWorld` (gravity, bounce, sweep, raycast) + `nova::astar`/`smoothPath` | `./build/example_game_physics_example` |
| `game_input_example.cpp` | `nova::Input` + `nova::InputMap`: keys, mouse, gamepad axis, deadzone, actions | `./build/example_game_input_example` |
| `game_assets_example.cpp` | `nova::AssetManager`: manifest, cache, custom loader, hot reload | `./build/example_game_assets_example` |
| `game_save_example.cpp` | `nova::SaveManager`: JSON + binary save, slots, checksum tamper check | `./build/example_game_save_example` |
| `game_camera_example.cpp` | `nova::Camera2D` (follow, zoom, world<->screen) + `nova::Camera3D` (orbit, ray) | `./build/example_game_camera_example` |
| `game_animation_example.cpp` | `nova::AnimationClip`, `AnimationPlayer`, `blendPoses`, `AnimationStateMachine` | `./build/example_game_animation_example` |
| `game_particles_example.cpp` | `nova::ParticleEmitter`: fountain, smoke, fire, cap, same-seed determinism | `./build/example_game_particles_example` |
| `game_tilemap_example.cpp` | `nova::Tilemap`: layers, solid, world<->tile, `toNavGrid()` + A*, `.tmx` load | `./build/example_game_tilemap_example` |
| `game_sprite_example.cpp` | `nova::Image` / `Sprite` / `SpriteAtlas` / `SpriteAnimation`: flip + tint + scale, `Canvas::blit`, grid + JSON atlas, 4 fps animation, PPM load | `./build/example_game_sprite_example` |
| `game_font_example.cpp` | `nova::BitmapFont`: measure, draw, left/centre/right align, word wrap, custom glyph; `nova::TtfFont` metrics jab `.ttf` ka path do | `./build/example_game_font_example` |
| `game_ui_example.cpp` | `nova::UiContext`: panel + label, button hover/press/click, checkbox, slider drag, text field typing, progress bar, menu — sab software `Canvas` par | `./build/example_game_ui_example` |
| `game_net_example.cpp` | `nova::UdpSocket` loopback (port 0), `nova::ReliableChannel` (in-order delivery + packet loss resend), `nova::SnapshotBuffer` lerp / clamp / extrapolation | `./build/example_game_net_example` |
| `game_eventbus_example.cpp` | `nova::EventBus`: `on`/`once`/`emit`, `off(id)` + `off<Event>()`, `queue` + `dispatchQueued()`, dispatch ke beech listener add, `onAny` debug hook | `./build/example_game_eventbus_example` |
| `game_audio_example.cpp` | `nova::AudioClip` (tone/silence), WAV round trip + `lastError()`, `nova::AudioMixer` volume/pan/loop, 3D `playAt` + listener, sample-rate resample | `./build/example_game_audio_example` |
| `game_renderer_example.cpp` | `nova::Renderer`: line/rect/circle/triangle, clip, `Camera2D` world coords, sprite + bitmap text, 3D z-buffered triangles (nazdeek wala jeetta hai) + 2D HUD upar | `./build/example_game_renderer_example` |
| `game_navmesh_example.cpp` | `nova::NavMesh`: polygons + `build()`, queries, A* + funnel path, L-shape corridor, hole, `fromTilemap()` deewar ke aas-paas | `./build/example_game_navmesh_example` |

## Database

| File | Kya dikhata hai | Run |
|---|---|---|
| `database_example.cpp` | Database core: `Connection` + SQLite (`:memory:`), `exec`/`query`, `?` binding (injection safe), prepared statement reuse, transactions + savepoint, query log + callback | `./build/example_database_example` |
| `database_query_example.cpp` | `nova::QueryBuilder`: `toSql()`/`bindings()` bina DB, `table`/`select`/`where`/`whereIn`/`whereRaw`/`join`/`groupBy`/`having`/`orderBy`/`limit`, `insert`/`insertRows`/`update`/`remove`/`count`/`exists`, injection-safe values; `nova::ConnectionPool`: RAII `PooledConnection`, reuse, reconnect, `closeAll` | `./build/example_database_query_example` |
| `database_migration_example.cpp` | `nova::Schema` schema builder (`create`/`table` alter/`rename`/`dropIfExists`, `Table` column types + modifiers, `toSql()` bina DB) aur `nova::Migrator` (`add`, `migrate`, `rollback`, `reset`, `status`, version table, `up()` throw -> rollback + record nahi) | `./build/example_database_migration_example` |
| `database_orm_example.cpp` | `nova::Model` ORM: `table`/`primaryKey`/`timestamps`/`softDeletes` override, attribute bag + `toJson`, `save`/`find`/`where`/`all`/`count`/`exists`, soft delete + `restore`/`withTrashed`/`onlyTrashed`, `hasOne`/`hasMany`/`belongsTo`/`manyToMany`, eager loading (`loadHasMany`/`loadBelongsTo` + `groupBy`, ek query — query count print hota hai) | `./build/example_database_orm_example` |
| `database_seed_example.cpp` | `nova::Faker` (seedable fake data: word/sentence/name/email/phone/date/uuid), `nova::Factory` (`define` static + generator, `count`, `make`/`create`, `state`/`useState`, `override`, `sequence`), `nova::SeederRunner` (class seeder + lambda, nested `call()`, failing seeder -> `SeederError` me naam) | `./build/example_database_seed_example` |
| `database_drivers_example.cpp` | `PostgresDriver` + `MySqlDriver` (wire protocol, TCP socket): `nova::parseDsn` se `postgres://`/`mysql://` DSN, `DriverFactory::available()` (sqlite/postgres/mysql), `nova::pg::translatePlaceholders` (`?` -> `$n`) + `nova::mysql::bindParams` (escaped literal), band port par connect -> saaf `DbError`; live query sirf `NOVA_EXAMPLE_PG_DSN`/`NOVA_EXAMPLE_MYSQL_DSN` set hone par | `./build/example_database_drivers_example` |

## Try karo

```bash
# terminal 1
./build/example_api_server

# terminal 2
curl http://127.0.0.1:8080/api/users
curl http://127.0.0.1:8080/api/users/7
curl -X POST http://127.0.0.1:8080/api/users \
     -H "Content-Type: application/json" \
     -d '{"name":"nova","email":"a@b.com"}'
```

WebSocket ke liye browser console me:

```js
const ws = new WebSocket("ws://127.0.0.1:8080/ws");
ws.onmessage = (e) => console.log(e.data);
ws.send("hello");
```

Har module ki detail `../docs/` me hai (index: [`../docs/README.md`](../docs/README.md)).

## AI

| File | Kya dikhata hai | Run |
|---|---|---|
| `ai_chat.cpp` | `AiClient`: chat, streaming, tool calling, prompt template, conversation | `./build/example_ai_chat` |
| `ai_media.cpp` | embeddings, speech (STT/TTS), image generation, moderation | `./build/example_ai_media` |
| `ai_local.cpp` | Tensor, matrix ops, tokenizer, vector store, RAG, dataset, neural net | `./build/example_ai_local` |
| `ai_agent.cpp` | agent loop, tool registry, memory, planner, MCP client | `./build/example_ai_agent` |

## Section K — extras

| File | Kya dikhata hai | Run |
|---|---|---|
| `india_kit.cpp` | Money (paise, Indian grouping, words), India validators, Cron, Geo, Captcha | `./build/example_india_kit` |
| `text_kit.cpp` | Trie, LRU, Bloom, Graph, Fuzzy, Unicode, transliteration | `./build/example_text_kit` |
| `system_kit.cpp` | Terminal table/box, progress + task runner, SystemInfo, Process, Telemetry, Tracing | `./build/example_system_kit` |
| `media_kit.cpp` | Image (PNG/BMP/PPM/JPEG), PDF, XLSX | `./build/example_media_kit` |
| `integrations_kit.cpp` | OTP, SMS, Push, Payment signatures, MailTemplate + queue | `./build/example_integrations_kit` |
| `app_kit.cpp` | DI container, plugin registry, DevServer hot reload, Admin panel | `./build/example_app_kit` |

## nova::Live

| File | Kya dikhata hai |
|---|---|
| `live_counter.cpp` | Counter component — property, action, computed, validation, snapshot |
| `live_directives.cpp` | `@live`, `@script`, `@liveStyles`, `@liveScripts` template me |
| `live_server.cpp` | `LiveServer` routes (message / upload / live.js / ws) |
| `live_posts.cpp` | pagination + URL sync + upload + `LiveTest` |
| `live_script.cpp` | `nova::Live::scriptTag()` (client runtime) |

## nova::Dusk (browser testing)

| File | Kya dikhata hai |
|---|---|
| `dusk_driver.cpp` | `WebDriver` — session, navigate, element, type/click |
| `dusk_browser.cpp` | fluent `Browser` — visit, type, click, wait, assert |
| `dusk_dom.cpp` | `DomBrowser` — bina Chrome HTML par assertions |

## nova::Ffmpeg

| File | Kya dikhata hai |
|---|---|
| `ffmpeg_basic.cpp` | `Command` + `Filters`, `probe()`/MediaInfo, progress |
| `ffmpeg_ops.cpp` | ready-made ops — thumbnail, gif, hls, two-pass, concat |

## Section K ke extras

| File | Kya dikhata hai |
|---|---|
| `reflect_demo.cpp` | `NOVA_REFLECT`, toJson/fromJson, get/setField, MessagePack/CBOR, envelope |
| `tick_scheduler.cpp` | `TickScheduler` — 0.5 s spawn, 1 s save, everyFrame, one-shot |
