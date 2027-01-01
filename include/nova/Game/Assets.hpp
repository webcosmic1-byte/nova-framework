#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Game assets — AssetManager (load, cache, hot reload, manifest)
//
//  Usage:
//      nova::AssetManager assets("assets");          // root folder
//      assets.loadManifest("assets/manifest.json");  // {"hero": "sprites/hero.txt"}
//
//      nova::AssetHandle<std::string> text = assets.loadText("hero");
//      nova::AssetHandle<nova::Json>   data = assets.loadJson("levels/level1.json");
//      nova::AssetHandle<std::vector<std::uint8_t>> raw = assets.loadBinary("sound.ogg");
//
//      if (text) { std::cout << text.get(); }
//      text.useCount();            // kitne handles is asset ko pakde hain
//
//      // hot reload — file badli to wahi handle naya data dikhata hai
//      assets.setHotReload(true);
//      assets.reloadChanged();     // kitne assets reload hue, wo return
//
//  Cache path par hota hai, isliye same file dobara load karne par wahi
//  object milta hai (dobara disk se nahi padha jaata). Handle shared_ptr
//  jaisa hai: copy karo to ref count badhta hai, reset() karo to ghatta hai.
// ============================================================

// ek asset ka data — reload par isi object ki value badalti hai
template <typename T>
struct AssetData {
    T value{};
    std::string path;
    std::int64_t modified = 0;   // file ka modified time (ticks)
    std::uintmax_t size = 0;     // file ka size
    bool loaded = false;
    std::string error;
    // kitne AssetHandle is data ko pakde hain (cache ka apna shared_ptr isme
    // nahi ginta — pehle useCount() cache wala ref bhi jod deta tha)
    std::size_t handleCount = 0;
};

template <typename T>
class AssetHandle {
public:
    AssetHandle() = default;
    explicit AssetHandle(std::shared_ptr<AssetData<T>> data) : data_(std::move(data)) { retain(); }
    AssetHandle(const AssetHandle& other) : data_(other.data_) { retain(); }
    AssetHandle(AssetHandle&& other) noexcept : data_(std::move(other.data_)) {}
    AssetHandle& operator=(const AssetHandle& other)
    {
        if (this != &other) {
            release();
            data_ = other.data_;
            retain();
        }
        return *this;
    }
    AssetHandle& operator=(AssetHandle&& other) noexcept
    {
        if (this != &other) {
            release();
            data_ = std::move(other.data_);
        }
        return *this;
    }
    ~AssetHandle() { release(); }

    bool valid() const { return data_ != nullptr && data_->loaded; }
    explicit operator bool() const { return valid(); }

    T& get() { return data_->value; }
    const T& get() const { return data_->value; }
    T* operator->() { return &data_->value; }
    const T* operator->() const { return &data_->value; }
    T& operator*() { return data_->value; }
    const T& operator*() const { return data_->value; }

    const std::string& path() const;
    const std::string& error() const;

    std::size_t useCount() const { return data_ ? data_->handleCount : 0; }
    void reset()
    {
        release();
        data_.reset();
    }
    const std::shared_ptr<AssetData<T>>& data() const { return data_; }

    bool operator==(const AssetHandle& other) const { return data_ == other.data_; }
    bool operator!=(const AssetHandle& other) const { return data_ != other.data_; }

private:
    void retain()
    {
        if (data_ != nullptr) { ++data_->handleCount; }
    }
    void release()
    {
        if (data_ != nullptr && data_->handleCount > 0) { --data_->handleCount; }
    }

    std::shared_ptr<AssetData<T>> data_;
};

template <typename T>
const std::string& AssetHandle<T>::path() const
{
    static const std::string empty;
    return data_ != nullptr ? data_->path : empty;
}

template <typename T>
const std::string& AssetHandle<T>::error() const
{
    static const std::string empty;
    return data_ != nullptr ? data_->error : empty;
}

// hot reload ke liye file ka stamp (dono header aur .cpp me use hote hain)
std::int64_t fileModifiedTime(const std::string& path);
std::uintmax_t fileSize(const std::string& path);

// ============================================================
//  nova::AssetManager
// ============================================================
class AssetManager {
public:
    explicit AssetManager(const std::string& root = ".");

    void setRoot(const std::string& root);
    const std::string& root() const { return root_; }

