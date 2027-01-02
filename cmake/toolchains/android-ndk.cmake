# ---- Android NDK toolchain — Nova Framework ----
#
# Kaise use karein (Hinglish):
#
#   export ANDROID_NDK_HOME=$HOME/Android/Sdk/ndk/26.3.11579264
#
#   cmake -S . -B build-android -G Ninja \
#       -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/android-ndk.cmake \
#       -DANDROID_ABI=arm64-v8a \
#       -DANDROID_PLATFORM=android-24 \
#       -DNOVA_ENABLE_TLS=OFF -DNOVA_ENABLE_HTTP3=OFF \
#       -DNOVA_BUILD_TESTS=OFF -DNOVA_BUILD_EXAMPLES=OFF
#
#   cmake --build build-android
#
# Ya Gradle/Android Studio se (externalNativeBuild -> cmake -> arguments me
# -DCMAKE_TOOLCHAIN_FILE=... do; NDK ka apna android.toolchain.cmake bhi chalega).
#
# Ye file NDK ke apne android.toolchain.cmake ko include karti hai — sab
# standard ANDROID_* cache vars (ANDROID_ABI, ANDROID_PLATFORM, ANDROID_STL,
# ANDROID_NDK) wahi handle karta hai. Apna manual clang triple setup nahi,
# kyunki NDK har release me sysroot/layout badalta rehta hai.
#
# Supported ABI: arm64-v8a (default), armeabi-v7a, x86, x86_64.
# Minimum API: android-21 (Nova C++17 + std::filesystem ke liye 21+ chahiye).

# ---- NDK root dhoondo ----
# Pehle -DANDROID_NDK, phir env vars, phir common install paths.
if (NOT DEFINED ANDROID_NDK)
    if (DEFINED ENV{ANDROID_NDK_HOME})
        set(ANDROID_NDK "$ENV{ANDROID_NDK_HOME}")
    elseif (DEFINED ENV{ANDROID_NDK_ROOT})
        set(ANDROID_NDK "$ENV{ANDROID_NDK_ROOT}")
    elseif (DEFINED ENV{ANDROID_NDK})
        set(ANDROID_NDK "$ENV{ANDROID_NDK}")
    else ()
        message(FATAL_ERROR
                "ANDROID_NDK nahi mila. -DANDROID_NDK=/path/to/ndk/<version> do "
                "ya ANDROID_NDK_HOME export karo.")
    endif ()
endif ()

set(ANDROID_NDK "${ANDROID_NDK}" CACHE PATH "Android NDK root")
set(ANDROID_NDK_ROOT "${ANDROID_NDK}" CACHE PATH "Android NDK root (alias)")

# ---- NDK ka apna toolchain file ----
set(_nova_ndk_toolchain "${ANDROID_NDK}/build/cmake/android.toolchain.cmake")
if (NOT EXISTS "${_nova_ndk_toolchain}")
    message(FATAL_ERROR
            "NDK me android.toolchain.cmake nahi mila: ${_nova_ndk_toolchain}. "
            "ANDROID_NDK galat lag raha hai.")
endif ()

# ---- Defaults (user inhe -D se override kar sakta hai) ----
set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI (arm64-v8a, armeabi-v7a, x86, x86_64)")
set(ANDROID_PLATFORM "android-24" CACHE STRING "Minimum Android API level")
set(ANDROID_STL "c++_shared" CACHE STRING "STL (c++_shared ya c++_static)")
set(ANDROID_NDK "${ANDROID_NDK}" CACHE PATH "Android NDK root")

# NDK ke toolchain ko include karna hi kaam karta hai — ye CMAKE_C_COMPILER,
# sysroot, clang triple, linker flags sab khud set karta hai.
include("${_nova_ndk_toolchain}")

# ---- Nova ke liye extra ----
# NDK khud CMAKE_FIND_ROOT_PATH set karta hai; sirf package mode ONLY rakhte
# hain taaki host ka glibc-based package galti se na uth jaaye.
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Nova ka core C++17 hai — NDK r26+ ka clang 17 default hi C++17 support karta
# hai, par explicit rakhna safe hai.
set(CMAKE_CXX_STANDARD 17 CACHE STRING "Nova C++17 chahiye")
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Jis module me socket/Process hai wo Android par bhi ban jaata hai, par
# runtime par permissions chahiye — docs/mobile.md dekho.
