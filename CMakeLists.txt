cmake_minimum_required(VERSION 3.16)

# ---- version: repo root ke .env se (NOVA_VERSION=0.2.2) ----
# .env hi single source of truth hai; hardcode kahin nahi.
set(NOVA_VERSION "0.2.2")
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.env")
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/.env" NOVA_ENV_LINES)
    foreach (line IN LISTS NOVA_ENV_LINES)
        if (line MATCHES "^[ \t]*NOVA_VERSION[ \t]*=[ \t]*(.+)$")
            string(STRIP "${CMAKE_MATCH_1}" NOVA_VERSION)
            string(REGEX REPLACE "^[\"']|[\"']$" "" NOVA_VERSION "${NOVA_VERSION}")
        endif ()
    endforeach ()
endif ()
message(STATUS "Nova: version ${NOVA_VERSION} (.env se)")

# C bhi chahiye: SQLite ka amalgamation (sqlite3.c) C me hai.
# Agar user ne sirf CXX compiler diya (e.g. zig/clang wrapper) to C ke liye bhi
# wahi use karo — warna CMake default `cc` dhoondhta hai jo kahin install nahi hai.
if (NOT DEFINED CMAKE_C_COMPILER AND DEFINED CMAKE_CXX_COMPILER)
    set(CMAKE_C_COMPILER "${CMAKE_CXX_COMPILER}")
endif ()

