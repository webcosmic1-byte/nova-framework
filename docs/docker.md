# Docker (image + devcontainer + Codespaces)

Repo root me `Dockerfile` aur `.devcontainer/devcontainer.json` hain. Dono ek hi
build stage use karte hain, isliye local Docker aur VS Code/Codespaces ka
experience same rehta hai.

## Dockerfile ke stages

Do stage hain:

| Stage | Base | Kya hota hai |
|---|---|---|
| `build` | `ubuntu:24.04` | `build-essential`, `cmake`, `ninja-build`, `g++`, `git`, `ca-certificates` install; configure + build + `ctest`; phir `cmake --install --prefix /opt/nova` |
| `runtime` | `ubuntu:24.04` | sirf `libstdc++6` + `ca-certificates`, ek non-root user `nova` (uid 1000), aur `/opt/nova` me installed headers + library |

Configure flags (CMakeLists.txt ke exact option naam):

```
-DCMAKE_BUILD_TYPE=Release
-DNOVA_ENABLE_TLS=OFF
-DNOVA_ENABLE_HTTP3=OFF
-DNOVA_BUILD_TESTS=ON
-DNOVA_BUILD_EXAMPLES=OFF
```

TLS/HTTP3 band kyun? Kyunki unke liye OpenSSL / picoquic ka fetch chahiye —
image bhaari ho jaati hai aur build network par depend karta hai. Chahiye to
`--build-arg` se on kar lo:

```
docker build -t nova:tls --build-arg NOVA_ENABLE_TLS=ON .
```

Dhyan rahe: configure ke waqt CMakeLists.txt nlohmann json GitHub se fetch karta
hai, isliye build stage ko network chahiye (default behaviour).

Runtime stage ka default command `bash` hai — ye ek library image hai, koi
server nahi chalta. Installed package ka prefix `/opt/nova` hai, aur
`CMAKE_PREFIX_PATH` / `PKG_CONFIG_PATH` env me already set hain.

## Image build karna

```bash
# poora image (build + runtime)
docker build -t nova:local .

# sirf build stage (devcontainer isi ko use karta hai)
docker build --target build -t nova:build .
```

## Image run karna

```bash
# andar ghus ke dekhna
docker run --rm -it nova:local bash

# apna project image ke installed Nova ke against build karna
docker run --rm -v "$PWD:/work" -w /work nova:local \
    bash -c 'cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=/opt/nova && cmake --build build'

# pkg-config se check
docker run --rm nova:local bash -c 'pkg-config --cflags --libs nova'
```

Apne CMake project me `find_package` se use karna:

```cmake
find_package(Nova REQUIRED)
target_link_libraries(mytarget PRIVATE Nova::nova)
```

## Devcontainer / Codespaces

`.devcontainer/devcontainer.json` repo root ka `Dockerfile` use karta hai, par
`target: build` (poora toolchain wala stage) — taaki `cmake`, `ninja`, `g++`
container me pehle se hon.

- **VS Code local:** repo kholo → command palette → *Dev Containers: Reopen in Container*.
- **GitHub Codespaces:** repo → *Code* → *Codespaces* → *Create codespace*. Out of
  the box chal jaata hai, koi extra setup nahi — devcontainer.json khud pick hota hai.

Container khulte hi `postCreateCommand` ye configure kar deta hai:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DNOVA_ENABLE_TLS=OFF -DNOVA_ENABLE_HTTP3=OFF \
    -DNOVA_BUILD_TESTS=ON -DNOVA_BUILD_EXAMPLES=OFF
```

Recommended extensions already list me hain: `ms-vscode.cpptools`,
`ms-vscode.cmake-tools` (aur `twxs.cmake`, cpptools-extension-pack).

Ports 8080 aur 3000 forward kiye hue hain — apna Nova dev server chala ke
browser se hit kar sakte ho.

## `.dockerignore`

Build context chhota rakhne ke liye `build/`, `build-*/`, `install/`, `dist/`,
`.git/`, `_deps/`, `*.zip`, `*.o/*.a/*.exe` type outputs, editor aur OS junk
ignore hote hain.

Ek dhyan ki baat: Dockerfile jin folders ko `COPY` karta hai (`src/`,
`include/`, `tests/`, `cmake/`, `examples/`, `tools/`, `resources/`, `.env`)
unhe `.dockerignore` me ignore **nahi** karna — warna `COPY` fail karega.

## Docker sandbox me hai ya nahi

Is repo ke sandbox me `docker` binary nahi hai, isliye `docker build` yahan
verify nahi hua. Dockerfile ko CMakeLists.txt ke options ke against by-eye
check kiya gaya hai (exact `-D` naam match karte hain). Apne machine par ek baar
`docker build -t nova:local .` chala ke confirm kar lena.
