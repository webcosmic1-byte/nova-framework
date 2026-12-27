# Changelog

Nova ke badlav yahan likhe jaate hain (Keep a Changelog format).

## [Unreleased]

### Added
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
