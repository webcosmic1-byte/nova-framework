# Plugin (dynamic library registry)

Header: `#include <nova/Plugin.hpp>`

`dlopen`/`LoadLibrary` ke upar ek patli registry: version check, symbol
lookup, error reporting — missing symbol par crash nahi.

## Plugin kaisa banega

Ek hi symbol export karna hai — `nova_plugin_descriptor()`:

```cpp
// myplugin.cpp  ->  libmyplugin.so / myplugin.dll
#include <nova/Plugin.hpp>

static int myInit() { return 0; }          // 0 = theek
static void myShutdown() {}

extern "C" int hello_greet(const char* name) { /* ... */ return 0; }

NOVA_DEFINE_PLUGIN("hello", "1.0.0", &myInit, &myShutdown)
// ye macro upar wala poora entry point bana deta hai
```

Macro ke bina (haath se):

```cpp
extern "C" const nova::NovaPluginDescriptor* nova_plugin_descriptor()
{
    static const nova::NovaPluginDescriptor d{
        nova::NOVA_PLUGIN_API_VERSION, "hello", "1.0.0", &myInit, &myShutdown };
    return &d;
}
```

`NovaPluginDescriptor` plain POD hai:

| Field | Matlab |
|---|---|
| `nova_plugin_api_version` | `NOVA_PLUGIN_API_VERSION` se match hona chahiye |
| `name` | plugin ka naam (registry isi se dhoondhta hai) |
| `version` | "1.0.0" jaisa text |
| `init` | optional, `int (*)(void)` — 0 = ok |
| `shutdown` | optional, `void (*)(void)` |

## Host side

```cpp
nova::PluginRegistry registry;
std::string error;

if (!registry.load("./libhello.so", &error)) {          // Windows: "hello.dll"
    std::cout << error << "\n";                          // crash nahi, error
}

registry.initAll();                                     // kitne init hue wo return

if (const nova::Plugin* plugin = registry.find("hello")) {
    using GreetFn = int (*)(const char*);
    GreetFn greet = plugin->lookup<GreetFn>("hello_greet");
    if (greet != nullptr) { greet("Ram"); }              // missing -> nullptr
}
```

Static plugin (binary me hi link hai):

```cpp
registry.addStatic("builtin", "1.0.0", &myInit, &myShutdown);
// ya descriptor se: registry.addStatic(descriptor);
```

## API

`nova::Plugin`

| Member | Kya karta hai |
|---|---|
| `static Plugin load(path, std::string* error = nullptr)` | library kholo, descriptor padho, API version check karo |
| `static Plugin fromStatic(descriptor, error)` | link-time plugin |
| `isValid()` / `isDynamic()` / `isStatic()` | haalat |
| `compatible()` | API version match? |
| `apiVersion()`, `name()`, `version()`, `path()` | descriptor ki jankari |
| `descriptor()` | `NovaPluginDescriptor` (naam/version ke pointer plugin ke andar rehte hain) |
| `rawSymbol(symbol)` | `void*` — nahi mila to `nullptr` + `lastError()` |
| `lookup<Fn>(symbol)` | typed function pointer (`nullptr` = nahi mila) |
| `lookup<Fn>(symbol, &error)` | wahi + error string |
| `hasSymbol(symbol)` | hai ya nahi |
| `init()` | descriptor ka `init()`, ek hi baar chalta hai |
| `shutdown()` | descriptor ka `shutdown()` |
| `unload()` | library band (pehle `shutdown()`) |
| `lastError()` | aakhri error |

`nova::PluginRegistry`

| Member | Kya karta hai |
|---|---|
| `load(path, error)` | dynamic library add karo |
| `addStatic(descriptor, error)` / `addStatic(name, version, init, shutdown, error)` | link-time plugin add karo |
| `unload(name)` | ek plugin hatao (shutdown + library band) |
| `unloadAll()` | sab hatao |
| `initAll()` / `shutdownAll()` | sab ko init / shutdown |
| `has(name)`, `find(name)`, `names()`, `count()` | dhoondho |
| `dynamicCount()`, `staticCount()` | kitne dynamic / static |
| `lastError()` | aakhri error |

## Errors — crash nahi

| Haalat | Kya hota hai |
|---|---|
| library file nahi mili | `load()` false, `error` me path + OS ki detail |
| `nova_plugin_descriptor` symbol nahi hai | `load()` false, error me symbol ka naam |
| API version mismatch | `load()` false, error me dono version |
| wahi naam dobara | registry false deta hai, purana plugin waisa hi rehta hai |
| symbol nahi mila | `lookup()` `nullptr` deta hai, `lastError()` bharta hai |
| static plugin me `lookup()` | `nullptr` + error (uska symbol table system linker ke paas hai) |

## Kya configure karna padta hai

- Plugin aur host, dono ek hi compiler/STL/CRT se bane hon (C++ ABI stable
  nahi hai). Sabse safe: plugin me sirf `extern "C"` functions export karo.
- Plugin ka descriptor `static` storage me ho (macro yahi karta hai).
- Windows par DLL ko `.dll` extension ke saath, poore path se do. Export ke liye
  `NOVA_DEFINE_PLUGIN(...)` use karo (wo `__declspec(dllexport)` laga deta hai);
  haath se likhne par `extern "C" __declspec(dllexport)` chahiye.
- Linux/macOS par `dlopen` libc me hai (glibc 2.34+), isliye extra `-ldl`
  ki zaroorat nahi padti; purane Linux par `-ldl` chahiye ho sakta hai.
- `NOVA_PLUGIN_API_VERSION` badalne par purane plugins load nahi honge —
  yahi versioning ka matlab hai.
