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

bool MemoryCache::storeIfAbsent(const std::string& key, const Json& value, std::int64_t expiresAt)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        if (!isExpired(it->second.expiresAt)) return false;   // key zinda hai
        entries_.erase(it);                                   // expire ho gayi = absent
    }
    Entry entry;
    entry.value = value;
    entry.expiresAt = expiresAt;
    entries_[key] = std::move(entry);
    return true;
}

bool MemoryCache::incrementIfBelow(const std::string& key, long long limit, int decaySeconds,
                                   long long& newValue)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    const bool found = (it != entries_.end()) && !isExpired(it->second.expiresAt);
    if (it != entries_.end() && !found) {
        entries_.erase(it);
        it = entries_.end();
    }

    long long current = 0;
    if (found && it->second.value.isNumber()) current = it->second.value.toLong();
    if (found && current >= limit) {
        newValue = current;
        return false;
    }

    newValue = current + 1;
    if (found) {
        it->second.value = Json(newValue);        // TTL wahi rehta hai
        return true;
    }
    Entry entry;
    entry.value = Json(newValue);
    entry.expiresAt = decaySeconds > 0 ? nowSeconds() + decaySeconds : 0;
    entries_[key] = std::move(entry);
    return true;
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
