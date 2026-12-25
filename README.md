# nova-framework

Nova is a C++17 framework for building web apps, APIs and desktop apps.
Everything lives in the `nova` namespace.

## Folder layout

```
include/nova/          public headers   ->  #include <nova/Math.hpp>
    Math.hpp
    String/
        Str.hpp
        StringBuilder.hpp
        StringView.hpp
        Path.hpp
        Wildcard.hpp
        Slug.hpp
src/                   implementations (built into the `nova` library)
tests/                 self-check programs (one executable per file, run by CTest)
```

## Build and test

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

`skeleton` ke `CMakeLists.txt` me ye dalna zaruri hai:

```cmake
find_package(Nova REQUIRED)                       # install ke baad (prefix CMAKE_PREFIX_PATH me do)

add_executable(animeverse src/main.cpp)
target_link_libraries(animeverse PRIVATE Nova::nova)
```

Phir code me sirf:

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
| `<nova/Json/Json.hpp>` | `nova::Json` | JSON value: parse, dump, access, patch, diff (nlohmann ke upar layer) |
| `<nova/Json/JsonPointer.hpp>` | `nova::JsonPointer` | RFC 6901 pointer: `/users/0/name`, back, pushBack |
| `<nova/Json/JsonPatch.hpp>` | `nova::JsonPatch` | RFC 6902 patch + RFC 7396 merge patch (diff / apply / mergePatch) |
| `<nova/Json/JsonFile.hpp>` | `nova::JsonFile` | read / write a JSON file |
| `<nova/Json/JsonBuilder.hpp>` | `nova::JsonBuilder` | fluent builder: `JsonBuilder::object().set("a", 1).build()` |
| `<nova/Json/JsonSchema.hpp>` | `nova::JsonSchema` | JSON Schema check: `validate()`, `errors()`, `check(value, schema)` |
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
| `<nova/Json/JsonError.hpp>` | `nova::JsonError` | error family: JsonParseError, JsonTypeError, JsonRangeError, ... |
