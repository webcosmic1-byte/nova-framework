# Changelog

Nova ke badlav yahan likhe jaate hain (Keep a Changelog format).

## [Unreleased]

### Fixed (Windows CI — ReflectTest build + FfmpegCoreTest toString)

- **CMakeLists.txt**: MSVC ke liye `target_compile_options(nova PUBLIC /Zc:preprocessor)` add kiya.
  Purana (traditional) preprocessor `NOVA_REFLECT` ke variadic for-each (EVAL/MAP_NEXT wala) ko galat
  expand karta tha — `tests/Reflect/ReflectTest.cpp` Windows par `error C2143: missing ')' before ','`
  ke saath fail hua. Conformant preprocessor (VS2019 16.5+) usi macro ko theek chalata hai.
  PUBLIC hai taaki tests aur library consumers ko bhi flag mile.
- **tests/Ffmpeg/FfmpegCoreTest.cpp**: `Command::toString()` wala check ab platform-aware hai —
  Windows par `nova::Process::joinCommand` double quotes lagata hai (`-i "my video.mp4"`),
  Linux/macOS par single quotes. Pehle sirf POSIX wali line thi, isliye Windows par 1 check fail hota tha.

### Added (Section K ke bache hue — reflection, struct serialization, tick scheduler, small-footprint config, build infra)

- **Reflection** (`docs/reflect.md`): `NOVA_REFLECT(Type, (int, id), (std::string, name), ...)` macro (C++17 me
  bhi chalta hai), `NOVA_REFLECT_NS(ns, Type, ...)`, `NOVA_ENUM_NAMES(Enum, A, B)` — `nova::Reflect::fields<T>()`,
  `fieldNames()`, `hasField()`, `getField/setField`, `toJson/fromJson`, `isReflectable<T>`.
- **Struct serialization** (`docs/serialize-struct.md`): `nova::Serialize::toJson/fromJson/toJsonString/fromJsonString`,
  **MessagePack / CBOR / binary** round-trips, versioned envelope (`toEnvelope`/`fromEnvelope`), `diffFields`,
  `NOVA_SERIALIZABLE` alias.
- **Tick scheduler** (`docs/tick-scheduler.md`): `nova::TickScheduler` — `every/after/everyFrame/add`,
  priority order, pause/resume/remove (callback ke andar bhi safe), `tick(dt)`/`advance()`, `setMaxDelta`,
  `setMaxStepsPerTick`, `setTimeScale`, missed/failed stats, `attach(GameLoop&)`.
- **Small-footprint config** (`docs/embedded.md`): `include/nova/Config/Features.hpp` (15 `NOVA_FEATURE_*` flags),
  CMake `NOVA_MINIMAL` option (HTTP3/TLS/ONNXRUNTIME force-off + `NOVA_FEATURE_*` defs).
- **Build infra**: `Dockerfile` (multi-stage, non-root runtime), `.dockerignore`,
  `.devcontainer/devcontainer.json` (Codespaces), `cmake/toolchains/emscripten.cmake` (WebAssembly) aur
  `android-ndk.cmake` (mobile), CI me `actions/upload-artifact@v4` step + `workflow_dispatch` — docs
  `docker.md`, `wasm.md`, `mobile.md`, `ci.md`.
- Naye tests: `ReflectTest` 164, `TickSchedulerTest` 172.

### Added (nova::Ffmpeg — ffmpeg/ffprobe wrapper, roadmap se bahar)

- **Core** (`docs/ffmpeg-core.md`): `nova::Ffmpeg::Command` — fluent argv builder (input/output/format/
  videoCodec/audioCodec/crf/preset/bitrate/resolution/fps/pixelFormat/videoFilter/audioFilter/
  filterComplex/map/metadata/noVideo/noAudio/overwrite/start/duration/frames/threads/movflagsFaststart/
  progress/quiet/arg), `argv()/toString()/run()/run(onProgress)`; `Filters` (scale/crop/fps/format/
  hflip/vflip/rotate/trim/volume/loudnorm/atempo/fade/overlay/drawtext/subtitles/add);
  `FfmpegError` (exit code + stderr tail); `Runner` seam (default = `nova::Process::run`);
  progress parsing (`out_time_ms`/`out_time_us`, `fps`, `speed`, `progress=end`);
  `probe()` → `MediaInfo` (streams, fps, tags, `video()/audio()/describe()`); `Job` (async start/wait/cancel).
- **Ops** (`docs/ffmpeg-ops.md`): `transcode(TranscodeOptions)`, `toMp4`, `thumbnail`, `extractFrame`,
  `toGif`, `extractAudio`, `stripAudio`, `stripVideo`, `resize`, `compress`, `trim`, `speed`,
  `loudnorm`, `watermark`, `burnSubtitles`, `hls`, `writeConcatList`/`concat`, `mergeAudioVideo`,
  `twoPassFirst`/`twoPassSecond`/`twoPass`.
- Naye tests: `FfmpegCoreTest` 277, `FfmpegOpsTest` 246 (sab offline — fake runner + argv assertions).

### Added (nova::Dusk — browser testing, Dusk/Panther jaisa)

- **WebDriver protocol client** (`docs/dusk-webdriver.md`): `nova::Dusk::WebDriver` — W3C WebDriver over
  `nova::Http::Client` (session, navigate/url/title/source, back/forward/refresh, screenshot, element(s),
  execute/sync, cookies, window handles, timeouts, W3C actions for hover, retry on connection error);
  `Selector` (css/xpath/id/name/className/tag/linkText/data/text/any); `Element`
  (click/clear/type/submit/select/attach/hover/scrollIntoView + text/attribute/property/value/tagName/
  isDisplayed/isEnabled/isSelected); W3C error → `DuskError(message, errorCode)`.
- **Browser** (`docs/dusk-browser.md`): fluent `Browser` + `BrowserOptions` (chrome/headless/window
  size/args/timeouts/screenshot dir), navigation, interaction, ~26 Dusk assertions
  (`assertSee/assertSeeText/assertDontSee/assertTitle/assertPathIs/assertQueryStringHas/assertVisible/
  assertChecked/assertSelected/assertInputValue/assertAttribute/assertHasClass/assertEnabled/
  assertSourceHas/assertScript/assertSeeInOrder/...`), waits (`waitFor/waitForText/waitForLink/
  waitUntilMissing/waitUntil/pause`), failure par screenshot + page source save (`AssertionFailed`),
  page objects (`Page`), aur nova::Live helpers (`assertLiveComponent`, `assertLiveSnapshotValid`,
  `liveCall`, `liveSet`, `liveText`).
