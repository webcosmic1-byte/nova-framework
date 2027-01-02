# ---- Nova Framework — multi-stage Docker image ----
#
# Kaise use karein (Hinglish):
#   docker build -t nova:local .
#   docker run --rm nova:local                       # ctest ka result dikhta hai
#   docker run --rm -it nova:local bash              # andar ghus ke khel sakte ho
#   docker run --rm -v "$PWD:/work" nova:local ...   # apna code mount karke
#
# Do stage hain:
#   1) "build"   — poora toolchain (cmake, ninja, g++, git), configure + build + ctest
#   2) "runtime" — sirf install hua library + headers, chhota aur non-root
#
# Dhyan rahe: CMakeLists.txt configure ke waqt nlohmann json GitHub se fetch karta
# hai (NOVA_FETCH_* nahi, default behaviour), isliye build stage ko network chahiye.
# TLS/HTTP3 band hain — unke liye OpenSSL/picoquic ka fetch chahiye jo image ko
# bhaari aur network-dependent bana deta. Chahiye to --build-arg se on kar lo.

# =============== Stage 1: build ===============
FROM ubuntu:24.04 AS build

ARG DEBIAN_FRONTEND=noninteractive

LABEL org.opencontainers.image.title="nova-framework (build stage)" \
      org.opencontainers.image.description="Nova C++17 framework — build + test image" \
      org.opencontainers.image.source="https://github.com/nova-framework/nova-framework"

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        ninja-build \
        g++ \
        git \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src

# Pehle sirf build definition copy karte hain — baad me source badle to
# dependency/toolchain layer cache se aa jaati hai (cache-friendly).
COPY CMakeLists.txt ./
COPY cmake/ ./cmake/
COPY include/ ./include/
COPY src/ ./src/
COPY tests/ ./tests/
COPY .env ./
COPY .env.example ./

# Baaki sab (examples, tools, docs, resources) bhi chahiye ho to:
#   docker build --target build ...
# Yahan examples OFF hain isliye copy nahi kiye.
COPY examples/ ./examples/
COPY tools/ ./tools/
COPY resources/ ./resources/

ARG NOVA_BUILD_TYPE=Release
ARG NOVA_ENABLE_TLS=OFF
ARG NOVA_ENABLE_HTTP3=OFF
ARG NOVA_BUILD_TESTS=ON
ARG NOVA_BUILD_EXAMPLES=OFF

# Ye -D naam CMakeLists.txt ke option() se exactly match karte hain.
RUN cmake -S . -B build -G Ninja \
        -DCMAKE_BUILD_TYPE=${NOVA_BUILD_TYPE} \
        -DNOVA_ENABLE_TLS=${NOVA_ENABLE_TLS} \
        -DNOVA_ENABLE_HTTP3=${NOVA_ENABLE_HTTP3} \
        -DNOVA_BUILD_TESTS=${NOVA_BUILD_TESTS} \
        -DNOVA_BUILD_EXAMPLES=${NOVA_BUILD_EXAMPLES} \
    && cmake --build build \
    && ctest --test-dir build --output-on-failure --timeout 180

# Install ko alag prefix me rakhte hain taaki runtime stage sirf wahi copy kare.
RUN cmake --install build --prefix /opt/nova

# =============== Stage 2: runtime ===============
FROM ubuntu:24.04 AS runtime

ARG DEBIAN_FRONTEND=noninteractive

LABEL org.opencontainers.image.title="nova-framework" \
      org.opencontainers.image.description="Nova C++17 framework — installed headers + static lib" \
      org.opencontainers.image.version="0.2.2"

# Runtime ko sirf libstdc++ chahiye (build-essential nahi).
RUN apt-get update && apt-get install -y --no-install-recommends \
        libstdc++6 \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --create-home --shell /bin/bash --uid 1000 nova

COPY --from=build /opt/nova /opt/nova

# Installed package ka prefix: CMake me find_package(Nova) ke liye
# -DCMAKE_PREFIX_PATH=/opt/nova, ya pkg-config ke liye PKG_CONFIG_PATH.
ENV CMAKE_PREFIX_PATH=/opt/nova \
    PKG_CONFIG_PATH=/opt/nova/lib/pkgconfig

USER nova
WORKDIR /home/nova

# Default: image kuch "chalata" nahi, ye ek library image hai.
# Apna program build karne ke liye:
#   docker run --rm -v "$PWD:/work" -w /work nova:local \
#       bash -c 'cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=/opt/nova && cmake --build build'
CMD ["bash"]
