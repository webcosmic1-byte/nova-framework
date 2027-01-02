# ---- Emscripten (WebAssembly) toolchain — Nova Framework ----
#
# Kaise use karein (Hinglish):
#
#   1) emsdk install + activate (ek hi baar):
#        git clone https://github.com/emscripten-core/emsdk.git
#        cd emsdk && ./emsdk install latest && ./emsdk activate latest
#        source ./emsdk_env.sh
#
#   2) Configure — do tareeke, dono chalte hain:
#        emcmake cmake -S . -B build-wasm -G Ninja \
#            -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/emscripten.cmake \
#            -DNOVA_ENABLE_TLS=OFF -DNOVA_ENABLE_HTTP3=OFF \
#            -DNOVA_BUILD_TESTS=OFF -DNOVA_BUILD_EXAMPLES=OFF
#
#      ya toolchain file seedha:
#        cmake -S . -B build-wasm -G Ninja \
#            -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/emscripten.cmake ...
#
#   Note: emcmake khud bhi CMAKE_TOOLCHAIN_FILE set karta hai (emsdk ka apna
#   Emscripten.cmake). Yahan hamara file usi ka minimal version hai — dono
#   me se koi ek hi use karo, warna CMake warning dega.
#
#   Dhyan: EMSCRIPTEN_ROOT (emsdk ka path) environment se aata hai ya
#   -DEMSCRIPTEN_ROOT=/path/to/emsdk/upstream/emscripten diya jaa sakta hai.
#
# Iske baad: docs/wasm.md padho — kaun se module wasm par chalte hain.

set(CMAKE_SYSTEM_NAME Emscripten)
set(CMAKE_SYSTEM_VERSION 1)

# Emscripten ka root — env var se, ya cache se (user -D se de sakta hai).
if (DEFINED ENV{EMSCRIPTEN} AND NOT DEFINED EMSCRIPTEN_ROOT)
    set(EMSCRIPTEN_ROOT "$ENV{EMSCRIPTEN}")
endif ()
if (NOT DEFINED EMSCRIPTEN_ROOT)
    if (DEFINED ENV{EMSDK})
        set(EMSCRIPTEN_ROOT "$ENV{EMSDK}/upstream/emscripten")
    else ()
        message(FATAL_ERROR
                "Emscripten nahi mila: EMSCRIPTEN_ROOT set karo "
                "(-DEMSCRIPTEN_ROOT=/path/to/emsdk/upstream/emscripten) "
                "ya emsdk_env.sh source karo.")
    endif ()
endif ()

# ---- Compilers: emcc / em++ / emar / emranlib ----
set(CMAKE_C_COMPILER   "${EMSCRIPTEN_ROOT}/emcc")
set(CMAKE_CXX_COMPILER "${EMSCRIPTEN_ROOT}/em++")
set(CMAKE_AR           "${EMSCRIPTEN_ROOT}/emar"     CACHE FILEPATH "Emscripten archiver")
set(CMAKE_RANLIB       "${EMSCRIPTEN_ROOT}/emranlib" CACHE FILEPATH "Emscripten ranlib")

# ---- Standard Emscripten cache vars ----
set(EMSCRIPTEN 1 CACHE BOOL "Emscripten target")
set(EMSCRIPTEN_GENERATE_BITCODE_STATIC_LIBRARIES OFF CACHE BOOL
        "Static libs ko .bc ke bajaye normal .a banao")

# ---- Target type: object/library search mode ----
set(CMAKE_FIND_ROOT_PATH "${EMSCRIPTEN_ROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# ---- Flags ----
# Emscripten me threads ke liye -pthread + SharedArrayBuffer chahiye; Nova ke
# Thread module wasm par as-is nahi chalta (docs/wasm.md dekho).
set(CMAKE_C_FLAGS_INIT   "-sALLOW_MEMORY_GROWTH=1")
set(CMAKE_CXX_FLAGS_INIT "-sALLOW_MEMORY_GROWTH=1")

# EXE/DLL link flags: runtime methods export + memory growth.
# EXPORTED_RUNTIME_METHODS me wo helpers hain jo JS se call karne hote hain
# (HEAP* views, UTF8 <-> string conversion, ccall/cwrap).
set(CMAKE_EXE_LINKER_FLAGS_INIT
        "-sALLOW_MEMORY_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=['ccall','cwrap','HEAPU8','HEAP32','UTF8ToString','stringToUTF8','lengthBytesUTF8'] -sMODULARIZE=0")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${CMAKE_EXE_LINKER_FLAGS_INIT}")

# Emscripten ke outputs .js hote hain; CMAKE_EXECUTABLE_SUFFIX ko .js par
# chhod dete hain taaki CMake ka suffix logic confuse na ho.
set(CMAKE_EXECUTABLE_SUFFIX ".js")