project(nova-framework
        VERSION ${NOVA_VERSION}
        DESCRIPTION "Nova - C++ web framework"
        LANGUAGES C CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# ---- nova_add_views(): template -> .cpp ka ready-made CMake integration ----
# Installed Nova me bhi yahi file jaati hai (NovaConfig.cmake use include karta hai).
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(NovaViews)

# ---- Third-party: nlohmann json ----
# Repo me nahi rakha jata; CMake configure karte waqt GitHub se aata hai.
# PRIVATE hai: sirf Nova ke andar (src/Json/Json.cpp) use hota hai,
# user ko include path nahi milta, isliye wo use access nahi kar sakta.
include(FetchContent)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
        nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.11.3
        GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# ---- Third-party: cpp-httplib (HTTP client, private) ----
# Sirf src/Http/Client.cpp me include hota hai. Public headers me nahi aata,
# user ko iska include path nahi milta (nlohmann/OpenSSL ki tarah hi chhupa hai).
# FetchContent_Populate (single-arg) CMake 4.x me deprecated hai (CMP0169), isliye
# FetchContent_MakeAvailable use karte hain. SOURCE_SUBDIR nonexistent rakha hai
# taaki httplib ka apna CMakeLists add_subdirectory na ho (hume sirf header chahiye).
set(HTTPLIB_INSTALL OFF CACHE BOOL "" FORCE)
set(HTTPLIB_COMPILE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
        cpp_httplib
        GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
        GIT_TAG v0.20.1
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR "cmake/nova-unused-subdir"
)
FetchContent_MakeAvailable(cpp_httplib)
# MakeAvailable ne ${cpp_httplib_SOURCE_DIR} set kar diya hai (header wahi se aata hai)

# ---- Third-party: SQLite (amalgamation, public domain) ----
# Repo me nahi rakha jata: configure karte waqt sirf sqlite3.c + sqlite3.h aate hain.
# Ek chhoti static library (nova_sqlite) banti hai jo sirf Nova ke andar link hoti
# hai (PRIVATE) — user ko sqlite3.h include nahi karna padta, wo <nova/Database.hpp>
# use karta hai.
#
# NOTE: repo me CMakeLists nahi hai (sirf amalgamation files), isliye SOURCE_SUBDIR
# nonexistent rakha hai taaki add_subdirectory na ho.
FetchContent_Declare(
        nova_sqlite_src
        GIT_REPOSITORY https://github.com/azadkuh/sqlite-amalgamation.git
        GIT_TAG 15d0ff10ebc7e7225eced1de84bb52137000899b
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR "cmake/nova-unused-subdir"
)
FetchContent_MakeAvailable(nova_sqlite_src)

add_library(nova_sqlite STATIC ${nova_sqlite_src_SOURCE_DIR}/sqlite3.c)

target_include_directories(nova_sqlite PUBLIC ${nova_sqlite_src_SOURCE_DIR})

# SQLite ka code third-party hai: uske warnings hamare nahi, isliye chup.
target_compile_options(nova_sqlite PRIVATE
        $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-w -x c>
        $<$<C_COMPILER_ID:MSVC>:/w>)

# Windows par sqlite ko bhi winsock/threade nahi chahiye (pure C, stdlib kaafi hai).

# ---- Chhota (minimal / embedded) build: NOVA_MINIMAL ----
# Ek hi switch jo bhaari optional cheezein band kar deta hai (dekho docs/embedded.md):
#   NOVA_ENABLE_HTTP3       OFF  (picoquic/picotls fetch hi nahi hota)
#   NOVA_ENABLE_TLS         OFF  (OpenSSL dhoondha hi nahi jaata)
#   NOVA_ENABLE_ONNXRUNTIME OFF  (ONNX Runtime wrapper stub mode me)
#   + NOVA_FEATURE_HTTP3/TLS/AI = 0 compile definitions
#
# Option OFF (default) ho to neeche ka kuch bhi nahi chalta — purana behaviour
# bilkul waisa hi rehta hai. Block ko yahan (library banne se pehle) rakha hai
# kyunki NOVA_ENABLE_HTTP3 ka asar neeche 100 line baad padta hai; isliye
# definitions `add_compile_definitions` se jaati hain (is directory ke saare
# targets par lagti hain, jismein `nova` bhi hai).
option(NOVA_MINIMAL "Chhota build: heavy optional modules off" OFF)
if (NOVA_MINIMAL)
    set(NOVA_ENABLE_HTTP3 OFF CACHE BOOL "" FORCE)
    set(NOVA_ENABLE_TLS OFF CACHE BOOL "" FORCE)
    set(NOVA_ENABLE_ONNXRUNTIME OFF CACHE BOOL "" FORCE)
    add_compile_definitions(
            NOVA_FEATURE_HTTP3=0
            NOVA_FEATURE_TLS=0
            NOVA_FEATURE_AI=0)
    message(STATUS "Nova: NOVA_MINIMAL=ON -> HTTP3/TLS/ONNXRUNTIME OFF, NOVA_FEATURE_HTTP3/TLS/AI=0")
endif ()

# ---- Third-party: picoquic + picotls (asli QUIC transport, HTTP/3 ke liye) ----
# picoquic (MIT, private-octopus) ek chhoti C library hai jo QUIC (RFC 9000/9001/9002)
# ka poora implementation deti hai; TLS 1.3 ke liye picotls (MIT, h2o) chahiye.
# picoquic ka CMakeLists khud PICOQUIC_FETCH_PTLS=ON par picotls fetch kar leta hai,
# isliye repo me kuch nahi rakha jata.
#
# OpenSSL sandbox/CI me nahi hota, isliye WITH_OPENSSL=OFF -> picotls ka
# "minicrypto" backend (cifra + micro-ecc, pure C, ECDSA P-256 / Ed25519 / AES-GCM).
#
# Sab kuch PRIVATE: picoquic ka koi header public headers me nahi aata
# (nlohmann/json, cpp-httplib, sqlite ki tarah hi chhupa hua hai).
#
# Band karna ho to: -DNOVA_ENABLE_HTTP3=OFF (HTTP/3 ka protocol layer to rehta hi
# hai, sirf asli QUIC transport nahi banta -> QuicServer/QuicClient stubs ban jate hain).
option(NOVA_ENABLE_HTTP3 "HTTP/3 over real QUIC (picoquic + picotls, fetch at configure time; OFF = force off)" ON)

set(NOVA_HTTP3_ACTIVE OFF)

if (NOVA_ENABLE_HTTP3)
    # picotls apne CMakeLists me FIND_PACKAGE(PkgConfig REQUIRED) karta hai. Kai
    # machines par pkg-config hota hi nahi (GitHub ka Windows runner), aur jahan
    # "pkg-config.bat" (Strawberry Perl) milta bhi hai wahan CMake ka FindPkgConfig
    # usko reject kar deta hai -> configure "Could NOT find PkgConfig" par ruk jaata.
    #
    # Isliye detection par bharosa nahi karte: HTTP/3 ON hone par hamesha apna
    # FindPkgConfig.cmake shim module likh kar CMAKE_MODULE_PATH me sabse pehle
    # rakhte hain. Wo PkgConfig ko "mila hua" maanta hai aur saare pkg_check_modules
    # ko "not found" bolta hai — picotls ke liye BROTLI etc. optional hain
    # (WITH_BROTLI=OFF hai). Nova khud pkg-config use nahi karta, isliye shadow
    # karne se kuch aur nahi tootta.
    set(NOVA_CMAKE_MODULES_DIR "${CMAKE_BINARY_DIR}/nova-cmake-modules")
    file(MAKE_DIRECTORY "${NOVA_CMAKE_MODULES_DIR}")
    file(WRITE "${NOVA_CMAKE_MODULES_DIR}/FindPkgConfig.cmake"
            "# Nova shim: pkg-config ki zaroorat nahi -> sab optional deps 'not found'.\n"
            "set(PkgConfig_FOUND TRUE)\n"
            "set(PkgConfig_VERSION \"1.0\")\n"
            "set(PKG_CONFIG_VERSION_STRING \"1.0\")\n"
            "set(PKG_CONFIG_EXECUTABLE \"\" CACHE FILEPATH \"pkg-config (Nova shim: nahi chahiye)\" FORCE)\n"
            "macro(pkg_check_modules _nova_prefix)\n"
            "    set(\${_nova_prefix}_FOUND FALSE)\n"
            "    set(\${_nova_prefix}_LIBRARIES \"\")\n"
            "    set(\${_nova_prefix}_INCLUDE_DIRS \"\")\n"
            "endmacro()\n"
            "macro(pkg_search_module _nova_prefix)\n"
            "    set(\${_nova_prefix}_FOUND FALSE)\n"
            "endmacro()\n"
            "macro(pkg_get_variable _nova_out _nova_mod _nova_var)\n"
            "    set(\${_nova_out} \"\")\n"
            "endmacro()\n")
    list(PREPEND CMAKE_MODULE_PATH "${NOVA_CMAKE_MODULES_DIR}")
    message(STATUS "Nova: FindPkgConfig shim module use hoga (pkg-config ki zaroorat nahi)")

    # picoquic/picotls ke apne tests, demo, benchmark, log tools band — hume sirf
    # core library chahiye.
    set(picoquic_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(BUILD_PICO_SIM OFF CACHE BOOL "" FORCE)
    set(BUILD_DEMO OFF CACHE BOOL "" FORCE)
    set(BUILD_PQBENCH OFF CACHE BOOL "" FORCE)
    set(BUILD_LOGLIB OFF CACHE BOOL "" FORCE)
    set(BUILD_LOGREADER OFF CACHE BOOL "" FORCE)
    set(BUILD_HTTP OFF CACHE BOOL "" FORCE)
    # Crypto backend: OpenSSL nahi, picotls ka minicrypto (pure C).
    set(WITH_OPENSSL OFF CACHE BOOL "" FORCE)
    set(WITH_MBEDTLS OFF CACHE BOOL "" FORCE)
    set(WITH_AEGIS OFF CACHE BOOL "" FORCE)
    set(WITH_FUSION OFF CACHE BOOL "" FORCE)
    set(WITH_BROTLI OFF CACHE BOOL "" FORCE)
    set(WITH_DTRACE OFF CACHE BOOL "" FORCE)
    set(PICOQUIC_FETCH_PTLS ON CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    # picoquic picotls ko apne tag par fetch karta hai; hum picoquic ko pin karte hain.
    FetchContent_Declare(
            nova_picoquic
            GIT_REPOSITORY https://github.com/private-octopus/picoquic.git
            GIT_TAG e38a107d8c5b3589001a5b50a136e88f38daf78e
    )
    FetchContent_MakeAvailable(nova_picoquic)

    if (TARGET picoquic-core)
        set(NOVA_HTTP3_ACTIVE ON)
        # third-party code hai: uske warnings hamare nahi.
        target_compile_options(picoquic-core PRIVATE
                $<$<COMPILE_LANGUAGE:C>:-w>
                $<$<COMPILE_LANGUAGE:CXX>:-w>)
        if (TARGET picotls-core)
            target_compile_options(picotls-core PRIVATE -w)
        endif ()
        if (TARGET picotls-minicrypto)
            target_compile_options(picotls-minicrypto PRIVATE -w)
        endif ()
        # Windows par picoquic/picotls ke headers `#ifdef _WINDOWS` dekhte hain (apna
        # VS project ye define karta hai, CMake nahi karta) — MSVC par ye define
        # na ho to wo POSIX headers (arpa/inet.h) include karne lagte hain aur
        # build fail hota hai. Isliye yahan _WINDOWS de dete hain.
        if (WIN32)
            target_compile_definitions(picoquic-core PRIVATE _WINDOWS)
            if (TARGET picotls-core)
                target_compile_definitions(picotls-core PRIVATE _WINDOWS)
            endif ()
            if (TARGET picotls-minicrypto)
                target_compile_definitions(picotls-minicrypto PRIVATE _WINDOWS)
            endif ()
            # picotls.h Windows par "wincompat.h" include karta hai, aur wo file
            # picotls me nahi — picoquic ke `picoquic/` folder me hai. Isliye picotls
            # ke targets ko picoquic ka include dir bhi dete hain (warna MSVC me
            # C1083: Cannot open include file: 'wincompat.h').
            # picotls-openssl bhi add hota hai jab machine par OpenSSL mil jaata hai
            # (GitHub ke Windows runner par milta hai) — usko bhi yahi include dir
            # chahiye, warna wahan bhi C1083 'wincompat.h'.
            foreach (_nova_ptls_tgt IN ITEMS picotls-core picotls-minicrypto picotls-openssl)
                if (TARGET ${_nova_ptls_tgt})
                    target_include_directories(${_nova_ptls_tgt} PRIVATE
                            "${nova_picoquic_SOURCE_DIR}/picoquic")
                endif ()
            endforeach ()
            # picotls.c Windows par sockaddr_in6 / AF_INET6 / inet_pton use karta hai,
            # jo <ws2tcpip.h> me hote hain — wincompat.h sirf <Winsock2.h> include
            # karta hai -> MSVC me C2079: 'sockaddr_in6' undefined. Isliye picotls ke
            # sources me ek chhota force-include header dete hain (winsock2 + ws2tcpip)
            # aur _WIN32_WINNT bhi.
            file(WRITE "${CMAKE_BINARY_DIR}/nova-win-ws2tcpip.h"
                    "#pragma once\n"
                    "#ifndef NOMINMAX\n#  define NOMINMAX\n#endif\n"
                    "#include <winsock2.h>\n"
                    "#include <ws2tcpip.h>\n")
            foreach (_nova_ptls_tgt IN ITEMS picotls-core picotls-minicrypto picotls-openssl)
                if (TARGET ${_nova_ptls_tgt})
                    target_compile_definitions(${_nova_ptls_tgt} PRIVATE _WIN32_WINNT=0x0A00)
                    target_compile_options(${_nova_ptls_tgt} PRIVATE
                            $<$<C_COMPILER_ID:MSVC>:/FI${CMAKE_BINARY_DIR}/nova-win-ws2tcpip.h>)
                endif ()
            endforeach ()
        endif ()
        # picotls apne test binaries bhi unconditionally banata hai — unhe build
        # se hata dete hain (ALL se EXCLUDE) taaki `cmake --build build` jaldi ho.
        foreach (_ptls_extra IN ITEMS test-minicrypto.t test-picotls.t test-quiclb.t
                cli test-openssl.t test-mbedtls.t test-fusion.t)
            if (TARGET ${_ptls_extra})
                set_target_properties(${_ptls_extra} PROPERTIES EXCLUDE_FROM_ALL TRUE)
            endif ()
        endforeach ()
        message(STATUS "Nova: picoquic mila -> asli QUIC transport (HTTP/3) ON")
    else ()
        message(STATUS "Nova: picoquic build nahi hua -> QUIC transport OFF")
    endif ()
else ()
    message(STATUS "Nova: NOVA_ENABLE_HTTP3=OFF -> asli QUIC transport OFF (stubs)")
endif ()

# ---- Library ----
# Asli framework me GLOB nahi, file ke naam haath se likhte hai.
# Nayi class banao to yaha ek line badhao, bas.
add_library(nova
        src/Math.cpp
        src/String/Str.cpp
        src/String/Path.cpp
        src/String/Slug.cpp
        src/String/StringBuilder.cpp
        src/String/StringView.cpp
        src/String/Wildcard.cpp
        src/Json/Json.cpp
        src/Json/JsonPointer.cpp
        src/Json/JsonPatch.cpp
        src/Json/JsonFile.cpp
        src/Json/JsonBuilder.cpp
        src/Json/JsonSchema.cpp
        src/File/FileStatus.cpp
        src/File/DirectoryEntry.cpp
        src/File/File.cpp
        src/File/Directory.cpp
        src/File/DirectoryIterator.cpp
        src/File/FileSystem.cpp
        src/File/TempFile.cpp
        src/Log.cpp
        src/Date.cpp
        src/Uuid.cpp
        src/Version.cpp
        src/Http/Cookie.cpp
        src/Http/Request.cpp
        src/Http/Response.cpp
        src/Http/Session.cpp
        src/Http/Router.cpp
        src/Http/Server.cpp
        src/Http/WebSocket.cpp
        src/Http/Tls.cpp
        src/Http/Client.cpp
        src/Http/Hpack.cpp
        src/Http/Http2.cpp
        src/Http3/Varint.cpp
        src/Http3/Frame.cpp
        src/Http3/Qpack.cpp
        src/Http3/Message.cpp
        src/Http3/Transport.cpp
        src/Http3/QuicTransport.cpp
        src/Grpc/Status.cpp
        src/Grpc/Message.cpp
        src/Grpc/Service.cpp
        src/Grpc/Server.cpp
        src/Grpc/Client.cpp
        src/Grpc/Codec.cpp
        src/Api/Api.cpp
        src/GraphQL/Types.cpp
        src/GraphQL/Parser.cpp
        src/GraphQL/Executor.cpp
        src/GraphQL/Http.cpp
        src/View/Template.cpp
        src/View/View.cpp
        src/View/CppTemplate.cpp
        src/Array.cpp
        src/Map.cpp
        src/Config.cpp
        src/Regex.cpp
        src/Test.cpp
        src/Random.cpp
        src/Encoding/Base64.cpp
        src/Encoding/Hex.cpp
        src/Encoding/Url.cpp
        src/Encoding/Html.cpp
        src/Encoding/Punycode.cpp
        src/Crypto/Sha256.cpp
        src/Crypto/Sha1.cpp
        src/Crypto/Md5.cpp
        src/Crypto/Hmac.cpp
        src/Crypto/Pbkdf2.cpp
        src/Crypto/Bcrypt.cpp
        src/Crypto/Argon2.cpp
        src/Crypto/Aes.cpp
        src/Crypto/Crypto.cpp
        src/Crypto/Password.cpp
        src/Result.cpp
        src/Thread/Thread.cpp
        src/Thread/ThreadPool.cpp
        src/Thread/Mutex.cpp
        src/Thread/RWLock.cpp
        src/Thread/ConditionVariable.cpp
        src/Thread/Semaphore.cpp
        src/Thread/Latch.cpp
        src/Thread/Barrier.cpp
        src/Format/Csv.cpp
        src/Format/Ini.cpp
        src/Format/Toml.cpp
        src/Format/Yaml.cpp
        src/Format/Xml.cpp
        src/Format/HtmlParser.cpp
        src/Format/Uri.cpp
        src/Format/QueryString.cpp
        src/Format/Mime.cpp
        src/Format/Deflate.cpp
        src/Format/Gzip.cpp
        src/Format/Zip.cpp
        src/Format/Tar.cpp
        src/Format/Protobuf.cpp
        src/Format/Sql.cpp
        src/Format/Diff.cpp
        src/Database/DbError.cpp
        src/Database/Value.cpp
        src/Database/ResultSet.cpp
        src/Database/QueryLog.cpp
        src/Database/SqliteDriver.cpp
        src/Database/Dsn.cpp
        src/Database/Dialect.cpp
        src/Database/SocketStream.cpp
        src/Database/PgProtocol.cpp
        src/Database/PostgresDriver.cpp
        src/Database/MySqlProtocol.cpp
        src/Database/MySqlDriver.cpp
        src/Database/PreparedStatement.cpp
        src/Database/Connection.cpp
        src/Database/QueryBuilder.cpp
        src/Database/ConnectionPool.cpp
        src/Database/Schema.cpp
        src/Database/Migration.cpp
        src/Database/Model.cpp
        src/Database/Faker.cpp
        src/Database/Factory.cpp
        src/Database/Seeder.cpp
        src/Time/Duration.cpp
        src/Time/Timer.cpp
        src/Time/Clock.cpp
        src/Time/Timezone.cpp
        src/Memory/ArenaAllocator.cpp
        src/Memory/PoolAllocator.cpp
        src/Serial/Binary.cpp
        src/Serial/MessagePack.cpp
        src/Serial/Cbor.cpp
        src/Serial/Bson.cpp
        src/Argv.cpp
        src/File/FileWatcher.cpp
        src/Async/EventLoop.cpp
        src/Auth/Jwt.cpp
        src/Cache/MemoryCache.cpp
        src/Cache/FileCache.cpp
        src/Cache/Cache.cpp
        src/RateLimiter.cpp
        src/Events/EventDispatcher.cpp
        src/Game/Mat.cpp
        src/Game/Quaternion.cpp
        src/Game/Transform.cpp
        src/Game/Shapes.cpp
        src/Game/Noise.cpp
        src/Game/Easing.cpp
        src/Game/Tween.cpp
        src/Game/GameLoop.cpp
        src/Game/ECS.cpp
        src/Game/Scene.cpp
        src/Game/Physics.cpp
        src/Game/Pathfinding.cpp
        src/Game/Input.cpp
        src/Game/Assets.cpp
        src/Game/SaveGame.cpp
        src/Game/Camera.cpp
        src/Game/Animation.cpp
        src/Game/Particles.cpp
        src/Game/Tilemap.cpp
        src/Game/Sprite.cpp
        src/Game/Font.cpp
        src/Game/Ui.cpp
        src/Game/Net.cpp
        src/Game/EventBus.cpp
        src/Game/Audio.cpp
        src/Game/Renderer.cpp
        src/Game/NavMesh.cpp
        src/Auth/ApiKey.cpp
        src/Auth/SessionAuth.cpp
        src/Auth/Rbac.cpp
        src/Auth/Csrf.cpp
        src/Security/Cors.cpp
        src/Security/SecurityHeaders.cpp
        src/Security/Sanitizer.cpp
        src/Queue/Job.cpp
        src/Queue/MemoryQueue.cpp
        src/Queue/FileQueue.cpp
        src/Queue/JobRegistry.cpp
        src/Queue/Queue.cpp
        src/Queue/Worker.cpp
        src/Scheduler/Scheduler.cpp
        src/Mail/Message.cpp
        src/Mail/MailBuilder.cpp
        src/Mail/SmtpClient.cpp
        src/Mail/Transport.cpp
        src/Notification/Notification.cpp
        src/Storage/Disk.cpp
        src/Storage/SignedUrl.cpp
        src/Storage/S3Driver.cpp
        src/Storage/ImageInfo.cpp
        src/Storage/Upload.cpp
        src/Http/Middleware.cpp
        src/Http/Multipart.cpp
        src/Http/Stream.cpp
        src/Http/Bench.cpp
        src/Http/GracefulShutdown.cpp
        src/Api/Envelope.cpp
        src/Api/Resource.cpp
        src/Api/Paginator.cpp
        src/Api/OpenApi.cpp
        src/Api/Versioning.cpp
        src/Api/Webhook.cpp
        src/Format/Markdown.cpp
        src/I18n/I18n.cpp
        src/Ai/Tensor.cpp
        src/Ai/Matrix.cpp
        src/Ai/Tokenizer.cpp
        src/Ai/VectorStore.cpp
        src/Ai/Rag.cpp
        src/Ai/Dataset.cpp
        src/Ai/NeuralNet.cpp
        src/Ai/OnnxRuntime.cpp
        src/Ai/Types.cpp
        src/Ai/Sse.cpp
        src/Ai/Stream.cpp
        src/Ai/Provider.cpp
        src/Ai/Transport.cpp
        src/Ai/Client.cpp
        src/Ai/PromptTemplate.cpp
        src/Ai/Conversation.cpp
        src/Ai/Agent.cpp
        src/Ai/Mcp.cpp
        src/Ai/Embeddings.cpp
        src/Ai/Speech.cpp
        src/Ai/ImageGen.cpp
        src/Ai/Moderation.cpp
        src/Money/Money.cpp
        src/Money/NumberFormat.cpp
        src/India/Validators.cpp
        src/Cron/Cron.cpp
        src/Geo/Geo.cpp
        src/Captcha/Captcha.cpp
        src/Structures/Trie.cpp
        src/Structures/LruCache.cpp
        src/Structures/BloomFilter.cpp
        src/Structures/Graph.cpp
        src/Structures/UnionFind.cpp
        src/Structures/PriorityQueue.cpp
        src/Structures/Deque.cpp
        src/Structures/MinMaxQueue.cpp
        src/Fuzzy.cpp
        src/Unicode.cpp
        src/Translit.cpp
        src/Terminal.cpp
        src/Progress.cpp
        src/SystemInfo.cpp
        src/Process.cpp
        src/Signals.cpp
        src/Telemetry.cpp
        src/Tracing.cpp
        src/Image/Image.cpp
        src/Image/Png.cpp
        src/Image/BmpPpm.cpp
        src/Image/Jpeg.cpp
        src/Pdf/Pdf.cpp
        src/Pdf/PdfReader.cpp
        src/Xlsx/Xlsx.cpp
        src/Xlsx/XlsxIo.cpp
        src/Otp/Otp.cpp
        src/Sms/SmsClient.cpp
        src/Push/Push.cpp
        src/Payment/Payment.cpp
        src/Payment/Razorpay.cpp
        src/Payment/Stripe.cpp
        src/MailTemplate/MailTemplate.cpp
        src/App/Container.cpp
        src/App/Plugin.cpp
        src/App/DevServer.cpp
        src/App/Admin.cpp
        src/Live/Component.cpp
        src/Live/LiveRegistry.cpp
        src/Live/LiveEnvelope.cpp
        src/Live/Directives.cpp
        src/Live/Diff.cpp
        src/Live/Server.cpp
        src/Live/Assets.cpp
        src/Live/CoreStub.cpp
        src/Live/Upload.cpp
        src/Live/Pagination.cpp
        src/Live/Url.cpp
        src/Live/Lazy.cpp
        src/Live/Authorize.cpp
        src/Live/Testing.cpp
        src/Dusk/Selector.cpp
        src/Dusk/WebDriver.cpp
        src/Dusk/Element.cpp
        src/Dusk/Browser.cpp
        src/Dusk/Page.cpp
        src/Dusk/DomBrowser.cpp
        src/Ffmpeg/Command.cpp
        src/Ffmpeg/Filters.cpp
        src/Ffmpeg/Probe.cpp
        src/Ffmpeg/Job.cpp
        src/Ffmpeg/Ops.cpp
        src/Reflect.cpp
        src/TickScheduler.cpp
)
add_library(Nova::nova ALIAS nova)

target_compile_features(nova PUBLIC cxx_std_17)

# Library version — nova::Version::library() / NOVA_VERSION_* macros yahi se aate hain.
target_compile_definitions(nova PUBLIC
        NOVA_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        NOVA_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        NOVA_VERSION_PATCH=${PROJECT_VERSION_PATCH})

# nlohmann json: PRIVATE include dir -> only Nova's own sources see it,
# the users do not get this path (and nlohmann_json stays out of the install export).
target_include_directories(nova PRIVATE ${nlohmann_json_SOURCE_DIR}/include)

# cpp-httplib (HTTP client): PRIVATE include dir, user ko dikhta nahi
target_include_directories(nova PRIVATE ${cpp_httplib_SOURCE_DIR})

# SQLite: PRIVATE link + PRIVATE include dir (sqlite3.h sirf Nova ke andar).
# Static library hai, isliye user ke binary me seedha chali jaati hai.
target_link_libraries(nova PRIVATE $<BUILD_INTERFACE:nova_sqlite>)
# nova_sqlite ka include path sirf nova ke sources ko milta hai.
target_include_directories(nova PRIVATE $<BUILD_INTERFACE:${nova_sqlite_src_SOURCE_DIR}>)

# picoquic: PRIVATE link (BUILD_INTERFACE) — uske headers sirf Nova ke andar
# (src/Http3/QuicTransport.cpp) use hote hain, user ke public headers me nahi.
if (NOVA_HTTP3_ACTIVE)
    target_link_libraries(nova PRIVATE $<BUILD_INTERFACE:picoquic-core>)
    target_compile_definitions(nova PRIVATE NOVA_HAS_HTTP3=1)
    if (WIN32)
        # QuicTransport.cpp me `#if defined(_WINDOWS)` wala winsock include hai —
        # wahi define sirf usi file ko do (baaki nova code _WIN32 dekhta hai).
        set_source_files_properties(src/Http3/QuicTransport.cpp
                PROPERTIES COMPILE_DEFINITIONS "_WINDOWS")
    endif ()
endif ()

# Windows: winsock (Server/Client dono use karte hain)
if (WIN32)
    target_link_libraries(nova PRIVATE ws2_32)
    if (NOVA_HTTP3_ACTIVE)
        # picotls-minicrypto ka random Windows par BCryptGenRandom use karta hai
        # (bcrypt.lib) — bina iske link par LNK2019: unresolved external symbol.
        target_link_libraries(nova PRIVATE bcrypt)
    endif ()
endif ()

# std::thread ke liye (Linux par -pthread, Windows par apne aap).
# PUBLIC hai: jiska project Nova link kare, usko bhi threads chahiye.
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
target_link_libraries(nova PUBLIC Threads::Threads)

# ---- Third-party: OpenSSL (HTTPS / TLS) ----
# nlohmann ki tarah hi: sirf Nova ke andar (src/Http/Tls.cpp) use hota hai,
# user ke public headers me openssl ka koi include nahi aata.
#
# Auto-detect: CMake khud dhoondhta hai ki OpenSSL hai ya nahi.
#   - mila    -> NOVA_HAS_TLS=1, HTTPS (TLS) on
#   - nahi mila -> TLS off (stubs), build waise hi chalta rahega
# Band karna ho to zabardasti: -DNOVA_ENABLE_TLS=OFF
option(NOVA_ENABLE_TLS "HTTPS (TLS) support with OpenSSL (auto-detect; OFF = force off)" ON)

set(NOVA_TLS_ACTIVE OFF)

if (NOVA_ENABLE_TLS)
    find_package(OpenSSL QUIET)
    if (OpenSSL_FOUND)
        set(NOVA_TLS_ACTIVE ON)
        target_include_directories(nova PRIVATE ${OPENSSL_INCLUDE_DIR})
        # PRIVATE link: user ko OpenSSL link karna nahi padta (static lib ke liye
        # $<BUILD_INTERFACE:...> takta hai taaki install export saaf rahe).
        target_link_libraries(nova PRIVATE
                $<BUILD_INTERFACE:OpenSSL::SSL>
                $<BUILD_INTERFACE:OpenSSL::Crypto>)
        target_compile_definitions(nova PRIVATE NOVA_HAS_TLS=1)
        message(STATUS "Nova: OpenSSL mila -> HTTPS (TLS) ON")
    else ()
        message(STATUS "Nova: OpenSSL nahi mila -> HTTPS (TLS) OFF")
    endif ()
else ()
    message(STATUS "Nova: NOVA_ENABLE_TLS=OFF -> HTTPS (TLS) OFF")
endif ()

# ---- Third-party: ONNX Runtime (optional inference wrapper) ----
# nova::Ai::OnnxModel ek OPTIONAL wrapper hai (src/Ai/OnnxRuntime.cpp).
# Default OFF: koi dependency nahi, class stub mode me compile hoti hai aur
# runtimeAvailable() false deta hai.
#
# ON karne par:
#   - onnxruntime_cxx_api.h dhoondha jaata hai (find_path)
#   - libonnxruntime dhoondhi jaati hai (find_library)
#   - NOVA_HAS_ONNXRUNTIME define hota hai + library PRIVATE link hoti hai
#   - kuch nahi mila to FATAL_ERROR (saaf message: kya install karna hai)
#
# ORT ke headers public headers me NAHI aate — OnnxRuntime.hpp me pimpl hai,
# saara ORT code sirf src/Ai/OnnxRuntime.cpp me hai (nlohmann/OpenSSL ki tarah).
#
# Dhoondhne ke hints (jo bhi pehle set ho):
#   -DONNXRUNTIME_ROOT=/path/to/onnxruntime-linux-x64-1.20.1
#   -DONNXRUNTIME_INCLUDE_DIR=...  -DONNXRUNTIME_LIBRARY=...
# ya environment: ONNXRUNTIME_ROOT
#
# Ya -DNOVA_FETCH_ONNXRUNTIME=ON rakho -> official GitHub release archive
# configure ke waqt download ho jaata hai (network chahiye).
option(NOVA_ENABLE_ONNXRUNTIME "ONNX Runtime inference wrapper (needs onnxruntime installed)" OFF)
option(NOVA_FETCH_ONNXRUNTIME "Download the official ONNX Runtime release archive (needs network; only with NOVA_ENABLE_ONNXRUNTIME)" OFF)
set(NOVA_ONNXRUNTIME_VERSION "1.20.1" CACHE STRING "ONNX Runtime version to fetch (NOVA_FETCH_ONNXRUNTIME=ON)")
# Sabse purana ORT jiske saath ye wrapper compile-test hua hai (API version 16 = ORT 1.16).
# Isse purane ORT me GetInputNameAllocated/AllocatedStringPtr ka behaviour alag tha.
set(NOVA_ONNXRUNTIME_MIN_API 16)

set(NOVA_ORT_ACTIVE OFF)

if (NOVA_ENABLE_ONNXRUNTIME)
    # ---- (optional) official release archive fetch ----
    if (NOVA_FETCH_ONNXRUNTIME)
        # OS/arch ke hisaab se asset ka naam (onnxruntime release naming)
        if (WIN32)
            set(_nova_ort_asset "onnxruntime-win-x64-${NOVA_ONNXRUNTIME_VERSION}.zip")
        elseif (APPLE)
            if (CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
                set(_nova_ort_asset "onnxruntime-osx-arm64-${NOVA_ONNXRUNTIME_VERSION}.tgz")
            else ()
                set(_nova_ort_asset "onnxruntime-osx-x86_64-${NOVA_ONNXRUNTIME_VERSION}.tgz")
            endif ()
        else ()
            if (CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
                set(_nova_ort_asset "onnxruntime-linux-aarch64-${NOVA_ONNXRUNTIME_VERSION}.tgz")
            else ()
                set(_nova_ort_asset "onnxruntime-linux-x64-${NOVA_ONNXRUNTIME_VERSION}.tgz")
            endif ()
        endif ()

        set(_nova_ort_url
                "https://github.com/microsoft/onnxruntime/releases/download/v${NOVA_ONNXRUNTIME_VERSION}/${_nova_ort_asset}")
        message(STATUS "Nova: ONNX Runtime fetch -> ${_nova_ort_url}")

        # SOURCE_SUBDIR nonexistent: archive me CMakeLists nahi hai, add_subdirectory na ho
        FetchContent_Declare(
                nova_onnxruntime
                URL "${_nova_ort_url}"
                DOWNLOAD_EXTRACT_TIMESTAMP TRUE
                SOURCE_SUBDIR "cmake/nova-unused-subdir"
        )
        FetchContent_MakeAvailable(nova_onnxruntime)

        # archive ke andar ek top-level folder hota hai: <naam>/include, <naam>/lib
        if (NOT ONNXRUNTIME_INCLUDE_DIR)
            set(ONNXRUNTIME_INCLUDE_DIR "${nova_onnxruntime_SOURCE_DIR}/include")
        endif ()
        if (NOT ONNXRUNTIME_LIBRARY)
            find_library(NOVA_ORT_FETCHED_LIBRARY NAMES onnxruntime
                    PATHS "${nova_onnxruntime_SOURCE_DIR}/lib" NO_DEFAULT_PATH)
            if (NOVA_ORT_FETCHED_LIBRARY)
                set(ONNXRUNTIME_LIBRARY "${NOVA_ORT_FETCHED_LIBRARY}")
            endif ()
        endif ()
    endif ()

    # ---- hints: ONNXRUNTIME_ROOT (cache ya env), phir standard paths ----
    # NOTE: ONNXRUNTIME_INCLUDE_DIR / ONNXRUNTIME_LIBRARY ko pehle se cache me
    # khaali set NAHI karte — warna find_path/find_library search hi nahi karte.
    # User -DONNXRUNTIME_INCLUDE_DIR=... / -DONNXRUNTIME_LIBRARY=... de to wo
    # cache entry already bhara hui hai aur find_* use hi use karta hai.
    if (NOT DEFINED ONNXRUNTIME_ROOT OR "${ONNXRUNTIME_ROOT}" STREQUAL "")
        set(ONNXRUNTIME_ROOT "$ENV{ONNXRUNTIME_ROOT}" CACHE PATH
                "ONNX Runtime ka extracted root (include/ aur lib/ iske andar)")
    endif ()

    set(_nova_ort_hints "")
    if (ONNXRUNTIME_ROOT)
        list(APPEND _nova_ort_hints
                "${ONNXRUNTIME_ROOT}"
                "${ONNXRUNTIME_ROOT}/include"
                "${ONNXRUNTIME_ROOT}/include/onnxruntime"
                "${ONNXRUNTIME_ROOT}/include/onnxruntime/core/session")
    endif ()
    if (DEFINED ENV{ONNXRUNTIME_ROOT} AND NOT "$ENV{ONNXRUNTIME_ROOT}" STREQUAL "")
        list(APPEND _nova_ort_hints
                "$ENV{ONNXRUNTIME_ROOT}"
                "$ENV{ONNXRUNTIME_ROOT}/include"
                "$ENV{ONNXRUNTIME_ROOT}/include/onnxruntime"
                "$ENV{ONNXRUNTIME_ROOT}/include/onnxruntime/core/session")
    endif ()
    list(APPEND _nova_ort_hints
            /usr/local/include /usr/include /opt/onnxruntime/include
            /usr/local/include/onnxruntime /usr/include/onnxruntime)

    find_path(ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h
            HINTS ${_nova_ort_hints}
            PATH_SUFFIXES include include/onnxruntime include/onnxruntime/core/session)

    set(_nova_ort_lib_hints "")
    if (ONNXRUNTIME_ROOT)
        list(APPEND _nova_ort_lib_hints "${ONNXRUNTIME_ROOT}/lib" "${ONNXRUNTIME_ROOT}/lib64" "${ONNXRUNTIME_ROOT}")
    endif ()
    if (DEFINED ENV{ONNXRUNTIME_ROOT} AND NOT "$ENV{ONNXRUNTIME_ROOT}" STREQUAL "")
        list(APPEND _nova_ort_lib_hints
                "$ENV{ONNXRUNTIME_ROOT}/lib" "$ENV{ONNXRUNTIME_ROOT}/lib64" "$ENV{ONNXRUNTIME_ROOT}")
    endif ()
    list(APPEND _nova_ort_lib_hints /usr/local/lib /usr/lib /opt/onnxruntime/lib)

    find_library(ONNXRUNTIME_LIBRARY NAMES onnxruntime onnxruntime_static
            HINTS ${_nova_ort_lib_hints})

    if (ONNXRUNTIME_INCLUDE_DIR AND ONNXRUNTIME_LIBRARY AND EXISTS "${ONNXRUNTIME_INCLUDE_DIR}/onnxruntime_cxx_api.h")
        # header se API version nikalo (ORT_API_VERSION) — minimum check ke liye
        file(STRINGS "${ONNXRUNTIME_INCLUDE_DIR}/onnxruntime_c_api.h" _nova_ort_api_line
                REGEX "^#define ORT_API_VERSION [0-9]+" LIMIT_COUNT 1)
        set(_nova_ort_api_version 0)
        if (_nova_ort_api_line MATCHES "ORT_API_VERSION ([0-9]+)")
            set(_nova_ort_api_version "${CMAKE_MATCH_1}")
        endif ()
        if (_nova_ort_api_version LESS NOVA_ONNXRUNTIME_MIN_API)
            message(FATAL_ERROR
                    "Nova: mila hua ONNX Runtime purana hai (ORT_API_VERSION=${_nova_ort_api_version}, "
                    "chahiye >= ${NOVA_ONNXRUNTIME_MIN_API} yani ORT >= 1.16). "
                    "Naya release yahan se lo: https://github.com/microsoft/onnxruntime/releases "
                    "aur -DONNXRUNTIME_ROOT=/path/to/onnxruntime-linux-x64-1.20.1 do.")
        endif ()

        set(NOVA_ORT_ACTIVE ON)
        set(NOVA_ORT_INCLUDE_DIR "${ONNXRUNTIME_INCLUDE_DIR}")
        set(NOVA_ORT_LIBRARY "${ONNXRUNTIME_LIBRARY}")
        message(STATUS "Nova: ONNX Runtime mila -> OnnxModel asli runtime ke saath "
                "(include: ${NOVA_ORT_INCLUDE_DIR}, lib: ${NOVA_ORT_LIBRARY}, ORT_API_VERSION=${_nova_ort_api_version})")
    else ()
        message(FATAL_ERROR
                "Nova: NOVA_ENABLE_ONNXRUNTIME=ON hai lekin ONNX Runtime nahi mila.\n"
                "  header onnxruntime_cxx_api.h: ${ONNXRUNTIME_INCLUDE_DIR} (${ONNXRUNTIME_INCLUDE_DIR}/onnxruntime_cxx_api.h hona chahiye)\n"
                "  library onnxruntime:         ${ONNXRUNTIME_LIBRARY}\n"
                "Kya karo:\n"
                "  1) official release download karo: https://github.com/microsoft/onnxruntime/releases "
                "(e.g. onnxruntime-linux-x64-1.20.1.tgz, ORT >= 1.16 chahiye)\n"
                "  2) extract karke point karo:  cmake ... -DONNXRUNTIME_ROOT=/path/to/onnxruntime-linux-x64-1.20.1\n"
                "     (ya alag-alag: -DONNXRUNTIME_INCLUDE_DIR=.../include -DONNXRUNTIME_LIBRARY=.../lib/libonnxruntime.so)\n"
                "  3) ya configure ke waqt khud download karwa lo: -DNOVA_FETCH_ONNXRUNTIME=ON\n"
                "  Warna wrapper OFF chhod do (default): -DNOVA_ENABLE_ONNXRUNTIME=OFF")
    endif ()
else ()
    message(STATUS "Nova: NOVA_ENABLE_ONNXRUNTIME=OFF -> OnnxModel stub mode me (koi ONNX Runtime dependency nahi)")
endif ()

target_include_directories(nova PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

# ONNX Runtime ka include dir + library: dono PRIVATE (headers sirf
# src/Ai/OnnxRuntime.cpp me use hote hain). PUBLIC compile definition isliye ki
# nova ko use karne wale bhi runtimeAvailable() ka sach jaan sakein.
if (NOVA_ORT_ACTIVE)
    target_include_directories(nova PRIVATE $<BUILD_INTERFACE:${NOVA_ORT_INCLUDE_DIR}>)
    target_compile_definitions(nova PUBLIC NOVA_HAS_ONNXRUNTIME=1)
    target_link_libraries(nova PRIVATE $<BUILD_INTERFACE:${NOVA_ORT_LIBRARY}>)
    # runtime par .so dhoondhne ke liye (build tree + install ke baad)
    if (UNIX AND NOT APPLE)
        get_filename_component(_nova_ort_lib_dir "${NOVA_ORT_LIBRARY}" DIRECTORY)
        set_target_properties(nova PROPERTIES
                INSTALL_RPATH "${_nova_ort_lib_dir};$ORIGIN")
    endif ()
endif ()

target_compile_options(nova PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra>
        $<$<CXX_COMPILER_ID:MSVC>:/W4>)

# MSVC ka purana (traditional) preprocessor NOVA_REFLECT ke variadic for-each
# (EVAL/MAP_NEXT wala) ko galat expand karta tha — ReflectTest Windows par
# "error C2143: missing ')' before ','" ke saath fail hua. Conformant
# preprocessor (/Zc:preprocessor, VS2019 16.5+) usi macro ko theek chalata hai.
# PUBLIC rakha hai taaki tests aur library ke consumers ko bhi ye flag mile.
target_compile_options(nova PUBLIC
        $<$<CXX_COMPILER_ID:MSVC>:/Zc:preprocessor>)

set_target_properties(nova PROPERTIES
        OUTPUT_NAME nova
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
)

# ---- Tests: sirf jab Nova khud main project ho ----
# Dusra banda Nova jode to uske yaha tumhare test nahi banege.
if (CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(NOVA_IS_TOP_LEVEL ON)
else ()
    set(NOVA_IS_TOP_LEVEL OFF)
endif ()

option(NOVA_BUILD_TESTS "Build the nova test programs" ${NOVA_IS_TOP_LEVEL})
option(NOVA_BUILD_EXAMPLES "Build the nova example programs" OFF)

# ---- nova-tpl: HTML (@cpp blocks) -> .cpp compiler ----
if (NOVA_IS_TOP_LEVEL)
    add_executable(nova-tpl tools/nova-tpl/main.cpp)
    target_link_libraries(nova-tpl PRIVATE Nova::nova)
    # installed nova-tpl: user ke project me nova_add_views() ise dhundh leta hai
    install(TARGETS nova-tpl RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif ()

# ---- Examples: chhote programs jo framework ka use dikhate hain ----
if (NOVA_BUILD_EXAMPLES)
    file(GLOB NOVA_EXAMPLE_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/*.cpp")

    foreach (example_source IN LISTS NOVA_EXAMPLE_SOURCES)
        get_filename_component(example_name "${example_source}" NAME_WE)
        add_executable(example_${example_name} "${example_source}")
        target_link_libraries(example_${example_name} PRIVATE Nova::nova)
    endforeach ()
endif ()

if (NOVA_BUILD_TESTS)
    enable_testing()

    file(GLOB_RECURSE NOVA_TEST_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")

    foreach (test_source IN LISTS NOVA_TEST_SOURCES)
        get_filename_component(test_name "${test_source}" NAME_WE)
        string(REPLACE " " "_" test_name "${test_name}")

        if (NOT NOVA_TLS_ACTIVE AND test_name STREQUAL "TlsTest")
            # TlsTest OpenSSL ko directly use karta hai; TLS off build me wo nahi banega
            continue ()
        endif ()

        if (test_name STREQUAL "ViewParityTest")
            # Isko niche alag se banate hain (nova_add_views() se generated .cpp chahiye)
            continue ()
        endif ()

        add_executable(${test_name} "${test_source}")
        target_link_libraries(${test_name} PRIVATE Nova::nova)
        # tests expected version .env se padhte hain (hardcoded nahi)
        target_compile_definitions(${test_name} PRIVATE
                NOVA_ENV_FILE="${CMAKE_CURRENT_SOURCE_DIR}/.env"
                NOVA_ENV_EXAMPLE_FILE="${CMAKE_CURRENT_SOURCE_DIR}/.env.example")
        if (NOVA_TLS_ACTIVE AND test_name STREQUAL "TlsTest")
            # TlsTest ke andar test-client ke liye OpenSSL directly use hota hai
            target_include_directories(${test_name} PRIVATE ${OPENSSL_INCLUDE_DIR})
        endif ()
        if (NOVA_HTTP3_ACTIVE AND test_name STREQUAL "QuicTransportTest")
            # Loopback test ko ek certificate chahiye. Repo me cert commit nahi
            # karte — picoquic ke fetched source tree ka test cert (certs/ecdsa)
            # use hota hai.
            target_compile_definitions(${test_name} PRIVATE
                    NOVA_HTTP3_TEST_CERT_DIR="${nova_picoquic_SOURCE_DIR}/certs/ecdsa")
        endif ()
        add_test(NAME ${test_name} COMMAND ${test_name})
    endforeach ()

    # ---- ViewParityTest: interpreter vs compiled output byte-identical ----
    # Yahan nova_add_views() hi templates ko .cpp me badalta hai — matlab
    # ye test item #2 (CMake function) ko bhi cover karta hai.
    add_executable(ViewParityTest tests/View/ViewParityTest.cpp)
    target_link_libraries(ViewParityTest PRIVATE Nova::nova)
    target_compile_definitions(ViewParityTest PRIVATE
            NOVA_ENV_FILE="${CMAKE_CURRENT_SOURCE_DIR}/.env"
            NOVA_ENV_EXAMPLE_FILE="${CMAKE_CURRENT_SOURCE_DIR}/.env.example"
            NOVA_VIEW_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/View/fixtures")
    nova_add_views(ViewParityTest
            tests/View/fixtures/hello.nova
            tests/View/fixtures/greet.nova
            tests/View/fixtures/escaping.nova
            tests/View/fixtures/math.nova)
    add_test(NAME ViewParityTest COMMAND ViewParityTest)
endif ()

if(MINGW)
    target_link_options(nova INTERFACE
        -static-libgcc
        -static-libstdc++
    )
endif()

# ---- Install: dusre ke computer par Nova bithana ----
install(TARGETS nova
        EXPORT NovaTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(EXPORT NovaTargets
        FILE NovaTargets.cmake
        NAMESPACE Nova::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Nova
)

configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/NovaConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/NovaConfig.cmake"
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Nova
)

write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/NovaConfigVersion.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
)

install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/NovaConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/NovaConfigVersion.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/NovaViews.cmake"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Nova
)

# pkg-config: pkg-config --cflags --libs nova
configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/nova.pc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/nova.pc"
        @ONLY
)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/nova.pc"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)