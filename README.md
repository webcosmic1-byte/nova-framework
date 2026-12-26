# nova-framework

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
        GIT_TAG        v0.2.0)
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
| `<nova/View/Template.hpp>` | `nova::Template` | Blade-style templates (`views/*.nova`, `.tpl` aur `.html` bhi chalta hai): `{{ }}`, `{!! !!}`, `@if`, `@foreach`, `@for`, `@while`, `@set`, `@include` |
| `<nova/View/View.hpp>` | `nova::View` | template + data: `with()`, `share()`, `render()`, `toResponse()` |
| `<nova/View/CppTemplate.hpp>` | `nova::CppTemplate` | HTML ke andar `@cpp{ ... }` blocks -> C++ source (build ke waqt `nova-tpl` se) |
| `<nova/Array.hpp>` | `nova::Array` | Laravel Collection jaisa list: map, filter, sort, groupBy, pluck, join, chunk, zip, ... |
| `<nova/Map.hpp>` | `nova::Map` | key-value map: get/set/has/merge/filter/map/only/except/flip |
| `<nova/Config.hpp>` | `nova::Config` | config JSON files (dot notation) + `.env` load/env helpers |
| `<nova/Regex.hpp>` | `nova::Regex` | regex wrapper: matches, find, findAll, groups, replace, split |
| `<nova/Test.hpp>` | `nova::Test` | chhote assert macros: `NOVA_CHECK`, `NOVA_CHECK_EQ`, `NOVA_CHECK_THROWS`, `NOVA_TEST_MAIN` |

## Folder layout

```
include/nova/          public headers   ->  #include <nova/Math.hpp>
src/                   implementations (built into the `nova` library)
tests/                 self-check programs (one executable per file, run by CTest)
cmake/                 CMake package config (NovaConfig.cmake.in)
```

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

## Requirements

- C++17 compiler (GCC 9+, Clang 10+, MSVC 2019+)
- CMake 3.16+
- Network on the first configure only, to fetch nlohmann/json v3.11.3
- OpenSSL (libssl-dev / openssl-devel) — sirf HTTPS (TLS) ke liye; `-DNOVA_ENABLE_TLS=OFF` se band kar sakte ho.
  OpenSSL aur nlohmann dono library ke andar hi rehte hain: public headers me unka koi include nahi aata,
  user ko unka include path ya link nahi milta.

## License

MIT — see [LICENSE](LICENSE).
