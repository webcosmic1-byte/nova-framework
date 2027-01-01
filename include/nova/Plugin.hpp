#pragma once

// ============================================================
//  <nova/Plugin.hpp> — dynamic library plugin registry
//
//  Plugin (shared library) ka C ABI — ek hi symbol export karna hai:
//
//      #include <nova/Plugin.hpp>
//
//      static int myInit() { return 0; }           // 0 = theek
//      static void myShutdown() {}
//
//      extern "C" const nova::NovaPluginDescriptor* nova_plugin_descriptor()
//      {
//          static const nova::NovaPluginDescriptor d{
//              nova::NOVA_PLUGIN_API_VERSION, "hello", "1.0.0", &myInit, &myShutdown };
//          return &d;
//      }
//
//  Host side:
//
//      nova::PluginRegistry registry;
//      std::string error;
//      if (!registry.load("./libhello.so", &error)) { log(error); }
//      registry.initAll();
//
//      if (const nova::Plugin* p = registry.find("hello")) {
//          using Fn = int (*)(const char*);
//          Fn greet = p->lookup<Fn>("hello_greet");   // missing symbol -> nullptr
//          if (greet) { greet("Ram"); }
//      }
//
//  API version: descriptor ka `nova_plugin_api_version` NOVA_PLUGIN_API_VERSION
//  se match karna chahiye — warna load() error deta hai (crash nahi).
//
//  Static plugin (jo binary me hi link hai):
//      registry.addStatic("builtin", "1.0.0", &myInit, &myShutdown);
//      // ya descriptor se: registry.addStatic(descriptor);
// ============================================================

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace nova {

// Nova ka plugin ABI version. ABI badle to ye badhega.
constexpr int NOVA_PLUGIN_API_VERSION = 1;

// ============================================================
//  NovaPluginDescriptor — plugin jo C struct export karta hai
//  (plain POD, taaki C me bhi likha ja sake)
// ============================================================
struct NovaPluginDescriptor {
    int nova_plugin_api_version;    // NOVA_PLUGIN_API_VERSION
    const char* name;               // "hello"
    const char* version;            // "1.0.0"
    int (*init)(void);              // optional, 0 = ok
    void (*shutdown)(void);         // optional
};

using PluginDescriptor = NovaPluginDescriptor;

// Export hone wale symbol ka naam.
#define NOVA_PLUGIN_DESCRIPTOR_SYMBOL "nova_plugin_descriptor"

// Windows par symbol export karne ke liye __declspec(dllexport) chahiye.
#if defined(_WIN32)
#  define NOVA_PLUGIN_EXPORT __declspec(dllexport)
#else
#  define NOVA_PLUGIN_EXPORT
#endif

// Plugin me poora entry point likhne ka shortcut:
//   NOVA_DEFINE_PLUGIN("hello", "1.0.0", &myInit, &myShutdown)
#define NOVA_DEFINE_PLUGIN(pluginName, pluginVersion, initFn, shutdownFn)             \
    extern "C" NOVA_PLUGIN_EXPORT const ::nova::NovaPluginDescriptor*                 \
    nova_plugin_descriptor()                                                          \
    {                                                                                 \
        static const ::nova::NovaPluginDescriptor nova_plugin_descriptor_value{        \
            ::nova::NOVA_PLUGIN_API_VERSION, (pluginName), (pluginVersion),            \
            (initFn), (shutdownFn)};                                                   \
        return &nova_plugin_descriptor_value;                                          \
    }

// ============================================================
//  nova::Plugin — ek loaded plugin
// ============================================================
class Plugin {
public:
    Plugin() = default;
    ~Plugin();

    Plugin(Plugin&& other) noexcept;
    Plugin& operator=(Plugin&& other) noexcept;
    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;

    // ---- banane ke do raaste ----
    // dynamic library file (dlopen / LoadLibrary)
    static Plugin load(const std::string& path, std::string* error = nullptr);
    // already linked-in plugin
    static Plugin fromStatic(const NovaPluginDescriptor& descriptor, std::string* error = nullptr);

    // ---- haalat ----
    bool isValid() const { return valid_; }
    bool isDynamic() const { return handle_ != nullptr; }
    bool isStatic() const { return valid_ && handle_ == nullptr; }
    bool compatible() const { return valid_ && apiVersion_ == NOVA_PLUGIN_API_VERSION; }
    int apiVersion() const { return apiVersion_; }
    const std::string& name() const { return name_; }
    const std::string& version() const { return version_; }
    const std::string& path() const { return path_; }
    const std::string& lastError() const { return lastError_; }
    NovaPluginDescriptor descriptor() const;

    // ---- symbols ----
    // koi bhi symbol (nullptr = nahi mila, error lastError() me)
    void* rawSymbol(const std::string& symbol) const;
    // typed function pointer: plugin.lookup<int (*)(const char*)>("greet")
    template <class Fn>
    Fn lookup(const std::string& symbol) const
    {
        return reinterpret_cast<Fn>(rawSymbol(symbol));
    }
    template <class Fn>
    Fn lookup(const std::string& symbol, std::string* error) const
    {
        lastError_.clear();
        Fn fn = reinterpret_cast<Fn>(rawSymbol(symbol));
        if (error != nullptr) {
            *error = lastError_;
        }
        return fn;
    }
    bool hasSymbol(const std::string& symbol) const;

    // ---- jeevan chakra ----
    // descriptor ka init(); ek hi baar chalta hai. true = ok (ya init nahi hai).
    bool init();
    void shutdown();
    bool isInitialized() const { return initialized_; }

    // dynamic library chhodo (pehle shutdown). Static plugin ke liye no-op.
    bool unload();

private:
    void setError(const std::string& text) const { lastError_ = text; }

    void* handle_ = nullptr;          // dlopen/LoadLibrary handle (dynamic)
    bool valid_ = false;
    bool initialized_ = false;
    int apiVersion_ = 0;
    int (*initFn_)(void) = nullptr;
    void (*shutdownFn_)(void) = nullptr;
    std::string name_;
    std::string version_;
    std::string path_;
    mutable std::string lastError_;
};

// ============================================================
//  nova::PluginRegistry — sab loaded plugins ka hisaab
// ============================================================
class PluginRegistry {
public:
    PluginRegistry() = default;
    ~PluginRegistry();

    PluginRegistry(const PluginRegistry&) = delete;
    PluginRegistry& operator=(const PluginRegistry&) = delete;

    // ---- add ----
    bool load(const std::string& path, std::string* error = nullptr);       // dynamic
    bool addStatic(const NovaPluginDescriptor& descriptor, std::string* error = nullptr);
    bool addStatic(const std::string& name, const std::string& version,
                   int (*init)(void) = nullptr, void (*shutdown)(void) = nullptr,
                   std::string* error = nullptr);

    // ---- hatao ----
    bool unload(const std::string& name);      // shutdown + library band
    void unloadAll();

    // ---- chalana ----
    int initAll();                             // kitne plugins init hue
    void shutdownAll();

    // ---- dhoondho ----
    bool has(const std::string& name) const;
    const Plugin* find(const std::string& name) const;
    Plugin* find(const std::string& name);
    std::vector<std::string> names() const;
    std::size_t count() const { return plugins_.size(); }
    std::size_t dynamicCount() const;
    std::size_t staticCount() const;
    const std::string& lastError() const { return lastError_; }
    const std::vector<std::unique_ptr<Plugin>>& plugins() const { return plugins_; }

private:
    std::vector<std::unique_ptr<Plugin>> plugins_;
    std::string lastError_;
};

} // namespace nova
