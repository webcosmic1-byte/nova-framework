// ============================================================
//  nova::Plugin — dynamic library loading (POSIX: dlopen,
//  Windows: LoadLibrary). Sab platform-specific code yahin hai.
// ============================================================

#include <nova/Plugin.hpp>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

namespace nova {

namespace {

// ---- ek library kholo ----
void* openLibrary(const std::string& path, std::string& error)
{
#if defined(_WIN32)
    HMODULE handle = ::LoadLibraryA(path.c_str());
    if (handle == nullptr) {
        error = "plugin library nahi khuli: " + path + " (Windows error " +
                std::to_string(static_cast<long long>(::GetLastError())) + ")";
        return nullptr;
    }
    return static_cast<void*>(handle);
#else
    void* handle = ::dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        const char* detail = ::dlerror();
        error = "plugin library nahi khuli: " + path + " (" + (detail == nullptr ? "unknown" : detail) + ")";
        return nullptr;
    }
    return handle;
#endif
}

// ---- ek symbol dhoondho ----
void* findSymbol(void* handle, const std::string& symbol, std::string& error)
{
#if defined(_WIN32)
    FARPROC found = ::GetProcAddress(static_cast<HMODULE>(handle), symbol.c_str());
    if (found == nullptr) {
        error = "symbol nahi mila: " + symbol;
        return nullptr;
    }
    return reinterpret_cast<void*>(found);
#else
    ::dlerror();                                   // purani error saaf
    void* found = ::dlsym(handle, symbol.c_str());
    const char* detail = ::dlerror();
    if (detail != nullptr) {
        error = "symbol nahi mila: " + symbol + " (" + detail + ")";
        return nullptr;
    }
    return found;
#endif
}

void closeLibrary(void* handle)
{
    if (handle == nullptr) {
        return;
    }
#if defined(_WIN32)
    ::FreeLibrary(static_cast<HMODULE>(handle));
#else
    ::dlclose(handle);
#endif
}

// symbol ka function-pointer type (portable typedef)
using DescriptorFn = const NovaPluginDescriptor* (*)(void);

} // namespace

// ============================================================
//  Plugin
// ============================================================

Plugin::~Plugin()
{
    if (initialized_) {
        shutdown();
    }
    if (handle_ != nullptr) {
        closeLibrary(handle_);
        handle_ = nullptr;
    }
}

Plugin::Plugin(Plugin&& other) noexcept
    : handle_(other.handle_),
      valid_(other.valid_),
      initialized_(other.initialized_),
      apiVersion_(other.apiVersion_),
      initFn_(other.initFn_),
      shutdownFn_(other.shutdownFn_),
      name_(std::move(other.name_)),
      version_(std::move(other.version_)),
      path_(std::move(other.path_)),
      lastError_(std::move(other.lastError_))
{
    other.handle_ = nullptr;
    other.valid_ = false;
    other.initialized_ = false;
    other.initFn_ = nullptr;
    other.shutdownFn_ = nullptr;
}

Plugin& Plugin::operator=(Plugin&& other) noexcept
{
    if (this != &other) {
        if (initialized_) {
            shutdown();
        }
        if (handle_ != nullptr) {
            closeLibrary(handle_);
        }
        handle_ = other.handle_;
        valid_ = other.valid_;
        initialized_ = other.initialized_;
        apiVersion_ = other.apiVersion_;
        initFn_ = other.initFn_;
        shutdownFn_ = other.shutdownFn_;
        name_ = std::move(other.name_);
        version_ = std::move(other.version_);
        path_ = std::move(other.path_);
        lastError_ = std::move(other.lastError_);
        other.handle_ = nullptr;
        other.valid_ = false;
        other.initialized_ = false;
        other.initFn_ = nullptr;
        other.shutdownFn_ = nullptr;
    }
    return *this;
}