- **DomBrowser** (`docs/dusk-dom.md`): bina Chrome/ChromeDriver wala mode — `nova::Format::HtmlParser`
  par CSS-subset engine (tag/#id/.class/[attr]/descendant/child/comma/nth-child), `load/registerPage/
  visit`, `fill/check/uncheck/select/click/submit`, wahi Dusk assertions — CI me browser tests chal sakte hain.
- Naye tests: `DuskWebDriverTest` 248, `DuskBrowserTest` 206, `DuskDomTest` 188 (sab offline —
  fake WebDriver HTTP server ya in-memory HTML).

### Added (nova::Live — Livewire-jaisa reactive components)

- **Core** (`docs/live-core.md`): `nova::Live::Component` — JSON-typed properties (locked / url-synced),
  lifecycle hooks (`mount/hydrate/dehydrate/updating/updated/rendering/rendered/render`), actions
  (`addAction`), computed properties (cached), validation (16 rules + Laravel-style messages, error bag),
  events (`dispatch/dispatchLocal/listen`), children/nesting, redirect, **snapshot + HMAC-SHA256
  checksum** (tamper reject), `LiveRegistry`, `encodeSnapshot/decodeSnapshot`, `renderComponentHtml`,
  `handleUpdate(snapshot, updates, calls, outSnapshot, registry)`.
- **Template directives** (`docs/live-directives.md`): `@live('name', [...])` / `@livewire`, `@this`,
  `@entangle`, `@script…@endscript`, `@assets…@endassets`, `@teleport`, `@persist`, `@island`,
  `@liveStyles`, `@liveScripts` — with per-page dedupe and `wire:*` passthrough.
- **Transport** (`docs/live-transport.md`): `nova::Live::LiveServer` — `POST /live/message`,
  `POST /live/upload`, `GET /live/live.js`, WebSocket `/live/ws`, CSRF, upload dir + max size (413),
  in-memory rate limit (429), error envelopes, plus `nova::Live::diffHtml` (server-side HTML diff,
  `effects.diff` jab chhota ho).
- **Client runtime** (`docs/live-client.md`): `resources/live.js` (vanilla ES2020, no deps) —
  `window.Live`, `$wire` proxy, saare `wire:*` directives + modifiers, WebSocket + fetch fallback,
  batching, apna DOM morph (focus/scroll preserve, `wire:key`, `wire:ignore`), hooks, `Live.directive/magic`;
  `nova::Live::script()/scriptTag()/scriptUrl()` se serve hota hai.
- **Extras** (`docs/live-extras.md`): file uploads (`TemporaryUpload`, `validateUpload`, `store`,
  `cleanup`, `handleUploaded`), pagination (`WithPagination`, `links()`), URL/query-string sync
  (`UrlBindings`, `applyQueryString`, `queryString`), lazy components (`renderLazy`), authorisation
  gates (`Authorize`), aur fluent **`LiveTest`** (`set/call/assertSet/assertSee/assertDispatched/
  assertHasErrors/assertRedirect/assertPropertyLocked/assertForbidden`).
- Naye tests: `LiveCoreTest` 303, `LiveDirectivesTest` 95, `LiveTransportTest` 180, `LiveAssetsTest` 39,
  `LiveExtrasTest` 183, aur `tests/js/live.test.mjs` (node, 102 checks).

### Fixed (bug report 2027-01-02 — 7 findings)

- **Json/JsonRef (high)** — `JsonRef` ab `shared_ptr<Impl>` + path rakhta hai (pehle
  `void* node` raw pointer tha). Array realloc/insert ke baad ya owner Json destroy hone
  par bhi ref valid rehta hai; gayab hui value padhne par `JsonRangeError` (pehle UB).
  `Json::impl` ab `shared_ptr<Impl>`. Public API wahi.
- **Storage/Upload (high)** — `sanitiseFilename()` me 100-char cap `size_t` underflow
  karta tha jab extension >= 100 chars ho; ab budget truncated extension se banta hai,
  result har haal me <= 100 chars.
- **Http/Server (protocol)** — HTTP/1.1 keep-alive ab asli hai: 1.1 par default on,
  `Connection: close` par band, 1.0 par sirf explicit `Connection: keep-alive` se; kept
  connection par `Connection: keep-alive` + `Keep-Alive: timeout, max` headers; pipelined
  bytes wahi connection par process hote hain; `setKeepAlive(bool)`,
  `setKeepAliveMaxRequests(n)` (default 100), `setKeepAliveTimeout(s)` (default 5).
  Streaming/SSE, parse errors, rejectRequest, WebSocket upgrade aur h2 path pehle jaise
  close karte hain.
- **Http/Http2 (protocol)** — outbound flow control enforce: connection + per-stream send
  window, `SETTINGS_INITIAL_WINDOW_SIZE` delta sab open streams par, peer ka
  `SETTINGS_MAX_FRAME_SIZE`, body queue + `WINDOW_UPDATE` par flush. `WINDOW_UPDATE`
  increment 0 -> PROTOCOL_ERROR (GOAWAY / RST_STREAM), overflow -> FLOW_CONTROL_ERROR.
- **Format/Markdown (security)** — link/image URL scheme allow-list (`http`, `https`,
  `mailto`, `tel` + relative); `javascript:`/`data:`/`vbscript:` blocked (entity/percent/
  control-char obfuscation ke baad bhi). Blocked link par sirf label text. Naya
  `Markdown::Options::allowUnsafeUrls` (default false).
- **String/Str** — `toSnakeCase`/`toKebabCase`/`toCamelCase` ab acronym boundary todte
  hain: `HTTPServer` -> `http_server`, `XMLHttpRequest` -> `xml_http_request`.
- **Http/Server (docs)** — `threadCount()` ka minimum 4 threads aur `NOVA_THREADS=0` ka
  matlab docs me likha.
- Naye tests: `Bugfix4CoreTest`, `KeepAliveTest`, `Http2FlowControlTest`, `MarkdownLinkTest`.

### Changed (.nova GitHub language stats)

- `.gitattributes`: `*.nova linguist-language=Blade -linguist-detectable` — Blade sirf
  highlighting ke liye, language bar me "Blade" nahi dikhega. GitHub ke bar me "Nova"
  tabhi aa sakta hai jab github/linguist me language add ho (unknown language name
  GitHub ignore karta hai) — PR ke steps `tools/linguist/README.md` me.

### Added (VS Code extension + grammar for .nova templates)

- **`tools/vscode-nova/`** — chhoti VS Code extension: language id `nova` (`.nova`),
  TextMate grammar (`syntaxes/nova.tmLanguage.json`, scope `text.html.nova`) jo HTML ko
  built-in grammar se aur `{{ }}`, `{!! !!}`, `{{-- --}}`, `@directive(...)` ko apne
  rules se highlight karta hai; `language-configuration.json` (block comment
  `{{-- --}}`, brackets/auto-close, if/foreach indent rules) aur 15 snippets.
  Install steps `tools/vscode-nova/README.md` me.
- `.vscode/settings.json` ab `*.nova` ko `nova` language map karta hai.

### Added (.nova templates ka colour — GitHub + editor)

- **`.gitattributes`**: `*.nova linguist-language=Blade` — GitHub ka Linguist `.nova`
  extension nahi jaanta tha, isliye `.nova` files plain text (bina colour) dikhti thi.
  Ab Blade ki tarah highlight hoti hain (syntax hamare template engine jaisa hi hai).
- **`.vscode/settings.json`**: `"files.associations": {"*.nova": "blade"}` — VS Code me
  bhi `.nova` blade maani jaati hai.
- `docs/view.md` me iska note.

### Fixed (Windows build + SystemKitTest on Ubuntu)

- **Process (Windows)**: `CreateProcessA` ka `lpEnvironment` `LPVOID` maangta hai — MSVC
  `const char*` par `C2664` deta tha. Ab `void* envPtr = &envBlock[0]` (dono call sites:
  `run()` aur `spawn()`).
- **SystemKitTest**: `chdir("...")` unqualified call POSIX par `::chdir` (int) se bind ho
  jaata tha — `NOVA_CHECK_FALSE(chdir("/nova/no/such/dir"))` -1 ko true maan kar fail hua.
  Ab `nova::Process::chdir(...)` qualified hai.
- **MediaKitTest**: `NOVA_CHECK_THROWS(Image::load(std::string()))` ko named variable
  wali form me badla (MSVC me ambiguous declaration ban sakta tha).

### Added (Section K — extras: utilities, data structures, system tools, media, integrations, app infra)

- **Money / NumberFormat** (`docs/money.md`): int64 paise `Money` (parse/format Indian grouping,
  `toWords()`, GST helpers, rounding), `NumberFormat` (indian/western/compact/ordinal).
- **India** (`docs/india.md`): PIN, GSTIN (mod-36 checksum), PAN, IFSC, Aadhaar (Verhoeff),
  mobile, vehicle, UPI validators + state helpers.
- **Cron** (`docs/cron.md`): 5-field parser (`matches`, `next`, names, `@daily`...) + business days.
- **Geo** (`docs/geo.md`): haversine/bearing/midpoint/bounding box, geohash encode/decode +
  neighbours, point-in-polygon, `nearby()`.
- **Captcha** (`docs/captcha.md`): arithmetic/word challenge + HMAC-signed store-free token.
- **Structures** (`docs/structures.md`): `Trie`, `LruCache`, `BloomFilter`, `Graph`, `UnionFind`,
  `PriorityQueue`, `Deque`, `MinMaxQueue`.
- **Fuzzy** (`docs/fuzzy.md`): Levenshtein (early exit), Damerau (OSA), Jaro/Jaro-Winkler,
  `similarity`, `bestMatches`.
- **Unicode** (`docs/unicode.md`): UTF-8 iteration/validation, case fold, grapheme helpers,
  width, `stripDiacritics`.
- **Translit** (`docs/translit.md`): Devanagari, Bengali, Gurmukhi, Gujarati, Tamil, Telugu,
  Kannada, Malayalam -> Latin (aur reverse), `slugify`.
- **Terminal / Progress / SystemInfo / Process / Signals / Telemetry / Tracing**
  (`docs/terminal.md`, `progress.md`, `systeminfo.md`, `process.md`, `signals.md`,
  `telemetry.md`, `tracing.md`): ANSI colour + `Table`/`Box`/`Spinner`, progress bar +
  parallel `TaskRunner`, CPU/RAM/disk/OS info, `Process::run`/`spawn`/`which`, signal
  handlers + shutdown hooks, counters/gauges/histograms + Prometheus text, spans + request ids.
- **Image / Pdf / Xlsx** (`docs/image.md`, `pdf.md`, `xlsx.md`): own PNG/BMP/PPM codecs
  (+ JPEG write), resize/crop/thumbnail/rotate/blur/paste/blend; PDF writer (10 Type1 fonts,
  xref, wrapped text) + basic text reader; XLSX `Workbook`/`Sheet`/`Cell` read/write.
- **Otp / Sms / Push / Payment / MailTemplate** (`docs/otp.md`, `sms.md`, `push.md`,
  `payment.md`, `mailtemplate.md`): HMAC OTP tokens + throttle, Twilio-like + generic SMS,
  FCM v1 + webhook push, Razorpay + Stripe (orders/payment intents + webhook signature
  verify), mail templates + `MailJob` queue integration.
- **Container / Plugin / DevServer / Admin** (`docs/container.md`, `plugin.md`,
  `devserver.md`, `admin.md`): DI container (scopes, auto-wiring, cycle detection),
  dynamic-library plugin registry, hot-reload dev server (SSE), CRUD admin panel generator.
- Naye tests: `IndiaKitTest`, `CaptchaTest`, `StructuresKitTest`, `TextKitTest`,
  `SystemKitTest`, `MediaKitTest`, `IntegrationsKitTest`, `AppKitTest`.

### Fixed (Windows CI — FileQueue pop read retry)

- **Queue/FileQueue::pop()**: claimed job file ka read ek baar fail hone par job turant
  delete ho jaati thi — Windows par file kuch der ke liye locked ho sakti hai
  (antivirus / doosra handle), isliye Bugfix3DatabaseTest Windows par 40 me se 39 jobs
  deta tha. Ab read ko 10 baar (5 ms gap) retry karte hain; phir bhi fail ho to file
  delete ki jagah `.bad` naam se rakhi jaati hai (job chup-chaap gum nahi hoti, aur
  listing me bhi nahi aati).

### Fixed (Windows CI — FileQueue publish on a directory name)

- **Queue/FileQueue**: Windows par agar job file ka naam pehle se koi directory le
  rakhi ho to `_open(_O_CREAT|_O_EXCL)` EEXIST ke bajaye **EACCES** deta hai, isliye
  "naam taken" ka retry nahi hota tha aur `push()` `FileIoError` throw karta tha —
  Bugfix3DatabaseTest us par abort (0xc0000409) ho jaata tha. Ab `errno == EEXIST`
  ke saath `FileSystem::exists(path)` bhi check hota hai (naam exist karna hi taken
  hai) -> agla sequence try hota hai. Test me stdout unbuffered bhi kiya taaki
  crash ho to last check dikhe.

### Fixed (Windows CI — Bugfix3SecurityTest lambda captures)

- **tests/Security/Bugfix3SecurityTest.cpp**: do lambdas explicit capture list (`[&logger, &started, t]`
  aur `[&sink, &started]`) local `const int kPerThread` / `kThreads` ko use karte the — gcc/clang
  chhod dete hain, MSVC `error C3493: cannot be implicitly captured` deta hai. Dono ko capture
  list me add kiya. (Baaki 4 Bugfix3 test projects Windows par compile ho chuke the.)

### Fixed (bug report 2027-01-01 — 34 findings: 2 critical, 11 high, 14 medium, 7 low)

- **Http/Session (critical)** — `Session::regenerate()` ab naya id rekey se PEHLE copy
  karta hai; pehle `rekey()` map node erase kar deta tha aur `return id_` freed memory
  se padhta tha (login par har baar).
- **Http/Http2 (critical)** — decoded HPACK fields validate hote hain (khali naam, CR/LF/
  NUL, naam me ':') -> us stream par RST_STREAM(PROTOCOL_ERROR); aur `Server::processInput`
  me h2 `feed()` try/catch me hai, isliye ek crafted HEADERS frame poore server ko nahi gira sakta.
- **Http/Http2** — idle/unknown stream par DATA ab connection PROTOCOL_ERROR hai (pehle
  `streams_[id]` naya state bana leta tha, MAX_CONCURRENT_STREAMS bypass + unbounded body);
  request body cap 8 MiB. gRPC server me bhi wahi checks.
- **Grpc/Server** — HPACK header blocks ab END_HEADERS par, arrival order me decode hote
  hain (dynamic table sync); dispatch sirf response bhejta hai.
- **Http3/Message** — HTTP/3 responses me `Set-Cookie` ab jaata hai; aate waqt `set-cookie`
  fields `setCookie()` se parse hote hain (comma-join nahi).
- **Http3/Qpack** — Insert-With-Name-Reference (T=0) ka relative index absolute me convert.
- **Grpc/Message** — flag byte 1 = compressed, 2..255 = naya `FrameStatus::InvalidFlag`.
- **Security/Cors** — `allowLocalhost()` ab origin ka host parse karke exact match karta hai
  (`http://localhost.evil.com` ab pass nahi hota).
- **Mail/SmtpClient + Message** — envelope addresses validate (CR/LF/`<`/`>`/ek `@`),
  `setFrom/addTo/addCc/addBcc/setReplyTo` invalid address par `MailError`; header NAME me
  CR/LF/`:`/space allowed nahi (header-name injection band).
- **Log/MemorySink** — mutex add; `lines()` ab snapshot by value deta hai (data race band).
- **Http/Multipart** — part headers ka end `\r\n\r\n` vs `\n\n` me se jo pehle aaye.
- **Security/Sanitizer** — `allowUrlScheme("data")` ab sach me kaam karta hai; disallowed
  content stripper ka lowercase loop se bahar (quadratic scan band).
- **Http/Request** — invalid `Content-Length` par `HttpError` (parseHeadInfo jaisa).
- **Format/Markdown** — recursion depth cap (64) blockquote/list/emphasis me;
  `Options::escapeHtml = false` ab raw HTML deta hai.
- **GraphQL/Parser** — parser recursion depth cap (64).
- **View/Template** — `@show` ab inline section ko escape karta hai (XSS).
- **Format/Yaml** — folded block scalar me blank lines newline banti hain; number parse
  strict (consumed length check, "1e" string rehta hai).
- **Format/HtmlParser** — nesting cap 256 (deep tree se stack overflow band).
- **Format/Ini** — section names quote/escape hote hain (round-trip).
- **View/CppTemplate** — prologue me `sourceName` ke CR/LF replace.
- **Database/Schema** — MySQL DEFAULT literal me `\`, NUL, `\n`, `\r` escape.
- **Database/Migration** — MySQL DDL transactional nahi hai: SQLite/Postgres par rollback
  pehle jaisa, MySQL par saaf `DbError` (partial state) + docs.
- **Queue/FileQueue** — cross-process safe publish (exclusive create + retry) aur pop me
  atomic rename claim; `writeAtomic` fail par `FileIoError` (job chup-chaap nahi khota).
- **Database/Dsn** — error messages me password mask.
- **Ai/Matrix** — `argmax(x, axis)` rank >= 3 par sahi (squeezed flat index) order.
- **Ai/Client** — `extraBody` ab `chat`, `chatStream` aur `complete` teeno me merge hota hai.
- **Ai/Mcp** — `StdioTransport::start()` me pipe fail par fd leak fix.
- **Game/Assets** — `setHotReload(false)` ab `reloadChanged()` ko band karta hai.
- Naye tests: `Bugfix3HttpTest`, `Bugfix3SecurityTest`, `Bugfix3FormatTest`,
  `Bugfix3DatabaseTest`, `Bugfix3CoreTest`.

### Fixed (Windows CI — AiAgentTest MSVC parse error)

- **tests/Ai/AiAgentTest.cpp**: `NOVA_CHECK_THROWS(McpClient(std::shared_ptr<McpTransport>()))`
  MSVC me "most vexing parse" ban jaata tha (`error C2063: 'std::shared_ptr<...>': not a
  function`). Ab `std::shared_ptr<McpTransport> nullTransport;` banate hain aur brace-init se
  pass karte hain: `NOVA_CHECK_THROWS(McpClient{nullTransport});` (simple `McpClient(x)`
  bhi declaration ban jaata hai).

### Fixed (Section F — streaming, SentencePiece, MCP stdio, ONNX Runtime)

- **Http/Client + Http/Server (real POST streaming)**: naya `Client::postStream()` +
  `requestStream()` (cpp-httplib ke content receiver se; sink `false` = abort, status/
  headers phir bhi aate hain). `Ai::HttpTransport::sendStream()` isi ka use karta hai,
  isliye `AiClient::chatStream()` ke SSE deltas ab **turant** aate hain. Server bhi chunked
  response live bhejta hai (`ChunkWriter::setFlush()`).
- **Ai/BpeTokenizer (SentencePiece `.model`)**: `fromSentencePieceModel()` /
  `fromSentencePieceBytes()` — protobuf `ModelProto` parser (piece/score/type +
  `add_dummy_prefix`), **Viterbi unigram** encoding, byte-fallback pieces, decode
  (`▁` -> space, control pieces skip), JSON round-trip me scores/types. `docs/ai-tokenizer.md`.
- **Ai/McpClient (stdio transport)**: Windows par ab asli `CreateProcess` + pipes
  implementation (PATH search, env merge, poll-based read timeout, clean
  `TerminateProcess` cleanup); live test `tests/Ai/AiMcpStdioTest.cpp` asli child
  process ke saath handshake / tools/list / tools/call / error / timeout test karta hai
  (python3 na mile to skip).
- **Ai/OnnxModel (ONNX Runtime)**: `-DNOVA_ENABLE_ONNXRUNTIME=ON` option (find_path/
  find_library, `ONNXRUNTIME_ROOT`, min ORT 1.16 / verified 1.20.1) aur optional
  `-DNOVA_FETCH_ONNXRUNTIME=ON` (official release archive download). `run()` ab
  `Ort::Exception` ko `AiError` me badalta hai, Windows par wide model path.
  Default OFF -> stub mode. `tests/Ai/AiOnnxTest.cpp` dono modes me chalta hai.
- Naye tests: `AiStreamTest.cpp`, `AiSentencePieceTest.cpp`, `AiMcpStdioTest.cpp`,
  `AiOnnxTest.cpp`.

### Added (Section F — AI module, `nova::Ai`)

- **AI client** (`docs/ai-client.md`): `AiClient` + `AiConfig` — OpenAI-compatible
  chat/completions/models, providers (OpenAI, Anthropic Messages API, Gemini
  generateContent), SSE parser + stream assembler, tool/function calling loop,
  retry + backoff, timeout, client-side rate limiter, token usage accounting,
  `PromptTemplate` (`{{var}}`, filters, `#if`/`#each`), `ChatPromptBuilder` (few-shot),
  `Conversation` (trim by messages/tokens, JSON save/load), pluggable `Transport`
  + `HttpTransport`.
- **Media/data API clients** (`docs/ai-media.md`): `EmbeddingsClient` (single + batch,
  cosine), `SpeechClient` (STT multipart upload + TTS raw audio), `ImageGenClient`
  (URL / base64 decode), `ModerationClient` (categories + scores), sab `AiConfig`
  lete hain aur shared retry/backoff use karte hain.
- **Local AI/ML** (`docs/ai-local.md`): `Tensor` (shape/stride, broadcasting, slice,
  transpose, reduce), `Matrix` (matmul, softmax, argmax, inverse, solve),
  `BpeTokenizer` (train/encode/decode, SentencePiece-style `.vocab`, save/load),
  `VectorStore` (cosine/dot/L2, top-k, save/load), `TextChunker` + `EmbeddingStore`
  + `Rag` (context budget), `Dataset` (CSV/JSONL, batches, shuffle, split),
  `NeuralNet` (Dense, activations, MSE/cross-entropy, SGD), `OnnxModel` (optional,
  `NOVA_HAS_ONNXRUNTIME` off par clean "not available").
- **Agent framework + MCP** (`docs/ai-agent.md`): `ToolRegistry` (+ builtins),
  `Memory` (short-term conversation + long-term keyword index), `Planner`
  (explicit steps ya model-driven JSON plan), `Agent` loop (max steps / max tool
  calls / timeout, per-step trace, usage), `McpClient` (JSON-RPC 2.0: initialize,
  ping, tools/list, tools/call, resources/list+read, prompts/list+get; in-memory,
  stdio (POSIX) aur HTTP transports; MCP tools ko agent registry me).
- Naye tests: `tests/Ai/AiClientTest.cpp`, `AiMlTest.cpp`, `AiMediaTest.cpp`,
  `AiAgentTest.cpp` (sab offline — fake transport ya loopback server).
- `include/nova/Ai.hpp` umbrella header.

### Fixed (review #2 — 36 findings: security, HTTP/2, format parsers, runtime)

- **Auth/Session** — session fixation: `Session::regenerate()` ab `SessionStore::rekey()`
  se purani id ka entry hata kar nayi id par daalta hai (purani id se login nahi hota);
  `SessionAuth::login()` regenerate ke baad session ko store se dobara leta hai.
- **Security/Sanitizer** — `javascript:` XSS: URL se TAB/CR/LF/control chars strip hote
  hain aur galat scheme "relative" nahi maani jaati (reject hoti hai).
- **Http/Http2** — h2 par `Set-Cookie` headers poore jaate hain (colon par split nahi);
  HPACK header blocks arrival order me decode hote hain; client PING ka payload echo
  karta hai; HEAD/204/304 par fake `content-length: 0` nahi; client `WINDOW_UPDATE`
  bhejta hai, server MAX_CONCURRENT_STREAMS/stream-id/header-block (64 KB) limits
  lagata hai.
- **Http/Server** — write-idle deadline (`timeout * 4`): pending output wali atki hui
  connection slot ko chhod deta hai (pehle hamesha ke liye pin ho jaati thi).
- **Http/Response** — `cleanHeaderText` sab C0 controls + DEL strip karta hai;
  header name me `:`/space bhi nahi jaate.
- **Http/Client** — `download()` redirect par Authorization nahi bhejta (jaisa
  `sendOnce()` karta hai); ek response ke kai `Set-Cookie` ab CookieJar me sab jaate
  hain (`rawHeaders()` / `headerValues()` bhi add).
- **Http/Stream** — chunked decoder me overflow-safe size parse (hex range check,
  64 MB cap, trailing CRLF verify) — `ffffffffffffffec` jaisa payload hang nahi karta.
- **Http/Middleware** — onion middleware ka `proceeded` flag ab per-request hai;
  Accept negotiation RFC 7231 ke hisaab se sabse specific match ka q leta hai
  (`text/html;q=0, */*;q=0.8` ab text/html nahi chunta).
- **Auth/Csrf** — except-path ab `/` boundary par match karta hai
  (`/api/webhook` se `/api/webhook-evil` exempt nahi hota).
- **Security/Cors** — wildcard match sirf host par (scheme://host[:port] parse karke),
  path/port wale galat matches band.
- **Storage/SignedUrl** — build() aur verify() ek hi canonical key par sign karte hain.
- **Storage/ImageInfo** — WebP lossy (VP8) header `data + 23` se padha jaata hai.
- **Storage/S3Driver** — virtual-hosted style (`pathStyle=false`) ab bucket host par
  request karta hai (signature bhi wahi).
- **Database/QueryBuilder** — `first()` ab `offset()` maanta hai (`LIMIT 1 OFFSET n`).
- **Mail/Message** — Message-ID me extra `>` nahi; encodeWord UTF-8 character boundary
  par todta hai.
- **Thread/ThreadPool** — worker state `shared_ptr` me: worker se `shutdown()` par
  detached thread destroyed pool ko touch nahi karta.
- **Cache** — tag index ka read-modify-write mutex me (concurrent put par entry nahi jaati).
- **Queue** — backoff 64-bit me with 86400 s cap (overflow se hot retry loop band).
- **Format/Toml** — `0x/0o/0b` literal `LLONG_MAX` se bada ho to FormatError.
- **Format/Yaml** — block scalars me blank/`#` lines bachti hain; `--- # comment`
  document marker; quoted keys unescape hote hain.
- **Format/Ini** — `dump()` default section pehle likhta hai (header ke bina).
- **Format/Xml** — DOCTYPE internal subset (`<!ENTITY>`) parsa jaata hai; `[n]` per
  parent lagta hai.
- **Format/Csv** — blank-line handling consistent (`a,b\n\n` aur `a,b\n\n\n` = 1 row).
- **Format/HtmlParser** — `hasClass` sab whitespace par split karta hai; `[attr=""]`
  sirf khali value par match karta hai.
- **Version.hpp** — fallback 0.1.0 -> 0.2.2 (.env ke saath match).
- **Tests** — 4 naye regression test files: `tests/Http/Http2Bugfix2Test.cpp`,
  `tests/Security/SecurityBugfix2Test.cpp`, `tests/Format/FormatBugfix2Test.cpp`,
  `tests/Core/CoreBugfix2Test.cpp` (har finding ke liye check).

### Fixed (Windows CI — stuck POLLHUP connection, Http2Test diagnostics)

- **Http/Server**: POLLHUP par out me pada data bhejne ki koshish hoti hai (onWritable) aur
  phir connection band — Windows par POLLHUP ke saath POLLWRNORM aata hi nahi, isliye dead
  peer wala connection hamesha conns me pada rehta tha (`activeConnections()` 1 reh jaata).
- **Http2Test**: HTTP/1.1 response galat aane par `[diag]`/`[diag2]`/`[diag3]` — accepted/
  requests counters aur ek naya server probe.

### Fixed (Windows CI tests — Disk::list separators, half-close response drop)

- **Storage/Disk::list()**: Windows par `listRecursive()` backslash wale paths deta hai,
  isliye `root_ + "/"` prefix match nahi hota tha aur list hamesha khali aati thi
  (StorageTest check 23 -> phir `all[0]` par segfault). Ab dono side `/` par normalize
  hote hain.
- **Http/Server**: `POLLHUP` / peer EOF par `closing` flag tabhi lagta hai jab koi request
  in-flight na ho. Pehle handler chalte waqt bhi lag jaata tha aur `queueOutput` closing
  dekh kar response drop kar deta tha -> client ko khali response (Windows par h2 ke baad
  wali HTTP/1.1 request me yahi hua).
- **Http2Test**: HTTP/1.1 response galat aane par ek retry + `[diag]`/`[diag2]` stderr
  print (conns count, response size, first bytes).

### Fixed (Windows CI tests — InputMap reference, QUIC ephemeral port, diagnostics)

- **Game/InputMap**: `bindings_` ab `std::deque` hai (pehle `std::vector`). `bindings(action)`
  reference deta hai; naya action bind karne par vector reallocate hokar wo reference dangle
  ho jaata tha -> Windows par `bindings.size()` 0 aata tha (GameBugfixTest check 20561).
- **Http3/QuicTransport**: `pickEphemeralPort()` Windows par `WSAStartup` ke bina `socket()`
  call karta tha -> WSANOTINITIALISED -> `QuicServer::listen()` hamesha false (QuicTransportTest).
  Ab Windows par WSAStartup + proper `SOCKET` type + `WSACleanup`.
- **StorageTest**: stdout unbuffered (`setvbuf`) — Windows par segfault hone par output kho
  jaata tha, ab crash se pehle ka last check dikhega.
- **Http2Test**: HTTP/1.1 response na aane par stderr par diagnostic (size + first bytes).

### Fixed (Windows CI test — CoreBugfixTest crash 0xc0000409)

- **CoreBugfixTest**: Windows par `FileSystem::remove()` khuli hui file par throw karta
  hai (sharing violation), aur test `FileSink` ka file handle band kiye bina file delete
  kar raha tha -> uncaught exception -> abort (exit code 0xc0000409, check 167 ke baad).
  Ab remove se pehle `clearSinks()` + `fileSink.reset()` kar diya (Linux par unlink khuli
  file par bhi chalta hai, isliye wahan kabhi nahi dikha).

### Fixed (Windows CI build — bcrypt link + picotls-openssl include)

- **CMake**: picotls-minicrypto Windows par `BCryptGenRandom` (bcrypt.lib) use karta hai —
  WIN32 par `nova` ab `bcrypt` link karta hai (warna `LNK2019: unresolved external symbol
  BCryptGenRandom`). Aur jab machine par OpenSSL milta hai (GitHub Windows runner) to
  picotls apna `picotls-openssl` target bhi banata hai — usko bhi picoquic ka include dir
  aur ws2tcpip force-include milta hai (warna `C1083: wincompat.h`).

### Fixed (Windows CI build — picotls sockaddr_in6 / ws2tcpip)

- **CMake**: picotls.c Windows par `sockaddr_in6` / `AF_INET6` / `inet_pton` use karta
  hai, jo `<ws2tcpip.h>` me hote hain — `wincompat.h` sirf `<Winsock2.h>` include karta
  hai, isliye MSVC me `C2079: 'sockaddr_in6' undefined struct`. Ab WIN32 par picotls ke
  targets ko ek chhota force-include header milta hai (winsock2.h + ws2tcpip.h) aur
  `_WIN32_WINNT=0x0A00`.

### Fixed (Windows CI build — picotls wincompat.h + wintimeofday)

- **CMake**: picotls ka `picotls.h` Windows par `wincompat.h` include karta hai, aur wo
  file picotls me nahi — picoquic ke `picoquic/` folder me hai. Isliye WIN32 par
  `picotls-core` / `picotls-minicrypto` ko `${nova_picoquic_SOURCE_DIR}/picoquic` include
  dir milta hai (pehle MSVC me `C1083: Cannot open include file: 'wincompat.h'`).
- **Http3**: `wincompat.h` `gettimeofday` ko `wintimeofday` par map karta hai par wo
  function kahin define nahi hota -> link par unresolved symbol. `QuicTransport.cpp` me
  uski chhoti Win32 definition (`GetSystemTimeAsFileTime`) add ki.

### Fixed (Windows CI — FindPkgConfig shim hamesha, detection par bharosa nahi)

- **CMake**: pichli koshish me shim sirf tab banti thi jab `find_program(pkg-config)` kuch
  na mile. GitHub ke Windows runner par Strawberry Perl ka `pkg-config.bat` mil jaata hai,
  isliye shim banti hi nahi thi — aur CMake ka FindPkgConfig us `.bat` ko validator me
  reject kar deta hai -> configure `Could NOT find PkgConfig` par ruk jaata tha. Ab
  `NOVA_ENABLE_HTTP3=ON` hone par shim module **hamesha** banti hai (pkg-config ki
  zaroorat hi nahi).

### Fixed (Windows CI — FindPkgConfig shim module instead of an executable shim)

- **CMake**: picoquic ke saath aane wala picotls `FIND_PACKAGE(PkgConfig REQUIRED)` karta
  hai, aur CI machine par pkg-config nahi hota. Pehle hum ek executable shim (Linux par
  `sh`, Windows par `.bat`) dete the — par Windows par FindPkgConfig ka `--version` check
  us `.bat` par fail ho jaata tha, isliye configure "Could NOT find PkgConfig" par ruk
  jaata tha. Ab `pkg-config` na milne par CMake khud ek `FindPkgConfig.cmake` shim
  module likhta hai (`${CMAKE_BINARY_DIR}/nova-cmake-modules/`) aur usse
  `CMAKE_MODULE_PATH` me sabse pehle rakhta hai: PkgConfig "mila hua" maana jata hai aur
  saare `pkg_check_modules` "not found" dete hain (picotls ke liye BROTLI optional hai).

### Fixed (Windows CI — picotls pkg-config shim + `_WINDOWS` define)

- **CMake**: picotls apne CMakeLists me `FIND_PACKAGE(PkgConfig REQUIRED)` karta hai aur
  GitHub ke Windows runner par pkg-config hota hi nahi — ab Windows par bhi ek chhota
  `.bat` shim banta hai (`--version` -> 1.0, baaki sab "not found"). Saath hi picoquic /
  picotls ke headers `#ifdef _WINDOWS` dekhte hain (unka VS project ye define karta hai,
  CMake nahi) — isliye WIN32 par picoquic-core, picotls-core, picotls-minicrypto aur
  `src/Http3/QuicTransport.cpp` ko `_WINDOWS` define milta hai, aur QuicTransport.cpp
  picoquic headers se pehle `NOMINMAX` define karta hai.

### Added (Section C — HTTP/3 real QUIC transport via picoquic)

- **HTTP/3 QUIC transport**: picoquic + picotls (MIT, CMake FetchContent, pinned commit,
  minicrypto — no OpenSSL needed) built as a PRIVATE dependency; new CMake option
  `NOVA_ENABLE_HTTP3` (auto-detect, `NOVA_HAS_HTTP3` define). `nova::Http3::QuicServer`
  (listen on a UDP port, TLS 1.3 with a cert/key, HTTP/3 request -> `Http::Response` handler)
  and `nova::Http3::QuicClient` (connect, send an HTTP/3 request, read the response) on top
  of the existing HTTP/3 protocol layer (frames + QPACK) — `docs/http3.md`.
- Tests: `tests/Http3/QuicTransportTest.cpp` (25 checks: real loopback QUIC GET/POST,
  ephemeral port, dead-port timeout, NOVA_ENABLE_HTTP3=OFF stub variant).

### Added (Section C — HTTP/3 protocol layer)

- **HTTP/3**: `nova::Http3` — QUIC variable-length integers (RFC 9000 §16), HTTP/3 frame
  codec (DATA, HEADERS, CANCEL_PUSH, SETTINGS, PUSH_PROMISE, GOAWAY, MAX_PUSH_ID + unknown
  frame skip), QPACK (99-entry static table, field section prefix, indexed/literal field
  lines, Huffman names, dynamic table + encoder/decoder stream instructions), request /
  response mapping (`:method`/`:scheme`/`:path`/`:authority`, lowercase headers, forbidden
  header drop), `Alt-Svc` helper, and a transport-agnostic `Client`/`Server` over an
  in-memory `Transport` (the plug point for a QUIC library) — `docs/http3.md`.
- Tests: `tests/Http3/Http3Test.cpp` (635 checks, incl. RFC 9000 Appendix A vectors and a
  loopback client -> server -> client exchange).

### Added (Section C — gRPC)

- **gRPC**: `nova::Grpc` — length-prefixed message framing (1-byte flag + 4-byte big-endian
  length), all 17 status codes + `grpc-status`/`grpc-message` trailers, `Service`/`Registry`
  (`/pkg.Service/Method` dispatch), `Server` over the HTTP/2 layer (HEADERS + DATA +
  trailers, UNIMPLEMENTED for an unknown path), `Client` (call over `Http2::Client`),
  `Codec` helpers on top of `nova::Protobuf` — `docs/grpc.md`.
- Tests: `tests/Grpc/GrpcTest.cpp` (258 checks, incl. a real 127.0.0.1 client/server round trip).

### Added (Section C — HTTP/2)

- **HTTP/2**: `nova::Http2` — HPACK (static table, dynamic table + eviction, integer
  prefix coding, Huffman decode from the RFC 7541 Appendix B table, indexed/literal/
  never-indexed/size-update), frame codec (DATA, HEADERS, PRIORITY, RST_STREAM, SETTINGS,
  PING, GOAWAY, WINDOW_UPDATE, CONTINUATION), h2c server session wired into the existing
  `Server` accept loop (preface detection, stream -> Router -> response, flow control,
  PING ACK, GOAWAY) and a small `Http2::Client` — `docs/http.md`.
- Tests: `tests/Http/Http2Test.cpp` (284 checks, incl. RFC 7541 Appendix C vectors and a
  real 127.0.0.1 HTTP/2 socket round trip).

### Added (Section C — GraphQL)

- **GraphQL**: `nova::GraphQL::Schema` (query/mutation root types, Object types with args +
  resolvers, scalars String/Int/Float/Boolean/ID, List, NonNull, Enum, input objects),
  query parser (operations, aliases, arguments, variables + defaults, fragments + spreads,
  inline fragments, `@include`/`@skip`), executor (validation, nested resolvers, variable
  substitution, null propagation for NonNull, `{"data":..., "errors":[...]}`), and a
  `nova::GraphQL::handle(schema, req, res)` HTTP helper — `docs/graphql.md`.
- Tests: `tests/GraphQL/GraphQLTest.cpp` (206 checks).

### Added (Section C — backend: auth, queue, mail, storage, HTTP upgrade, API layer, i18n)

- **Auth & security**: `nova::ApiKey` (multi-key, header/query, constant-time), `SessionAuth`
  (login/logout/check, remember-me cookie), `Rbac` (roles, permissions, inheritance, gates),
  `Csrf` (per-session token + middleware, `csrfField()`), full `Cors` (origins/credentials/
  exposed/max-age/preflight), `SecurityHeaders` (CSP, HSTS, X-Frame, X-Content-Type, Referrer,
  Permissions), `HtmlSanitizer` (allowlist) — `docs/auth.md`.
- **Queue + Scheduler**: `nova::Queue` (memory + file drivers, `Job` delay/retry/failed store,
  `Worker`, `JobRegistry`), `nova::Scheduler` (every minute/hourly/daily/weekly + cron-like) —
  `docs/queue.md`.
- **Mail + Notifications**: `Mail::Message` (RFC 5322 MIME, base64 attachments, multipart),
  `MailBuilder` + template bodies, `SmtpClient` (AUTH LOGIN/PLAIN, fake-server tested),
  `Transport` (log / sendmail), `Notification` + channels — `docs/mail.md`.
- **File Storage**: `Storage::Disk` (path-traversal safe), HMAC `SignedUrl`, `S3Driver`
  (AWS SigV4 signing, presigned URLs, list/get/put/delete), `ImageInfo`, `storeUpload` —
  `docs/storage.md`.
- **HTTP upgrade**: middleware pipeline (`Router::use/useAfter/group`, before/after,
  short-circuit), router upgrade (regex `{id:\d+}`, optional `{id?}`, named routes + route cache),
  `MultipartForm` upload parsing, chunked + SSE streaming, ETag/Last-Modified 304 cache,
  content negotiation, gzip middleware, graceful shutdown + signals, `Client` retry/timeout/
  proxy/cookie jar/multipart/download, `Bench` — `docs/http.md`.
- **API layer**: `Api::openApi()` (OpenAPI 3.0 JSON from routes), `Resource` transformer,
  `Paginator` (page/per_page + meta/links), API versioning (prefix + header), `Webhook`
  (sign/verify/deliver/retry), Validator upgrade (dot notation, wildcards, custom messages,
  file/image, unique callback), error envelope + codes — `docs/api.md`.
- **i18n + Markdown**: `nova::I18n` (catalogs, locale switch, pluralisation, Accept-Language),
  `nova::Markdown::render` — `docs/i18n.md`.
- Tests: `AuthSecurityTest` (254), `QueueTest` (193) + `SchedulerTest` (173), `MailTest` (212),
  `StorageTest` (230), `HttpUpgradeTest` (198), `ApiUpgradeTest` (291), `I18nTest` (77) +
  `MarkdownTest` (84).

### Fixed (2026-12-30 bug review — 135 bugs)

- **HTTP (13)**: `Expect: 100-continue` ab handle hota hai (100 Continue ya turant
  413); cookie identity ab `(name, domain, path)` hai; `Router::url` catch-all me
  leading `/`; request line me leading space / extra token / galat version reject;
  multi `Cookie` header lines parse; `Date` header error paths par bhi; `size_t ->
  int` write clamp; `maxBodySize_ + 65536` saturating; `Session::setLifetime/
  setExpiresAt` dirty flag; `stop()` fd race; `SessionStore` mutex; `Request::parse`
  body clamp.
- **Database (33)**: MySQL prepared `SELECT` ke column names (columns() step ke
  baad), `LIMIT -1` sirf SQLite dialect me, Postgres boolean default `TRUE/FALSE`,
  MySQL escaping `''` + `NO_BACKSLASH_ESCAPES`, unbound param par saaf DbError,
  `ConnectionPool` dead slot leak, `QueryLog` callback ko copy, `onDelete` whitelist,
  `Schema::literal` double precision, MySQL packet 0xffffff terminator, statement
  lifetime token, max_packet_size byte order, DSN `/` in password, `sqlite3_close_v2`,
  `loadHasOne` per-fk row, `Model::save` updated_at, `Faker::dateTime` future nahi,
  savepoint name validation, SeederRunner RAII, `mariadb` alias, `hasColumn`
  validation, `ResultSet`/`Row` shared data, bind index check, open() cleanup.
- **Game (20)**: 3D Perlin `perm_` out-of-bounds, TMX object coordinate clamp +
  non-square `tileheight`, pixel-centre consistency, unclamped float->int UB,
  `Camera2D::rotation` fillRect, `drawText` zoom, `SpriteAtlas` shared image,
  physics sub-stepping, slab2D t=0 normal, NavMesh admissible heuristic,
  spatial `setVoiceVolume`, `AssetHandle::useCount`, EventBus once-listener
  exception safety, reference stability (deque), SaveManager payload checksum,
  UI text input UTF-8 + backspace, slider clamp.
- **Format / Serial / Encoding (28)**: CBOR/MessagePack/BSON recursion depth limit,
  Uri IPv6 brackets, Protobuf UInt64/wire-type/negative double, CBOR negative
  overflow, XML/HTML char-ref validation, TOML 0x/0o/0b + underscore + CR + inf/nan,
  YAML flow `:` values, INI key quoting/parse, XML select/@attr, Diff unified
  trailing context, CSV trailing blank line, TAR octal, ZIP size check, Deflate
  output cap + dynamic tree guard, Base64 strict alphabet, Punycode overflow, SQL
  quoted identifiers, MIME normalization.
- **View / Json / Crypto / Auth (18)**: `@csrf` per-render token (global nahi),
  `&&`/`||` short-circuit, non-container access null (JsonError leak nahi), Bcrypt
  verify cost cap, Json parse depth limit, inline `@section` escape, JSON Patch
  `move` prefix check, `@if()` empty condition, break/continue as exception,
  `@set` overflow check, splitArgs trailing comma, CppTemplate `@@` escape,
  functionName/namespaceName validation, JsonSchema patternProperties/exclusive
  bounds/additionalItems, Bcrypt `$2a$`/`$2y$`, Jwt empty secret, SHA-1/256/MD5
  digest idempotent, AES-CBC constant-time padding + seal/open.
- **Core / utilities (23)**: RateLimiter atomic increment, Cache increment TTL,
  ArenaAllocator alignment, `NOVA_CHECK_EQ` float truncation, ObjectPool slot leak,
  FileCache atomic write, StringView rvalue, Cache getInt clamp, Log JSON escaping,
  Logger deadlock, FileSink errors, ThreadPool self-join, ISO week, RingBuffer
  bounds, Config::envBool case, EventLoop missed ticks, Api CORS headers, Math
  geometric sign + fluent easing, Promise double-satisfy.
- Tests: 8 naye bugfix test files (`HttpBugfixTest`, `DatabaseBugfixTest`,
  `GameBugfixTest`, `FormatBugfixTest`, `ViewBugfixTest`, `JsonBugfixTest`,
  `CryptoAuthBugfixTest`, `CoreBugfixTest`).

### Fixed (Windows CI — ViewParityTest CRLF)

- **ViewParityTest**: fixture files Windows par CRLF ke saath checkout hoti hain
  (git autocrlf), to rendered output me `\r\n` aa jaata tha aur expected (`\n`)
  se mismatch ho jaata tha — Linux par pass, Windows par fail. Ab test dono side
  ko LF par normalize karke compare karta hai, aur repo me `.gitattributes` bhi
  add kiya (`*.nova text eol=lf`) taaki fixtures hamesha LF me aayein.

### Added (View engine: #line, nova_add_views, parity test, missing-key warning)

- **View / CppTemplate**: generated `.cpp` me **`#line` directives** — har part
  se pehle `#line <templateLine> "<sourceName>"`, `@cpp{ ... }` block ki har
  line ke liye alag, aur function ke tail se pehle wapas
  `#line <n> "<generatedName>"`. Matlab compiler error ab **template file +
  line** par dikhti hai. Naye options: `lineDirectives` (default `true`) aur
  `generatedName` (default `nova_generated.cpp`); CLI me
  `nova-tpl --no-line-directives`.
- **View / CMake**: naya `cmake/NovaViews.cmake` — `nova_add_views(<target>
  <view.nova> ... [NAMESPACE] [FUNCTION] [OUTPUT_DIR] [TOOL])`. Ek line me
  template se `.cpp` banake target me add hota hai (`add_custom_command`, tool
  default = in-tree `nova-tpl` target ya installed binary). Repo ka
  `CMakeLists.txt` ise include karta hai, install hota hai, aur
  `NovaConfig.cmake` installed Nova me ise include karta hai. `nova-tpl` ab
  install bhi hota hai.
- **View / Template**: dev-mode **missing-key warning** —
  `setMissingKeyWarning(bool)`, `missingKeyWarning()`,
  `setMissingKeyHandler(fn)`, `missingKeys()`, `missingKeyCount()`,
  `clearMissingKeys()`. Default handler `nova::Log::warn("template: missing key
  <key>")`; default OFF (koi behaviour change nahi). Check `$variable` resolve
  hone par hota hai, isliye interpreter aur compiled dono me chalta hai.
- **Tests**: naya `tests/View/ViewParityTest.cpp` + `tests/View/fixtures/*.nova`
  — interpreter (`Template::render`) aur compiled (`nova_add_views()` se bana
  function) ka output byte-identical; fixtures sirf shared subset use karte hain.
  `CppTemplateTest` me `#line` ke checks, `TemplateTest` me missing-key ke checks.

### Added (Database Dialect + TLS/cloud connections)

- **Database**: naya `nova::Dialect` (`include/nova/Database/Dialect.hpp` +
  `src/Database/Dialect.cpp`) — Schema builder aur Migrator ab **connection ke
  driver ke hisaab se** SQL banate hain (sqlite / postgres / mysql). Per-dialect:
  column type names, autoincrement syntax (`AUTOINCREMENT` / `BIGSERIAL` /
  `AUTO_INCREMENT`), `currentTimestamp()` (`datetime('now')` /
  `CURRENT_TIMESTAMP` / `NOW()`), `quoteIdentifier` (`"x"` vs backtick),
  catalog queries (`sqlite_master` + `pragma_table_info` vs `information_schema`
  with `current_schema()` / `DATABASE()`), aur capability flags
  (`supportsIndexIfNotExists`, `supportsAddAutoIncrement`, ...). `conn.dialect()`
  se milta hai; `Schema::createStatements` / `alterStatements` aur
  `Migrator::repositorySql` / `recordSql` bina DB test ho sakte hain.
- **Database**: Postgres/MySQL drivers me **TLS (sslmode)** aur timeouts —
  cloud DB (Neon, Render, RDS, Supabase) ab chalte hain. Postgres
  `sslmode=disable|allow|prefer|require|verify-ca|verify-full` (default prefer),
  MySQL `ssl-mode=DISABLED|PREFERRED|REQUIRED|VERIFY_CA|VERIFY_IDENTITY` (ya
  `ssl=1/0`). Postgres `SSLRequest` (code 80877103) -> `S` par TLS handshake,
  MySQL `CLIENT_SSL` + 32-byte `SSLRequest` packet. OpenSSL (`NOVA_HAS_TLS`,
  wahi guard jo HTTPS me hai): `require` = encrypt only, `verify-ca` = chain,
  `verify-full` = chain + hostname, SNI + system CA store. TLS-off build me
  `sslmode=require` saaf `DbError` deta hai. Naye DSN params: `connect_timeout`
  (default 10s), `read_timeout`, `write_timeout`. `nova::tlsAvailable()`,
  `parsePgSslMode` / `parseMySqlSslMode` / `parseTimeouts` public hain.

### Added (Database Seeder + Factory)

### Added (Database Postgres + MySQL drivers)

- **Database**: naya `nova::PostgresDriver` (`include/nova/Database/PostgresDriver.hpp` +
  `src/Database/PostgresDriver.cpp`) — PostgreSQL driver seedha **wire protocol v3**
  par TCP socket se (koi libpq nahi, koi naya dependency nahi). DSN
  `postgres://user:password@host:port/dbname` (port default 5432, query params
  optional). Startup message, auth `AuthenticationOk` / cleartext / **MD5** /
  **SCRAM-SHA-256** (repo ke `Pbkdf2`/`Hmac`/`Sha256` se), simple query (`Q`)
  exec ke liye, extended query (`Parse`/`Bind`/`Describe`/`Execute`/`Sync`)
  parameterised query ke liye with `?` -> `$1..$n` translation,
  `RowDescription`/`DataRow` -> `ResultSet` (type OID se int/double/text),
  `CommandComplete` tag se `changes()`, `ErrorResponse` -> `DbError` (server
  message + SQLSTATE), `Terminate` on close, transactions +
  `SAVEPOINT`/`RELEASE`/`ROLLBACK TO SAVEPOINT`, `lastInsertId()` best effort
  (`SELECT LASTVAL()`). TLS support nahi hai.
- **Database**: naya `nova::MySqlDriver` (`MySqlDriver.hpp` + `MySqlDriver.cpp`) —
  MySQL driver seedha **client/server protocol** par TCP socket se (koi
  libmysqlclient nahi). DSN `mysql://user:password@host:port/dbname` (port
  default 3306). Handshake v10 parse, auth `mysql_native_password` (SHA-1) +
  `caching_sha2_password` ka fast path (SHA-256), `AuthSwitchRequest`, COM_QUERY
  text protocol (column count, column definitions, length-encoded rows, EOF/OK,
  ERR -> `DbError`), OK packet se `affected rows` + `last insert id`, COM_QUIT
  on close, transactions (`START TRANSACTION`/`COMMIT`/`ROLLBACK`/`SAVEPOINT`).
  Text protocol me bind params nahi hote, isliye `?` ki jagah properly escaped
  literal jaata hai (`nova::mysql::bindParams`). caching_sha2 ka full
  authentication (TLS/RSA) support nahi hai -> saaf `DbError`.
- **Database**: naye protocol helper headers —
  `include/nova/Database/PgProtocol.hpp` (`nova::pg`: message framing,
  `startupMessage`, `md5Password`, `scramClientFirstBare`,
  `parseScramServerFirst`, `scramProof`, `parseRowDescription`,
  `parseDataRow`, `commandTagChanges`, `errorMessage`,
  `translatePlaceholders`) aur `include/nova/Database/MySqlProtocol.hpp`
  (`nova::mysql`: `putLenEncInt`/`readLenEncInt`, `parseHandshake`,
  `parseOkPacket`/`parseErrPacket`/`isEofPacket`, `nativePasswordScramble`,
  `cachingSha2Scramble`, `escapeString`/`quoteLiteral`/`valueToLiteral`,
  `bindParams`, `placeholderCount`) — sab bina server unit-testable.
- **Database**: naya `nova::Dsn` + `nova::parseDsn(dsn, scheme, defaultPort)` +
  `nova::dsnDecode` (`include/nova/Database/Dsn.hpp` + `src/Database/Dsn.cpp`) —
  dono drivers ka shared DSN parser (default port, percent-encoding, IPv6
  bracket host, query params, galat input -> `DbError`).
- **Database**: naya `nova::SocketStream` (`SocketStream.hpp` +
  `SocketStream.cpp`) — patli blocking TCP layer (POSIX + Winsock, `NOMINMAX`,
  connect timeout, exact read/write); sirf drivers ke andar use hoti hai.
- **Database**: `DriverFactory::available()` ab `{"sqlite", "postgres", "mysql"}`;
  `create("postgres")`/`create("mysql")` naye drivers dete hain (`"postgresql"`/
  `"pg"` alias bhi); `Connection::openPostgres(dsn)` / `openMySql(dsn)`
  convenience methods; `Connection::openDriver("postgres"|"mysql", dsn)` logging,
  prepared statements aur transactions ke saath waise hi chalta hai.
- **Database**: naye tests — `tests/Database/PostgresDriverTest.cpp` (68 checks:
  DSN parsing, `?` -> `$n`, startup message bytes, message framing, MD5,
  SCRAM-SHA-256 RFC 7677 vector, RowDescription/DataRow, CommandComplete tag,
  ErrorResponse, factory, band port par connect -> `DbError`) aur
  `tests/Database/MySqlDriverTest.cpp` (99 checks: DSN parsing, length-encoded
  ints, handshake v10, OK/ERR/EOF, auth scrambles, escaping + `bindParams`,
  factory, band port par connect -> `DbError`); live smoke test sirf
  `NOVA_TEST_PG_DSN` / `NOVA_TEST_MYSQL_DSN` set hone par, warna SKIP.
  `tests/Database/DatabaseTest.cpp` ka factory check update hua (ab 3 drivers).
- **Docs**: `docs/database.md` section 7 ab teeno drivers ka poora detail hai —
  DSN format, auth support, protocol details, aur "jo support nahi hai" (TLS,
  binary protocol, live-server CI); naya `examples/database_drivers_example.cpp`.

- **Database**: naya `nova::Faker` (`include/nova/Database/Faker.hpp` +
  `src/Database/Faker.cpp`) — seedable fake data, sab kuch `nova::Random`
  (mt19937_64) se, `rand()` se nahi. `word`/`words`/`sentence`/`paragraph`,
  `firstName`/`lastName`/`name`/`username`/`email`/`phone`/`digits`,
  `integer(min, max)` (dono taraf, min > max ho to swap), `decimal(min, max,
  precision)`, `boolean`/`chance`, `pick(vector)` (khaali list -> `DbError`),
  `date(daysBack)`/`dateTime(daysBack)` (aaj se piche), `uuid()` (v4, usi
  engine se isliye seed ke saath repeat hota hai). `Faker()` OS entropy se
  seed, `Faker(seed)` / `seed(n)` deterministic. Word pools public:
  `Faker::wordPool()`/`firstNames()`/`lastNames()`.
- **Database**: naya `nova::Factory` (`Factory.hpp` + `Factory.cpp`) — ek table
  ke fake rows ka blueprint. `define(column, Value | Generator)` (generator =
  `std::function<Value(Faker&)>`, har row ke liye ek baar), `defineMany`,
  `count(n)`, `make()`/`make(n)`/`makeOne()` (DB ke bina `vector<QueryRow>`),
  `create(conn[, table])`/`createOne` (QueryBuilder insert + `lastInsertId` se
  `id` bhar ke rows wapas), `override(column, value|generator)`, named
  `state(name, overrides)` + `useState`, `sequence(column, start, step)`,
  `key(column)` (default `id`), `clearOverrides()`, `reset()`, `columns()`,
  `defines()`, `faker()`, `seed(n)`. Value ka order: define -> state ->
  sequence -> override. Extra columns allowed (koi whitelist nahi — DB
  validate karta hai). Seed se deterministic.
- **Database**: naya `nova::Seeder` + `nova::SeederRunner` (`Seeder.hpp` +
  `Seeder.cpp`) — `Seeder` = naam + `run(Connection&)` (lambda `onRun` se ya
  subclass me `run()` override). `SeederRunner`: `add` (lambda / `Seeder`
  value / `unique_ptr<Seeder>` / `addShared(shared_ptr<Seeder>)` / 2-arg
  `(Connection&, SeederRunner&)` lambda), `connection(conn)`, `run()` +
  `run(conn)` (registration order me sab), `run(name)` + `run(name, conn)`,
  nested `call(name[, conn])` (loop pakadta hai), `list()`, `count()`, `has()`,
  `indexOf()`, `ran()`, `failedName()`, `clear()`/`clearResult()`. Koi seeder
  throw kare to `nova::SeederError` (jo `DbError` se aata hai) me seeder ka
  naam hota hai (nested ho to sabse andar wale ka) aur uske baad ke seeders
  nahi chalte. Laravel ki tarah koi version table nahi — seeder idempotent
  rakhna hai.
- Naye tests: `tests/Database/FactoryTest.cpp` (302 checks) aur
  `tests/Database/SeederTest.cpp` (95 checks, `:memory:` sqlite par asli
  seeding + `Schema::create`), example `examples/database_seed_example.cpp`,
  docs `docs/database.md` section 15.

### Added (Database ORM / Model)

- **Database**: naya `nova::Model` ORM layer (`include/nova/Database/Model.hpp`
  + `src/Database/Model.cpp`) — C++ me reflection nahi, isliye model subclass
  `table()` / `primaryKey()` (default `id`) / `timestamps()` / `softDeletes()`
  override karta hai. Attribute bag: `set`, `get`/`getString`/`getInt`, `has`,
  `removeAttribute`, `attributes()`, `fill`, `toJson`, `isDirty`, `isNew`,
  `markClean`, `id()`. Persistence (`Connection&` ke saath): `save()` (naya ->
  INSERT, id `lastInsertId` se; purana -> UPDATE sirf dirty columns par,
  `timestamps()` true ho to `created_at`/`updated_at` auto), `find(conn, id)`,
  `all`, `where`/`query` (wahi `QueryBuilder`), `fetch`/`fetchOne`, `remove`,
  `destroy`, `count`, `exists`. Soft deletes: `softDeletes()` true ho to
  `remove()`/`destroy()` `deleted_at` set karte hain, `restore()`, `trashed()`,
  aur scopes `withTrashed()`/`onlyTrashed()`/`withoutTrashed()` (default scope
  `deleted_at IS NULL`). Relations explicit: `hasOne`, `hasMany`, `belongsTo`,
  `manyToMany` (pivot join). Eager loading — N parents ke liye EK query:
  `Model::loadHasMany`, `Model::loadHasOne`, `Model::loadBelongsTo`,
  `Model::groupBy`, `Model::hydrate`. Table/column naam whitelist se check hote
  hain (warna `DbError`). Naye tests `tests/Database/ModelTest.cpp` (122 checks)
  aur `tests/Database/RelationTest.cpp` (54 checks, QueryLog se
  `queryCount() == 1`), example `examples/database_orm_example.cpp`,
  docs `docs/database.md` section 14.

### Added (Database Schema builder + Migrations)

- **Database**: naya `nova::Schema` schema builder (Laravel jaisa) —
  `Schema::create(conn, "users", [](nova::Table& t) { ... })`,
  `Schema::table` (ALTER), `Schema::drop`, `Schema::dropIfExists`,
  `Schema::hasTable`, `Schema::hasColumn`, `Schema::rename`, `Schema::tables`,
  `Schema::columns`, `Schema::literal`, `Schema::validateIdentifier`.
  `nova::Table` blueprint: `increments`/`id`, `integer`, `bigInteger`,
  `string(name, length)`, `text`, `boolean`, `floatType`, `doubleType`,
  `decimal(name, precision, scale)`, `timestamp`, `datetime`, `json`, `blob`,
  `raw(name, type)`; modifiers `nullable`, `notNull`, `defaultTo`,
  `unique`, `primary`, `index`, `autoIncrement`, `references(...)->on(...)`,
  `onDelete`; table-level `primary({...})`, `unique({...})`, `index({...})`,
  `foreign(col, table, refCol)`, `ifNotExists`. SQL bina chalaye:
  `toSql()`, `createSql()`, `statements()`, `indexStatements()`.
  SQLite ALTER ke supported kaam: add column, rename column, drop column
  (SQLite >= 3.35), `CREATE [UNIQUE] INDEX`; unsupported (PK/FK/increments
  alter me) par clear `nova::DbError`. Identifier whitelist se check hote hain.
  Naya `nova::Migration` base (`name`/`up`/`down`) + `nova::CallbackMigration`
  + `nova::Migrator`: `add(name, up, down)` / `add(unique_ptr<Migration>)`,
  `migrate()` (pending sab, naya batch, registration order),
  `rollback()` (aakhri batch reverse order, khaali batch no-op), `reset()`,
  `status()`, `appliedNames()`/`pendingNames()`, `appliedCount()`/
  `pendingCount()`, `isApplied`, `lastBatch()`/`batchCount()`,
  `ensureRepository()`/`repositorySql()`. Version table `migrations`
  (migration/batch/ran_at) khud ban jaati hai. Har `up()`/`down()` + uska
  record ek transaction me — throw hone par rollback aur record nahi.
  Naye `tests/Database/SchemaBuilderTest.cpp` + `tests/Database/MigrationTest.cpp`,
  `examples/database_migration_example.cpp`, `docs/database.md` me naye
  sections (12. Schema builder, 13. Migrations).

### Added (Database QueryBuilder + ConnectionPool)

- **Database**: naya `nova::QueryBuilder` (Laravel jaisa SQL builder) —
  `table`/`from`, `select`, `where`/`orWhere` (col+op+value aur col+value),
  `whereIn`/`whereNotIn`/`orWhereIn`, `whereNull`/`whereNotNull`/`orWhereNull`,
  `whereRaw`/`orWhereRaw`, `join`/`leftJoin`, `groupBy`, `having`/`havingRaw`,
  `orderBy` (Order::Asc/Desc ya "asc"/"desc")/`orderByDesc`, `limit`, `offset`,
  `distinct`; `insert` (single + multi-row), `update`, `remove` (`delete` C++
  keyword hai), `raw`, `get`/`first`/`count`/`exists`; `toSql()` + `bindings()`
  bina DB (standalone build mode). Har value `?` bind hoti hai — koi value SQL
  string me nahi jaati; identifier aur operator whitelist se check hote hain.
  `Connection::table("users")` factory. Naya `nova::ConnectionPool`
  (`PooledConnection` RAII handle, lazy open, reuse, band/dead connection ka
  reconnect, `maxSize` + pool-exhausted error, `size`/`inUse`/`idle`/
  `totalAcquired`/`reconnects`/`closeAll`, mutex se thread-safe). Naye
  `tests/Database/QueryBuilderTest.cpp` + `ConnectionPoolTest.cpp`,
  `examples/database_query_example.cpp`, `docs/database.md` me naye sections.

### Added (Database core — SQLite)

- **Database**: naya `nova::Connection` + SQLite driver (`nova::SqliteDriver`,
  `Driver` interface + `DriverFactory`; Postgres/MySQL aage), `?` prepared
  statements (`nova::PreparedStatement` — bind/step/execute/reset, injection
  safe), transactions (`begin`/`commit`/`rollback` + `savepoint`/
  `releaseSavepoint`/`rollbackTo`), query log/profiling (`nova::QueryLog`,
  `setLogging`, `log`, `clearLog`, `queryCount`, `totalTimeMs`, callback),
  `nova::ResultSet` (index ya naam se columns), `nova::Value`
  (NULL/int/double/text/blob), `nova::DbError` (sqlite code ke saath).
  SQLite amalgamation CMake configure par fetch hota hai (`nova_sqlite`,
  private link) — isliye project me `LANGUAGES C CXX`. Naya
  `docs/database.md`, `examples/database_example.cpp`,
  `tests/Database/DatabaseTest.cpp` + `DatabaseTransactionTest.cpp`.

### Fixed (Windows CI — Server POLLHUP on half-close)

- **Http Server**: peer ke half-close (FIN) par Windows ka `WSAPoll` `POLLHUP` bhi
  deta hai (Linux par nahi). Pehle loop `POLLHUP` par turant `closeConn` kar deta
  tha, isliye worker me ban raha response bheje bina connection band ho jaata tha
  — `HttpFixRegressionTest` ke half-close checks Windows par fail the. Ab
  `POLLHUP` par pehle `readEof` + `closing` set hote hain aur connection tabhi
  band hota hai jab koi request in-flight na ho aur out me kuch pending na ho
  (closing sweep response bhejne ke baad band karta hai).

### Fixed (Windows CI — Template.cpp `__builtin_*_overflow`)

- **Template**: `src/View/Template.cpp` ke checked arithmetic helpers (`checkedAdd`,
  `checkedSub`, `checkedMul`) ab portable hain — `std::numeric_limits` se overflow
  check hota hai. MSVC par `__builtin_add_overflow` / `__builtin_sub_overflow` /
  `__builtin_mul_overflow` hote hi nahi (C3861), isliye Windows build fail ho raha
  tha. Behaviour wahi: overflow par `TemplateError`.

### Fixed (2026-12-29 bug review — 47 bugs)

- **Net**: empty-payload message (`send("")`) ab pure ack nahi maana jaata — seq
  record hota hai aur `deliverSeq_` aage badhta hai (window 32 par atak jaati thi);
  `kMaxPayload` ab `kMaxDatagram - kHeaderSize` (65489) hai aur bada payload
  `std::length_error` deta hai (pehle chup-chaap truncate hota tha); `sendTo()` ab
  65507 (UDP limit) se compare karta hai, 65535 se nahi.
- **Http**: half-close (EOF) par buffered request process hota hai aur response
  bhi bheja jaata hai (pehle connection band ho jaata tha); WebSocket UTF-8 check
  `fin` ke baad (fragments me toota multi-byte char ab 1007 nahi deta); `close(0)`
  ab khali payload bhejta hai; Authorization header check case-insensitive;
  Max-Age cookie ab creation time ke hisaab se expire hoti hai; cookie date me
  hour/minute/second ke lower bounds + month ke din (31 Feb reject); `decrement(key,
  INT_MIN)` ka wrap fix; absolute-form target `http://host?next=/home` ka path/query
  theek.
- **Game**: `EventBus::off()` dispatch ke dauraan `once()` listener ko rok deta hai;
  `World::each()` callback me entity destroy karne par null deref nahi; `Transform::inverse()`
  non-uniform scale ke liye sahi; `AnimationClip::floatTrack()/vec3Track()` ka
  reference ab deque se stable; `Audio::distanceAttenuation` me `min > max` -> 0;
  WAV `sampleRate` overflow check; `Font::setAdvance/setLineSpacing` ab 1..64 par
  clamp karta hai; `CanvasTarget::getPixel()` bounds-checked.
- **Format**: INI comment/quote aur unquote escaping; HTML `td/th/tr` auto-close
  aur quoted attribute selector; TOML array-of-tables path, BOM, double `3.0` dump;
  YAML escaped `#` aur top-level scalar dump/parse; XML nesting depth limit (256)
  aur BOM; CSV ek khali cell wali row ka round-trip.
- **Crypto/Json/View/File/Auth/String**: Argon2 tag length cap + `8 * parallelism`
  overflow; Bcrypt cost 4..31 verify; JSON Patch ops sequentially (RFC 6902);
  Template `@@` escape, `@endif\n(world)`, integer overflow check; `View::shared()`
  par mutex; `directorySize()` stat fail; FileWatcher per-entry error_code aur
  `clear()` pending_; Windows `isExecutable()`; `writeAll/appendAll` flush/close
  failure; `Path("C:/").parent()`; `Str::shuffleChars()` thread_local RNG.
- Tests: `tests/Game/GameFixRegressionTest.cpp` (66 checks),
  `tests/Http/HttpFixRegressionTest.cpp` (57 checks) + har module ke existing test
  file me regression block.

### Fixed (Windows CI tests — Tilemap / Renderer / EventLoop)

- **Tilemap (TMX)**: gid ab `strtoull` se padha jaata hai (`parseGid`). Windows par
  `long` 32-bit hota hai, isliye flip flags wale gid (jaise `2147483649` =
  0x80000001) `strtol` me saturate ho jaate the aur tile id `0x1FFFFFFF`
  (536870911) ban jaati thi. Ab dono platform par wahi tile id milti hai.
  `parseInt` bhi ab `strtoll` + range check use karta hai.
- **Renderer**: `roundToInt()` ab `floor(x + 0.5)` hai (pehle `lround`, jo `-0.5`
  ko `-1` karta tha). Clip ke baad x theek `-0.5` par aane par kinare wala pixel
  chhoot jaata tha — `drawLine` Windows par 15 pixel deta tha, 16 nahi.
- **EventLoopTest**: `run() + stop()` aur "doosre thread se stop" wale blocks ab
  fixed 30ms par nahi, 2 tick hone par rukte hain (2s safety timeout). Windows ke
  ~15ms timer granularity par 30ms me kabhi sirf 1 tick aata tha.

### Fixed (Windows CI — Net.cpp `min`/`max` macro)

- **Net**: `src/Game/Net.cpp` me `winsock2.h` se pehle `NOMINMAX` define hota hai.
  Windows par `windows.h` ke `min`/`max` macro `std::min(...)` ko tod dete the
  (`error C2589: '(': illegal token on right side of '::'`) — isi wajah se Windows
  CI library build par fail ho raha tha.
- **Net**: `ReliableChannel::time()` ab `static_cast<float>(now_)` deta hai
  (MSVC ka C4244 double -> float warning khatam).

### Fixed (2026-12-28 CI — Ubuntu NoiseTest)

- **Noise** (`PerlinNoise` / `SimplexNoise`): permutation table ab har platform par
  same hai — `std::mt19937` + `std::shuffle` hata ke splitmix32 + apna Fisher-Yates.
  `std::shuffle` har standard library me alag shuffle karta hai (GCC/libstdc++ vs
  MSVC/libc++), isliye same seed par alag noise aata tha aur `NoiseTest` ka seed check
  Ubuntu CI par fail ho raha tha (do seeds ek point par same value de dete the).
  Ab same seed -> har compiler par bilkul same noise. `NoiseTest` ka seed check bhi
  ek point ki jagah poore grid par compare karta hai.

### Fixed (2026-12-28 audit — ~100 bugs)

- **Windows CI**: `Config::setEnv(key, "")` ab har OS par variable ko unset karta hai
  (Windows `_putenv_s` khali value par variable hata deta tha, POSIX rakhta tha).
  Isi wajah se `EnvExampleTest` Windows par fail ho raha tha (khali `NOVA_TLS_CERT` /
  `NOVA_TLS_KEY` / `NOVA_BEHIND_PROXY`).

- **Memory safety**: Zip local-header offset overflow (OOB read), TZif type index OOB,
  MessagePack `readBig` OOB, CBOR/Protobuf 64-bit length wrap, `BinaryReader::need` overflow,
  `ObjectPool::clear()` iterator invalidation + double destroy, `RingBuffer` push-after-pop,
  `SmallVector::pop_back` on empty heap, `PoolAllocator` block alignment, `ArenaAllocator`
  non-power-of-two alignment + overflow, `TempFile` random race.
- **Security**: `Sql::escape` now escapes `\`, `Timezone::iana` path traversal rejected,
  `Random::uuid/token/digits` use the OS CSPRNG, `@csrf` accepts per-request `_token`,
  `@yield` default and `@dump` escaped, `Request::parse` rejects bare CR / conflicting
  `Content-Length` / `Transfer-Encoding`, `Request::setHeader` sanitises CR/LF,
  `Response::setProtocol` and `Server::setServerHeader` sanitised, `Api` auth uses
  constant-time compare, Argon2/Bcrypt parameter caps, Regex `std::regex_error` caught.
- **Format**: Base64 `decodedSize` + padding validation, Yaml/Toml float precision,
  Yaml empty containers, Toml `\u` validation, Ini dump quoting + comment parsing,
  Xml whitespace-preserving dump, Csv empty-row round-trip, HtmlParser implicit close,
  Tar checksum verify, Uri port validation, QueryString malformed `%` -> `FormatError`,
  Diff hunk positions + 3-way merge rewrite, Zip CRC verify.
- **Http**: header terminator order, `maxBodySize` overflow, 204/304 body suppression,
  `startAsync` race, Session `touch()` dirty flag, WebSocket minimal-length/close codes.
- **Time/Version**: Duration saturating arithmetic + `µs` parse + sub-second `toString`,
  Version bump overflow, Timezone `toUtc` fixed point, fixed() name minutes, Clock floor.
- **Misc**: Config/Map `getInt`/`getBool` defaults, Argv negative numbers and `--name=`,
  Test float-safe macros, Log JSON level + duration clamp, Array::min missing key,
  Math harmonic/geometric overflow, ThreadPool shutdown/ctor, ConditionVariable
  exception-safe wait, File seek after EOF, FileWatcher event buffering.
- New test: `tests/AuditRegressionTest.cpp` (73 checks).
- New test: `tests/EnvExampleTest.cpp` — repo ka `.env.example` load karke keys + defaults check karta hai (36 checks).

### Added
- **Renderer** (roadmap Section E ka aakhri block): software renderer, koi SDL/OpenGL nahi — `Renderer` ek `nova::Canvas` par: `clear`, `setClip`/`clearClip` (shape, sprite, text aur 3D sab par lagta hai), `drawLine` (Liang-Barsky clip), `drawRect`/`fillRect`, `drawCircle`/`fillCircle`, filled `drawTriangle`, `drawSprite` (sprite ka flip/tint/alpha/origin/scale, clip ke saath), `drawText` (BitmapFont, left/centre/right align, multi-line), `Camera2D` mode (`setCamera`/`clearCamera` — jo coordinates doge wo world coordinates hain, circle radius + sprite scale zoom se guna hote hain), 3D — `begin3D(camera)`/`end3D()`, `drawTriangle3D` (view-projection se project, `w <= 0` wala triangle reject, z-buffer depth test, perspective-correct 1/w interpolation, flat colour), `clearDepth()`/`depthAt()`, `RenderStats` (`triangles`/`pixels`/`drawCalls`), `beginFrame()` (clear + stats + depth reset), aur `RenderTarget` interface (`CanvasTarget` software backend hai, aage chal ke SDL/OpenGL backend usi ke peeche aa sakta hai) — `include/nova/Game/Renderer.hpp`; docs: `docs/renderer.md`; example: `examples/game_renderer_example.cpp`; test: `RendererTest` (211 checks)
- **NavMesh** (roadmap Section E ka aakhri block): convex polygon navmesh — `addPolygon` (winding CCW me normalise hoti hai, galat input -> -1), `build()` (shared edges se neighbour links), `isBuilt`/`polygonCount`/`edgeCount`/`polygon`/`neighbors`/`neighborCount`/`centroid`/`clear`, queries `findPolygon`/`contains`/`closestPoint`, `findPath(start, goal)` = polygon adjacency graph par A* (cost centroid se centroid, heuristic centroid se goal) + corridor ke portals par "simple stupid funnel" string pulling (path mesh ke andar rehta hai, kone par marta hai), koi raasta nahi / endpoint mesh ke bahar -> khaali vector; `fromTilemap(map)` (har non-solid tile ka ek quad polygon, shared edges linked) aur `fromTilemap(map, layerName)` (sirf us layer ke gid != 0 wale tiles) — `include/nova/Game/NavMesh.hpp`; docs: `docs/navmesh.md`; example: `examples/game_navmesh_example.cpp`; test: `NavMeshTest` (173 checks)
- **Event bus** (roadmap Section E): `EventBus` — typed game events (event = plain struct, `std::type_index` se keyed, koi string/Json nahi): `on<Event>`/`once<Event>` -> `ListenerId` (`kInvalidListener` = 0), `off(id)`, `off<Event>()`, `emit<Event>` (immediate, kitne handlers chale wo return), `queue<Event>` + `dispatchQueued()` (deferred, FIFO, isi dispatch me queue hua event agle dispatch me), `listenerCount<Event>`/`hasListeners<Event>`/`totalListeners`/`queuedCount`/`empty`/`clear`, `onAny` debug hook, `typeName<Event>()`; dispatch ke waqt listener list ka snapshot — handler ke andar listener add/remove (khud ko bhi) safe, `once` call hone se pehle hat jata hai, handler ka exception bus ko kharab nahi karta (exception `emit()` se bahar aata hai, baaki listeners skip, list waisi hi); `nova::EventDispatcher` se alag, saath coexist karta hai — `include/nova/Game/EventBus.hpp`; docs: `docs/eventbus.md`; example: `examples/game_eventbus_example.cpp`; test: `EventBusTest`
- **Audio** (roadmap Section E): software audio, koi OS device / external library nahi — `AudioClip` (`Sound`) float PCM samples (mono/stereo, `sampleRate`, `channels`, `frameCount`/`duration`/`valid`, `sample`/`setSample`, `fromSamples`/`silence`/`tone`, linear `resampled`), `AudioLoader` — WAV RIFF/WAVE PCM decode (8-bit unsigned + 16/24/32-bit signed LE, mono + stereo, extra chunks skip, odd chunk pad, truncated data clamp) + 16-bit `writeWav`/`writeWavFile`, `loadWav`/`loadWavFile`, fail par `lastError()` (aur `out` chhua nahi jata); OGG/MP3 decode nahi hote (clip bas samples hai, decoder pluggable); `AudioMixer` — voices (`play(clip, volume, pan, loop)`, `playAt(clip, position, ...)`), `stop`/`stopAll`, `setVoiceVolume`/`setVoicePan`/`setVoicePosition`, `setMasterVolume`, `activeVoices`/`voices`/`findVoice`, `mix(float*, frames)`/`mix(std::vector<float>&, frames)` interleaved stereo out me (overwrite, [-1,1] clamp), equal-power pan (`cos`/`sin`), loop, clip khatam hone par voice free, clip ka sample rate mixer se alag ho to linear resample; 3D — `AudioListener` (position + right), `setListenerPosition`/`setListenerRight`/`setListenerOrientation`, `update3D()`, linear `distanceAttenuation(min/max)`, `panFromDirection`, `equalPowerGains` — `include/nova/Game/Audio.hpp`; docs: `docs/audio.md`; example: `examples/game_audio_example.cpp`; test: `AudioTest`
- **UI** (roadmap Section E): `UiContext` — immediate-mode UI software `Canvas` par: `beginFrame(input, canvas, dt)`/`endFrame()`, `UiId` (`uiId()` FNV-1a hash, `kNoUiId`), hot/active/focus tracking (`hotId`/`activeId`/`focusId`, `isHot`/`isActive`/`isFocused`, `setFocus`/`clearFocus`/`clearState`), `UiRect` (`contains`/`center`/`inset`), `UiTheme` (`dark()`/`light()` — panel, text, button/hover/active/disabled, accent, track, focus, field, caret), `UiAlign`; widgets: `label` (left/centre/right, apna rang), `button` (press + release dono rect me -> clicked, `enabled = false`), `checkbox` (toggle + accent tick), `slider` (click se jump + drag, value clamp, `max <= min` par kuch nahi), `textField` (click se focus, `Input::text()` se characters, `\b`/Backspace se delete, Enter/Escape se focus chhodna, blinking caret), `progressBar` (ratio 0..1 clamp, apna rang), `panel` (background + 1px border), `menu` (vertical buttons, clicked index, selected par accent dhari); `mouseOver`/`mouseClicked`, `endFrame()` ka active-state safety net — `include/nova/Game/Ui.hpp`; docs: `docs/ui.md`; example: `examples/game_ui_example.cpp`; test: `UiTest` (204 checks)
- **Networking** (roadmap Section E): `NetAddress` (host + port, `toString`/`parse`/`localhost`/`any`), `UdpSocket` (POSIX + Winsock, `bind(port)` port 0 = OS chunta hai + `localPort()`/`localHost()`, non-blocking `recvFrom` (`>0` bytes / `0` kuch nahi / `-1` error), `sendTo`, `setNonBlocking`/`setBroadcast`, `close`, `lastError()`), `ReliableChannel` + `ReliableConfig` (windowSize 1..32, resendTimeout, maxResends; packet = magic + version + flags + seq + ack + ackBits + len + payload; timeout par resend, duplicate/out-of-order sambhalna, in-order delivery, ack piggyback + pure ack packets, transport ek `SendFn` callback so protocol bina socket ke test hota hai), `Snapshot` + `SnapshotEntity` (time/tick + per-entity position/velocity/rotation/value, `find`/`set`/`remove`, binary `toBytes`/`fromBytes`), `SnapshotBuffer` (`add` sorted + capacity + purana drop, `sample(time)` = beech lerp / peeche clamp / aage velocity extrapolation `extrapolationLimit` (default 0.25s) tak, `sampleEntity`, `oldest`/`latest`/`at`) — `include/nova/Game/Net.hpp`; docs: `docs/net.md`; example: `examples/game_net_example.cpp`; test: `NetTest` (242 checks, including ek loopback UDP socket test 127.0.0.1 port 0 par deadline wale retry loop se)
- **Sprite** (roadmap Section E): `Rgba` (RGBA8 + `fromHex`/`packed`), `SpriteRect`, `Image` (RGBA8 buffer, `fromSize`/`fromRGBA`/`fromPPM`, bounds-checked `pixel`/`setPixel`, `fill`, `subImage` clipping, binary PPM `loadPPM` + `lastError()`), `Sprite` (shared `Image` + source rect, flip X/Y, tint, origin, scale, `clippedSource()`, `drawnWidth()`/`drawnHeight()`), `Canvas` (software RGBA8 target — `blit(sprite, x, y)` with flip/tint/alpha/nearest-neighbour scale + edge clipping, `fillRect`, `clear`, `blitImage`), `blendOver` (source-over), `SpriteAtlas` (named regions — `fromGrid`, `addRegion`/`removeRegion`, `region`/`regionNames`/`regionIndex`, `sprite()`, JSON `loadJson` object ya array form), `SpriteAnimation` (frames, fps, loop, `play`/`stop`/`restart`/`update(dt)`, `currentFrame`/`currentRegion`/`currentSprite`, `finished()`, `duration()`) — `include/nova/Game/Sprite.hpp`; docs: `docs/sprite.md`; example: `examples/game_sprite_example.cpp`; test: `SpriteTest` (346 checks)
- **Font** (roadmap Section E): `BitmapFont` — built-in 8x8 ASCII bitmap font (128 glyphs, public domain `font8x8_basic`), `glyph`/`hasGlyph`/`setGlyph`/`resetGlyphs`, `advance`/`lineSpacing`, `measureText`/`measureWidth`/`measureHeight`/`lineCount`, `drawText` (left/centre/right align, `\n`), `drawTextWrapped` (word wrap + lamba shabd letter-by-letter), `drawGlyph`; `TtfFont` — metrics only (no rasterising): `head` (unitsPerEm + magic check), `hhea` (ascender/descender/lineGap/numberOfHMetrics), `hmtx` (advance widths, monospace tail), `cmap` format 4 (char -> glyph id), `maxp` (numGlyphs); `load`/`loadFile`/`clear`/`lastError()`, `glyphIndex`/`hasGlyph`/`advance`/`advanceUnits`, `scaleFor`/`advanceFor`/`ascender`/`descender`/`lineHeight`/`measureText`; `utf8Decode` — `include/nova/Game/Font.hpp`; docs: `docs/font.md`; example: `examples/game_font_example.cpp`; test: `FontTest` (241 checks)
- **Particles** (roadmap Section E): `Particle` (position, velocity, age, lifetime, size, colour/alpha, rotation, gravity, `progress()`, `alive()`) aur `ParticleEmitter` — `EmitterConfig` (spawnRate, burstCount, lifetime/speed min-max, angle + spread, gravity, start/end size, start/end colour, rotation speed, `maxParticles`, `seed`), `start()`/`stop()`/`isRunning()`, `emit(count)`, `update(dt)` (dt <= 0 par kuch nahi), `clear()`, `setPosition()`, `setSeed()`/`reseed()`, `particles()`, `aliveCount()`, `capacity()`, `spawnAccumulator()`; fixed cap ke andar rehta hai, same seed -> same particles (`nova::Random`) — `include/nova/Game/Particles.hpp`; docs: `docs/particles.md`; example: `examples/game_particles_example.cpp`; test: `ParticleTest`
- **Tilemap** (roadmap Section E): `Tilemap` — width/height + `tileSize`, named tile layers (default `ground` / `objects` / `collision`, `addLayer`, `layerIndex`, `layerNames`, `layerTiles`), `setTile`/`getTile`/`eraseTile`/`clearLayer`/`clear`, solid collision grid (`isSolid`, `setSolid`, `solidCount`), `inBounds`, `tileToWorld`/`worldToTile`/`containsWorld`, `resize`, `toNavGrid()` (solid tiles = wall, seedha `astar`/`dijkstra`/`bfs` me), aur Tiled `.tmx` loader `loadTmx()` (csv `<data>` ya plain `<tile gid="..">`, flip flags mask, `collides` property, `<objectgroup>` collision rectangles, `lastError()` + fail par purana map safe) — `include/nova/Game/Tilemap.hpp`; docs: `docs/tilemap.md`; example: `examples/game_tilemap_example.cpp`; test: `TilemapTest`
- **Camera** (roadmap Section E): `Camera2D` — position, zoom, rotation, viewport, `viewMatrix`/`projectionMatrix`/`viewProjection`, `worldToScreen`/`screenToWorld`, `follow` + `setFollowSmoothing`, `setBounds`, `visibleSize`, `isVisible`; `Camera3D` — position/target/up, `fovY`, near/far, `setViewport` (aspect), `forward`/`right`/`upVector`, `viewMatrix`/`projectionMatrix`/`viewProjection`, `worldToScreen` (depth, behind-camera reject), `screenToRay`, `orbit`, follow with smoothing — `include/nova/Game/Camera.hpp`; docs: `docs/camera.md`; example: `examples/game_camera_example.cpp`; test: `CameraTest`
- **Animation** (roadmap Section E): `KeyframeTrack<T>` (float / Vec3, linear + step, sorted keys), `AnimationPose` (`floats`, `vectors`), `AnimationClip` (float/vec3 tracks, `sample`, duration from tracks, loop), `AnimationPlayer` (play/stop, time, speed, loop, finished), `AnimationStateMachine` (states, transitions with blend time, `setState`, `blendProgress`, pose), `blendPoses(a, b, t)` — `include/nova/Game/Animation.hpp`; docs: `docs/animation.md`; example: `examples/game_animation_example.cpp`; test: `AnimationTest`
- **Save game** (roadmap Section E): `SaveManager` — JSON save (`saveJson`/`loadJson`, envelope me format/slot/label/gameVersion/timestamp/checksum) aur binary save (`saveBinary`/`loadBinary`, `NOVASAVE` header), slots (`exists`, `info`, `list` naya pehle, `remove`, `clear`, `pathFor`/`binaryPathFor`), CRC32 checksum (`SaveManager::checksum`) — file me ched-chaad par load fail + `lastError()`, format version check, slot naam validation (`A-Z a-z 0-9 _ -`), `setGameVersion`/`setPrefix`/`setDirectory` — `include/nova/Game/SaveGame.hpp`; docs: `docs/savegame.md`; example: `examples/game_save_example.cpp`; test: `SaveGameTest`
- **Game input system** (roadmap Section E): `Input` — keyboard (`pressKey`/`releaseKey`/`setKey`, `keyDown`/`keyPressed`/`keyReleased`, `anyKeyDown`), mouse (`setMousePosition`, `mouseDelta`, `setMouseButton`, `addScroll`), gamepad (`setGamepadButton`, `setGamepadAxis`), typed `text()`, `beginFrame()`/`clear()`, `moveAxis()`, `keyName()` + mouse/gamepad names; `InputMap` + `Binding` — actions par kai bindings (key / mouse / gamepad button / axis, `scale`), `active`/`pressed`/`released`, `value()` (-1..1), `axis()`, deadzone (analog axis par) — `include/nova/Game/Input.hpp`; docs: `docs/input.md`; example: `examples/game_input_example.cpp`; test: `InputTest` (94 checks)
- **Asset manager** (roadmap Section E): `AssetManager` — root folder, `loadText`/`loadJson`/`loadBinary`/`load<T>`, path par cache (dobara load = wahi object), ref-counted `AssetHandle<T>` (`valid`, `get`, `useCount`, `path`, `error`), JSON manifest (naam -> path), hot reload (`setHotReload`, `reloadChanged()` — wahi handle naya data dikhata hai), custom loaders (`setLoader<T>`), `unload`/`clear`/`count`/`loaded` — `include/nova/Game/Assets.hpp`; docs: `docs/assets.md`; example: `examples/game_assets_example.cpp`; test: `AssetTest` (59 checks)
- **Game physics + pathfinding** (roadmap Section E ka physics/pathfinding block): `PhysicsWorld` + `Body` (circle / AABB, gravity, force/impulse, restitution, friction, damping, positional correction), free collision functions `Physics::circleCircle` / `boxBox` / `circleBox`, swept collisions `sweepCircleCircle` / `sweepBoxBox` / `sweepCircleBox`, `raycast()`; `NavGrid` (wall + tile cost, `fromRows`), `astar` / `dijkstra` / `bfs` with `PathOptions` (diagonal, corner cutting, heuristic weight), `lineOfSight`, `smoothPath`, `reachable`, `pathLength` — `include/nova/Game.hpp`; docs: `docs/physics.md`, `docs/pathfinding.md`; example: `examples/game_physics_example.cpp`; tests: `PhysicsTest` (82 checks), `PathfindingTest` (72)
- **Game engine core** (roadmap Section E ka engine block): `World` / `Entity` ECS (`create`, `destroy`, `add`/`emplace`/`get`/`has`/`remove`, `view<Ts...>`, `each<Ts...>`, `addSystem`/`update`), `GameLoop` (fixed timestep, accumulator, alpha, `maxFrameTime`, `maxUpdatesPerFrame`, `run()`), `Easing` (23 functions + `byName`/`names`), `Tween` / `TweenVec2` / `TweenVec3` (delay, loop, pingPong), `CountdownTimer`, `Cooldown`, `SceneNode` (parent/child, world transform, `toJson`/`fromJson` save/load) — `include/nova/Game.hpp`; docs: `docs/engine.md`; example: `examples/game_engine_example.cpp`; tests: `EcsTest` (58 checks), `GameLoopTest` (37), `TweenTest` (94), `SceneTest` (43)
- **Game math** (roadmap Section E ka pehla block): `Vec2`, `Vec3`, `Vec4`, `Mat3` (2D affine), `Mat4` (lookAt, perspective, orthographic, inverse), `Quaternion` (axis-angle, euler, slerp, fromTo, toMat4), `Transform` (T*R*S + inverse + combined), collision shapes `AABB`, `Sphere`, `Plane`, `Ray`, `OBB` (SAT, 15 axes) aur `PerlinNoise` / `SimplexNoise` (2D + 3D, fbm, turbulence) — `include/nova/Game.hpp`; docs: `docs/game.md`; example: `examples/game_math_example.cpp`; tests: `GameMathTest` (149 checks), `GameShapesTest` (83), `NoiseTest` (22)
- **Events**: `EventDispatcher` (`listen`, `once`, wildcard `user.*`, `dispatch`, `forget`, `forgetEvent`, `flush`, `listenerCount`, `totalListeners`, `events`) + `Event` (name + Json payload)
- **RateLimiter**: `RateLimiter` (per-key `attempt`, `hit`, `attempts`, `remaining`, `tooManyAttempts`, `availableIn`, `clear`) Cache ke upar, `RateLimitResult`, aur `Api::rateLimit(max, decay, limiter)` middleware (429 + `Retry-After`, `X-RateLimit-*` headers); `Cache::ttl(key)` bhi add hua
- **Cache**: `Cache` (memory + file driver, TTL, tags + `flushTag`, `remember`, `add`, `pull`, `increment`/`decrement`, `keys`, `count`), `CacheDriver`, `MemoryCache`, `FileCache`
- **`.env.example`** — apne project me copy karke `.env` banao (Laravel jaisa); docs: `docs/env.md`; `NOVA_PORT` na ho to platform ka `PORT` (Render) use hota hai
- **Auth / Jwt**: `Jwt::create`, `sign`, `verify`, `tryVerify`, `decode`, `decodeHeader`, `refresh` (HS256, `exp`/`nbf` check, `JwtError`)
- **`.env` defaults**: `Server` (`NOVA_HOST`, `NOVA_PORT`, `NOVA_SERVER_HEADER`, `NOVA_BACKLOG`, `NOVA_TIMEOUT`, `NOVA_MAX_BODY`, `NOVA_THREADS`, `NOVA_MAX_CONNECTIONS`, `NOVA_TLS_MODE`, `NOVA_TLS_CERT`, `NOVA_TLS_KEY`, `NOVA_BEHIND_PROXY`), `Session` (`NOVA_SESSION_LIFETIME`), `Http::Client` (`NOVA_CLIENT_TIMEOUT`, `NOVA_CLIENT_CONNECT_TIMEOUT`), `ThreadPool` (`NOVA_THREADS`), `Log` (`NOVA_LOG_LEVEL`) — sab `.env` se, code defaults fallback
- **Async**: `Future<T>` / `Promise<T>` (shared state, `get`, `waitFor`, `then`, `catchError`), `async()` (detached thread), `whenAll()`, `whenAny()`, `Task` (cancellable handle), `EventLoop` (`post`, `setTimeout`, `setInterval`, `run`, `runOnce`, `drain`, `stop`, `onError`)
- **Crypto**: `Sha256`, `Sha1`, `Md5`, `Hmac`, `Pbkdf2`, `Bcrypt`, `Argon2`, `Aes` + `AesCbc` / `AesCtr` / `AesGcm`, `Password`, `Crypto` helpers
- **Encoding**: `Base64`, `Base64Url`, `Hex`, `Url`, `Html`, `Punycode`
- **Random**: OS-entropy seeded `nova::Random` (ranges, choice, shuffle, token, uuid v4)
- **Thread**: `Thread`, `ThreadPool`, `Mutex` + `Lock`, `RWLock`, `ConditionVariable`, `Semaphore`, `Latch`, `Barrier`, `Once`, `Atomic<T>`
- **Result**: `Result<T, E>`, `Result<void, E>`, `Error`, `ResultError`
- **Format**: `Csv`, `Ini`, `Toml`, `Yaml`, `Xml`, `HtmlParser`, `Uri`, `QueryString`, `Mime`, `Gzip`, `Zip`, `Tar`, `Protobuf`, `Sql`, `Diff`
- **Time**: `Duration`, `Timer`, `Clock` (system + mock), `Timezone` (fixed / local / IANA)
- **Memory**: `ArenaAllocator`, `PoolAllocator`, `ObjectPool`, `SmallVector`, `RingBuffer`
- **Serial**: `BinaryWriter` / `BinaryReader`, `MessagePack`, `Cbor`, `Bson`
- `Argv` — command line parser
- `FileWatcher` — polling based file change detection
- `FileSystem::executablePath()`
- `Log::setJson()` (structured JSON logs), `Log::setLevelFromEnv()`, `logLevelFromString()`
- CMake presets, pkg-config file (`nova.pc`)

## [0.2.2] - 2026-12-26

### Added
- String module: `Str`, `StringBuilder`, `StringView`, `Path`, `Wildcard`, `Slug`
- Json module: `Json`, `JsonPointer`, `JsonPatch`, `JsonFile`, `JsonBuilder`, `JsonSchema`
- File module: `File`, `FileSystem`, `Directory`, `DirectoryIterator`, `DirectoryEntry`, `FileStatus`, `TempFile`
- Http module: `Server`, `Client`, `Router`, `Request`, `Response`, `Cookie`, `Session`, `WebSocket`, TLS/HTTPS
- Api layer (`nova::Api`, `Validator`, middleware), View (`Template`, `View`, `CppTemplate`)
- `Array`, `Map`, `Config`, `Regex`, `Test`, `Log`, `Date`, `Uuid`, `Version`, `Math`