    // ---- manifest: JSON {"naam": "path/root/se/relative"} ----
    bool loadManifest(const std::string& manifestPath);
    void setManifestEntry(const std::string& name, const std::string& path);
    bool hasName(const std::string& name) const;
    std::string resolve(const std::string& name) const;   // naam -> file ka path
    std::vector<std::string> manifestNames() const;

    // ---- built-in loaders ----
    AssetHandle<std::string> loadText(const std::string& name);
    AssetHandle<Json> loadJson(const std::string& name);
    AssetHandle<std::vector<std::uint8_t>> loadBinary(const std::string& name);

    // ---- apna loader (apne type ke liye) ----
    // loader(path, out, error) -> true = theek, false = error message ke saath
    template <typename T>
    void setLoader(std::function<bool(const std::string& path, T& out, std::string& error)> loader);

    template <typename T>
    AssetHandle<T> load(const std::string& name);

    // ---- hot reload ----
    void setHotReload(bool enabled) { hotReload_ = enabled; }
    bool hotReload() const { return hotReload_; }
    int reloadChanged();     // badli hui files dobara load karta hai, count return
                             // (hot reload off ho to kuch nahi karta, 0 deta hai)

    // ---- manage ----
    void unload(const std::string& name);
    void clear();
    std::size_t count() const;
    std::vector<std::string> loaded() const;

    const std::string& lastError() const { return lastError_; }

private:
    struct SlotBase {
        virtual ~SlotBase() = default;
        virtual bool reloadIfChanged() = 0;
    };

    template <typename T>
    struct Slot : SlotBase {
        std::shared_ptr<AssetData<T>> data;
        std::function<bool(const std::string&, void*, std::string&)> loader;

        bool reloadIfChanged() override;
    };

    std::unordered_map<std::type_index, std::unordered_map<std::string, std::shared_ptr<SlotBase>>> cache_;
    std::unordered_map<std::type_index, std::function<bool(const std::string&, void*, std::string&)>> loaders_;
    std::vector<std::pair<std::string, std::string>> manifest_;   // naam, path
    std::string root_;
    std::string lastError_;
    bool hotReload_ = false;
};

// ============================================================
//  template part
// ============================================================

template <typename T>
bool AssetManager::Slot<T>::reloadIfChanged()
{
    if (!data) { return false; }
    const std::int64_t modified = fileModifiedTime(data->path);
    const std::uintmax_t size = fileSize(data->path);
    const bool attempted = data->loaded || !data->error.empty();
    if (attempted && modified == data->modified && size == data->size) { return false; }

    std::string error;
    const bool ok = loader ? loader(data->path, &data->value, error) : false;
    data->modified = modified;
    data->size = size;
    if (ok) {
        data->loaded = true;
        data->error.clear();
    } else {
        data->error = error.empty() ? std::string("load failed") : error;
    }
    return true;
}

template <typename T>
void AssetManager::setLoader(std::function<bool(const std::string& path, T& out, std::string& error)> loader)
{
    loaders_[std::type_index(typeid(T))] =
        [loader](const std::string& path, void* out, std::string& error) {
            return loader(path, *static_cast<T*>(out), error);
        };
}

template <typename T>
AssetHandle<T> AssetManager::load(const std::string& name)
{
    const std::string path = resolve(name);

    std::unordered_map<std::string, std::shared_ptr<SlotBase>>& perType =
        cache_[std::type_index(typeid(T))];
    auto found = perType.find(path);
    if (found != perType.end()) {
        return AssetHandle<T>(static_cast<Slot<T>&>(*found->second).data);
    }

    auto slot = std::make_shared<Slot<T>>();
    slot->data = std::make_shared<AssetData<T>>();
    slot->data->path = path;

    auto loaderIt = loaders_.find(std::type_index(typeid(T)));
    if (loaderIt != loaders_.end()) {
        slot->loader = loaderIt->second;
    }

    if (!slot->loader) {
        slot->data->error = "no loader for this type";
        lastError_ = slot->data->error;
    } else {
        std::string error;
        const bool ok = slot->loader(path, &slot->data->value, error);
        slot->data->modified = fileModifiedTime(path);
        slot->data->size = fileSize(path);
        slot->data->loaded = ok;
        if (!ok) {
            slot->data->error = error.empty() ? std::string("load failed") : error;
            lastError_ = slot->data->error;
        }
    }

    perType.emplace(path, slot);
    return AssetHandle<T>(slot->data);
}

} // namespace nova