Plugin Plugin::load(const std::string& path, std::string* error)
{
    Plugin plugin;
    plugin.path_ = path;

    std::string problem;
    void* handle = openLibrary(path, problem);
    if (handle == nullptr) {
        plugin.setError(problem);
        if (error != nullptr) {
            *error = problem;
        }
        return plugin;
    }

    // descriptor ka entry point
    std::string symbolError;
    void* symbol = findSymbol(handle, NOVA_PLUGIN_DESCRIPTOR_SYMBOL, symbolError);
    if (symbol == nullptr) {
        closeLibrary(handle);
        plugin.setError(symbolError + " (plugin me nova_plugin_descriptor() hona chahiye)");
        if (error != nullptr) {
            *error = plugin.lastError();
        }
        return plugin;
    }

    DescriptorFn entry = reinterpret_cast<DescriptorFn>(symbol);
    const NovaPluginDescriptor* descriptor = entry();
    if (descriptor == nullptr) {
        closeLibrary(handle);
        plugin.setError("plugin ka descriptor nullptr hai: " + path);
        if (error != nullptr) {
            *error = plugin.lastError();
        }
        return plugin;
    }

    if (descriptor->nova_plugin_api_version != NOVA_PLUGIN_API_VERSION) {
        closeLibrary(handle);
        plugin.setError("plugin API version match nahi karta: " + path + " (plugin " +
                        std::to_string(descriptor->nova_plugin_api_version) + ", nova " +
                        std::to_string(NOVA_PLUGIN_API_VERSION) + ")");
        if (error != nullptr) {
            *error = plugin.lastError();
        }
        return plugin;
    }

    plugin.handle_ = handle;
    plugin.valid_ = true;
    plugin.apiVersion_ = descriptor->nova_plugin_api_version;
    plugin.name_ = descriptor->name == nullptr ? std::string("unnamed") : std::string(descriptor->name);
    plugin.version_ = descriptor->version == nullptr ? std::string("0.0.0") : std::string(descriptor->version);
    plugin.initFn_ = descriptor->init;
    plugin.shutdownFn_ = descriptor->shutdown;
    if (error != nullptr) {
        error->clear();
    }
    return plugin;
}

Plugin Plugin::fromStatic(const NovaPluginDescriptor& descriptor, std::string* error)
{
    Plugin plugin;
    if (descriptor.nova_plugin_api_version != NOVA_PLUGIN_API_VERSION) {
        plugin.setError("static plugin ka API version match nahi karta (plugin " +
                        std::to_string(descriptor.nova_plugin_api_version) + ", nova " +
                        std::to_string(NOVA_PLUGIN_API_VERSION) + ")");
        if (error != nullptr) {
            *error = plugin.lastError();
        }
        return plugin;
    }
    plugin.valid_ = true;
    plugin.apiVersion_ = descriptor.nova_plugin_api_version;
    plugin.name_ = descriptor.name == nullptr ? std::string("unnamed") : std::string(descriptor.name);
    plugin.version_ = descriptor.version == nullptr ? std::string("0.0.0") : std::string(descriptor.version);
    plugin.initFn_ = descriptor.init;
    plugin.shutdownFn_ = descriptor.shutdown;
    if (error != nullptr) {
        error->clear();
    }
    return plugin;
}

NovaPluginDescriptor Plugin::descriptor() const
{
    NovaPluginDescriptor out;
    out.nova_plugin_api_version = apiVersion_;
    out.name = name_.empty() ? nullptr : name_.c_str();
    out.version = version_.empty() ? nullptr : version_.c_str();
    out.init = initFn_;
    out.shutdown = shutdownFn_;
    return out;
}

void* Plugin::rawSymbol(const std::string& symbol) const
{
    lastError_.clear();
    if (!valid_) {
        lastError_ = "plugin loaded nahi hai";
        return nullptr;
    }
    if (handle_ == nullptr) {
        // static plugin ka symbol table system linker ke paas hai, humare paas nahi
        lastError_ = "static plugin me symbol lookup nahi hota: " + symbol;
        return nullptr;
    }
    std::string problem;
    void* found = findSymbol(handle_, symbol, problem);
    if (found == nullptr) {
        lastError_ = problem;
    }
    return found;
}

bool Plugin::hasSymbol(const std::string& symbol) const
{
    return rawSymbol(symbol) != nullptr;
}

bool Plugin::init()
{
    if (!valid_) {
        setError("plugin loaded nahi hai");
        return false;
    }
    if (initialized_) {
        return true;
    }
    if (initFn_ != nullptr) {
        const int code = initFn_();
        if (code != 0) {
            setError("plugin init() ne " + std::to_string(code) + " lauta diya: " + name_);
            return false;
        }
    }
    initialized_ = true;
    return true;
}

void Plugin::shutdown()
{
    if (!initialized_) {
        return;
    }
    initialized_ = false;
    if (shutdownFn_ != nullptr) {
        shutdownFn_();
    }
}

