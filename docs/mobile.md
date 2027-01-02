# Mobile (Android NDK + iOS) build notes

Nova ka core portable C++17 hai. Mobile par build karne ke liye ek Android NDK
toolchain file repo me hai; iOS ke liye alag file ki zaroorat nahi (Xcode ka
apna toolchain kaafi hai).

## Android NDK

Toolchain file: `cmake/toolchains/android-ndk.cmake`

Ye NDK ke apne `build/cmake/android.toolchain.cmake` ko `include` karta hai —
clang triple, sysroot, linker flags sab NDK khud handle karta hai (manual clang
setup nahi karte, kyunki har NDK release me layout badalta rehta hai).

### Setup

```bash
export ANDROID_NDK_HOME=$HOME/Android/Sdk/ndk/26.3.11579264
```

`ANDROID_NDK_HOME`, `ANDROID_NDK_ROOT`, ya `ANDROID_NDK` — teeno me se koi bhi
env var chal jaata hai. Ya `-DANDROID_NDK=/path/to/ndk` pass kar do.

### Configure + build

```bash
cmake -S . -B build-android -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/android-ndk.cmake \
    -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-24 \
    -DNOVA_ENABLE_TLS=OFF \
    -DNOVA_ENABLE_HTTP3=OFF \
    -DNOVA_BUILD_TESTS=OFF \
    -DNOVA_BUILD_EXAMPLES=OFF

cmake --build build-android
```

### Cache variables (defaults)

| Variable | Default | Matlab |
|---|---|---|
| `ANDROID_ABI` | `arm64-v8a` | `arm64-v8a`, `armeabi-v7a`, `x86`, `x86_64` |
| `ANDROID_PLATFORM` | `android-24` | minimum API level (21+ chahiye) |
| `ANDROID_STL` | `c++_shared` | `c++_shared` ya `c++_static` |
| `ANDROID_NDK` | env se | NDK ka root |

`c++_shared` use kar rahe ho to APK me `libc++_shared.so` bhi jaa rahi hai — ye
normal hai (Gradle apne aap packaging kar deta hai).

### Gradle / Android Studio

`externalNativeBuild { cmake { arguments "-DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/android-ndk.cmake", ... } }`
me wahi arguments do. Ya NDK ka apna `android.toolchain.cmake` bhi chalega —
Nova ke liye koi special zaroorat nahi.

## iOS

iOS ke liye alag toolchain file nahi chahiye:

```bash
cmake -S . -B build-ios -G Xcode \
    -DCMAKE_SYSTEM_NAME=iOS \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
    -DNOVA_ENABLE_TLS=OFF -DNOVA_ENABLE_HTTP3=OFF \
    -DNOVA_BUILD_TESTS=OFF -DNOVA_BUILD_EXAMPLES=OFF

cmake --build build-ios --config Release
```

- Xcode ka apna clang toolchain use hota hai; `CMAKE_OSX_SYSROOT=iphoneos` (device)
  ya `iphonesimulator` (simulator) chahiye to do.
- `CMAKE_OSX_ARCHITECTURES=arm64` device ke liye; simulator arm64/x86_64.
- C++17 chahiye (`CMAKE_CXX_STANDARD 17`), jo Xcode ka clang default me deta hai —
  portable subset ke liye koi extra flag nahi.
- CMakeLists.txt `.env` se `NOVA_VERSION` padhta hai, isliye `.env` repo root par
  hone chahiye (hai).

## Portable modules (mobile par chalne chahiye)

Pure computation, koi OS-specific API nahi:

- core (`nova/nova.hpp` ke helpers, `Result`, `Signals`, `Events`)
- `Json` — parse/stringify, JsonPointer, JsonPatch, JsonSchema
- `Format`, `String` (`Str`, `StringBuilder`, `StringView`)
- `Crypto` — hashing/HMAC (platform CSPRNG se)
- `Math`, `Date`, `Time`, `Random`, `Money`
- containers — `Array`, `Map`, `Structures`
- `Encoding`, `Unicode`, `Regex`, `Version`, `Uuid`, `Translit`
- `Cache`, `RateLimiter`, `Config`, `Log` (sink apna do)

## Portable nahi / dhyan chahiye

| Module | Kyun |
|---|---|
| `Process` | Android/iOS par `fork`/`exec` allowed nahi (App Store policy + sandbox) |
| `Http::Server`, `Grpc::Server`, `Http3` | server socket — mobile app me background me band ho jaata hai; client ke liye `Http::Client` use karo |
| `File`, `FileSystem`, `Directory*`, `TempFile`, `FileWatcher` | paths sandboxed hain (Android app ka data dir / iOS Documents); `std::filesystem` chalta hai par absolute paths app ke sandbox me hi valid hain |
| `Terminal`, `Progress` | TTY nahi hota |
| `SystemInfo` | `/proc` Android par limited, iOS par nahi |
| `Ffmpeg`, `Ai::OnnxRuntime` | native external binaries/libraries — mobile ke liye alag se cross-build karni padengi |
| `Security` (TLS) | OpenSSL cross-build chahiye; isliye `NOVA_ENABLE_TLS=OFF` |

Android par network use karne ke liye `AndroidManifest.xml` me `INTERNET`
permission chahiye; iOS par ATS (App Transport Security) — HTTP ke liye exception.

## Status

Ye toolchain file syntax-wise CMake ka plain file hai (koi build sandbox me
verify nahi hua — NDK/iOS SDK yahan nahi hai). Pehli baar apni machine par
`cmake -S . -B build-android ...` chala ke confirm kar lena.
