# WebAssembly (Emscripten) target

Nova ko WebAssembly me build karne ke liye ek toolchain file hai:
`cmake/toolchains/emscripten.cmake`. Ye Emscripten ke apne `Emscripten.cmake`
ka minimal version hai — `emcc`/`em++`/`emar`/`emranlib` wrappers, `EMSCRIPTEN`
cache var, aur linker flags (`-sALLOW_MEMORY_GROWTH`,
`-sEXPORTED_RUNTIME_METHODS`).

## Setup (ek hi baar)

```bash
git clone https://github.com/emscripten-core/emsdk.git
cd emsdk
./emsdk install latest
./emsdk activate latest
source ./emsdk_env.sh
```

`source` ke baad `EMSDK` env set hota hai; toolchain file wahi se
`EMSCRIPTEN_ROOT` nikaal leti hai (`$EMSDK/upstream/emscripten`). Ya
`-DEMSCRIPTEN_ROOT=/path/to/emsdk/upstream/emscripten` de sakte ho.

## Configure + build

```bash
emcmake cmake -S . -B build-wasm -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/emscripten.cmake \
    -DNOVA_ENABLE_TLS=OFF \
    -DNOVA_ENABLE_HTTP3=OFF \
    -DNOVA_BUILD_TESTS=OFF \
    -DNOVA_BUILD_EXAMPLES=OFF

cmake --build build-wasm
```

Ya `emcmake` ke bina (seedha toolchain file):

```bash
cmake -S . -B build-wasm -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/emscripten.cmake \
    -DNOVA_ENABLE_TLS=OFF -DNOVA_ENABLE_HTTP3=OFF \
    -DNOVA_BUILD_TESTS=OFF -DNOVA_BUILD_EXAMPLES=OFF
```

Dhyan: `emcmake` khud bhi `CMAKE_TOOLCHAIN_FILE` set karta hai (emsdk ka apna).
Dono me se ek hi tareeka use karo — warna CMake warning dega ki toolchain file
overridden ho rahi hai.

Tests/Examples OFF kyun? Kyunki test binaries sockets/filesystem par bhi depend
karte hain, jo wasm par default me nahi hain. Pehle core library port karo, phir
alag se tests try karo.

## Kya kaam karega (umeed hai)

Ye sab pure computation hai — koi OS call nahi, isliye wasm par chalna chahiye:

- `nova::Json` (parse/stringify) — core data model
- `nova::Str`, `nova::StringBuilder`, `nova::StringView` (String module)
- `nova::Format` / formatting helpers
- containers: `nova::Array`, `nova::Map`, `nova::Structures`
- `nova::Math`, `nova::Random` (kernel entropy wala hissa nahi), `nova::Date`
- `nova::Encoding`, `nova::Unicode`, `nova::Regex` (std::regex par based)
- `nova::Version`, `nova::Uuid` (v3/v4/v5 — entropy source par depend karta hai)
- `nova::Result`, `nova::Signals`, `nova::Events` (in-memory)

## Kya as-is compile nahi hoga

Ye module OS ke syscalls/sockets par jaate hain, Emscripten ke default sandbox me
inhe `-sUSE_PTHREADS` / PROXY_TO_PTHREAD / Asyncify jaise flags ke bina nahi
chalte:

| Module | Kya problem hai |
|---|---|
| `nova::Http::Server`, `nova::Http::Client` | POSIX/WinSock sockets (`sys/socket.h`) |
| `nova::Http3` (`QuicTransport`) | UDP sockets + picoquic |
| `nova::Grpc::Server` | TCP sockets + HTTP/2 framing |
| `nova::Database` (`SocketStream`) | sockets |
| `nova::Process` | `fork`/`exec`/`popen` — wasm me process concept hi nahi |
| `nova::Thread`, `nova::ThreadPool` | `std::thread` → `-pthread` + SharedArrayBuffer chahiye |
| `nova::File`, `FileSystem`, `Directory*`, `TempFile`, `FileWatcher` | `std::filesystem` — MEMFS/IDBFS mount ke bina kuch nahi |
| `nova::Terminal`, `nova::Progress` | TTY ioctl |
| `nova::SystemInfo` | `/proc`, `sysconf` |
| `nova::Log` (file sink) | filesystem |
| `nova::Ffmpeg` | ffmpeg external binary spawn |
| `nova::Ai::OnnxRuntime` | native onnxruntime library |
| `nova::Security` (TLS) | OpenSSL — wasm build alag hai |

Agar sirf core chahiye to poore library ko wasm me build karne ke bajaye ek
chhota target banao jo sirf portable `.cpp` files le (Json, String, Format,
Array, Map, Math, Date, Encoding, Unicode, Regex, Version, Uuid, Result).
CMakeLists.txt me iske liye `if (EMSCRIPTEN)` guard daalna padega — wo change
abhi **nahi** kiya gaya hai (dekho "Abhi kya nahi hua" neeche).

## Abhi kya nahi hua (honest status)

- **CI me koi emsdk job nahi hai.** Ye target sirf toolchain file ke roop me
  hai; wasm build CI me test nahi hota. Yani upar ki "kaam karega" list theory
  hai, verified nahi.
- CMakeLists.txt me `EMSCRIPTEN` guard nahi hai — poora library wasm me
  configure karte waqt socket/filesystem wale sources par fail karega.
  `src/Http/Server.cpp` type files ko `if (NOT EMSCRIPTEN)` me daalna padega.
- `-sEXPORTED_RUNTIME_METHODS` me abhi `ccall`, `cwrap`, `HEAPU8`, `HEAP32`,
  `UTF8ToString`, `stringToUTF8`, `lengthBytesUTF8` export hote hain. Apna
  binding chahiye to toolchain file me add karo.

## Baad me CI job kaise add kare

`.github/workflows/ci.yml` me ek alag job:

```yaml
  wasm:
    runs-on: ubuntu-latest
    continue-on-error: true   # jab tak guard nahi lagta, red na kare
    steps:
      - uses: actions/checkout@v4
      - uses: mymindstorm/setup-emsdk@v14
        with:
          version: latest
      - name: Configure (wasm)
        run: cmake -S . -B build-wasm -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/emscripten.cmake -DNOVA_ENABLE_TLS=OFF -DNOVA_ENABLE_HTTP3=OFF -DNOVA_BUILD_TESTS=OFF -DNOVA_BUILD_EXAMPLES=OFF
      - name: Build (wasm)
        run: cmake --build build-wasm
```

Pehle `EMSCRIPTEN` guard CMakeLists.txt me daalo, tab `continue-on-error` hatao.