bool Plugin::unload()
{
    if (initialized_) {
        shutdown();
    }
    if (handle_ == nullptr) {
        return true;      // static plugin — kuch band karne ko nahi
    }
    closeLibrary(handle_);
    handle_ = nullptr;
    valid_ = false;
    return true;
}

// ============================================================
//  PluginRegistry
// ============================================================

PluginRegistry::~PluginRegistry()
{
    unloadAll();
}

bool PluginRegistry::load(const std::string& path, std::string* error)
{
    std::string problem;
    Plugin plugin = Plugin::load(path, &problem);
    if (!plugin.isValid()) {
        lastError_ = problem;
        if (error != nullptr) {
            *error = problem;
        }
        return false;
    }
    if (has(plugin.name())) {
        lastError_ = "plugin pehle se loaded hai: " + plugin.name();
        if (error != nullptr) {
            *error = lastError_;
        }
        return false;       // plugin ka destructor library band kar dega
    }
    lastError_.clear();
    if (error != nullptr) {
        error->clear();
    }
    plugins_.push_back(std::make_unique<Plugin>(std::move(plugin)));
    return true;
}

bool PluginRegistry::addStatic(const NovaPluginDescriptor& descriptor, std::string* error)
{
    std::string problem;
    Plugin plugin = Plugin::fromStatic(descriptor, &problem);
    if (!plugin.isValid()) {
        lastError_ = problem;
        if (error != nullptr) {
            *error = problem;
        }
        return false;
    }
    if (has(plugin.name())) {
        lastError_ = "plugin pehle se registered hai: " + plugin.name();
        if (error != nullptr) {
            *error = lastError_;
        }
        return false;
    }
    lastError_.clear();
    if (error != nullptr) {
        error->clear();
    }
    plugins_.push_back(std::make_unique<Plugin>(std::move(plugin)));
    return true;
}

bool PluginRegistry::addStatic(const std::string& name, const std::string& version,
                               int (*init)(void), void (*shutdown)(void), std::string* error)
{
    NovaPluginDescriptor descriptor;
    descriptor.nova_plugin_api_version = NOVA_PLUGIN_API_VERSION;
    descriptor.name = name.c_str();
    descriptor.version = version.c_str();
    descriptor.init = init;
    descriptor.shutdown = shutdown;
    return addStatic(descriptor, error);
}

bool PluginRegistry::unload(const std::string& name)
{
    for (auto it = plugins_.begin(); it != plugins_.end(); ++it) {
        if ((*it)->name() == name) {
            (*it)->unload();
            plugins_.erase(it);
            return true;
        }
    }
    lastError_ = "plugin nahi mila: " + name;
    return false;
}

void PluginRegistry::unloadAll()
{
    for (auto& plugin : plugins_) {
        plugin->unload();
    }
    plugins_.clear();
}

int PluginRegistry::initAll()
{
    int started = 0;
    for (auto& plugin : plugins_) {
        if (plugin->init()) {
            ++started;
        } else {
            lastError_ = plugin->lastError();
        }
    }
    return started;
}

void PluginRegistry::shutdownAll()
{
    for (auto& plugin : plugins_) {
        plugin->shutdown();
    }
}

bool PluginRegistry::has(const std::string& name) const
{
    return find(name) != nullptr;
}

const Plugin* PluginRegistry::find(const std::string& name) const
{
    for (const auto& plugin : plugins_) {
        if (plugin->name() == name) {
            return plugin.get();
        }
    }
    return nullptr;
}

Plugin* PluginRegistry::find(const std::string& name)
{
    for (auto& plugin : plugins_) {
        if (plugin->name() == name) {
            return plugin.get();
        }
    }
    return nullptr;
}

std::vector<std::string> PluginRegistry::names() const
{
    std::vector<std::string> out;
    out.reserve(plugins_.size());
    for (const auto& plugin : plugins_) {
        out.push_back(plugin->name());
    }
    return out;
}

std::size_t PluginRegistry::dynamicCount() const
{
    std::size_t total = 0;
    for (const auto& plugin : plugins_) {
        if (plugin->isDynamic()) {
            ++total;
        }
    }
    return total;
}

std::size_t PluginRegistry::staticCount() const
{
    return plugins_.size() - dynamicCount();
}

} // namespace nova
