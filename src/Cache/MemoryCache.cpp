#include <nova/Cache/MemoryCache.hpp>

#include <chrono>

namespace nova {

namespace {

std::int64_t nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

bool isExpired(std::int64_t expiresAt)
{
    return expiresAt != 0 && expiresAt <= nowSeconds();
}

} // namespace

bool MemoryCache::fetch(const std::string& key, Json& value, std::int64_t& expiresAt)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    if (isExpired(it->second.expiresAt)) {
        entries_.erase(it);
        return false;
    }
    value = it->second.value;
    expiresAt = it->second.expiresAt;
    return true;
}

void MemoryCache::store(const std::string& key, const Json& value, std::int64_t expiresAt)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Entry entry;
    entry.value = value;
    entry.expiresAt = expiresAt;
    entries_[key] = std::move(entry);
}

bool MemoryCache::remove(const std::string& key)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.erase(key) > 0;
}

void MemoryCache::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
}

std::vector<std::string> MemoryCache::keys()
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const auto& item : entries_) {
        if (isExpired(item.second.expiresAt)) continue;
        out.push_back(item.first);
    }
    return out;
}

std::size_t MemoryCache::size() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t n = 0;
    for (const auto& item : entries_) {
        if (!isExpired(item.second.expiresAt)) ++n;
    }
    return n;
}

} // namespace nova
