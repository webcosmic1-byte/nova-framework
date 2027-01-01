#pragma once

#include <cstddef>
#include <iterator>
#include <list>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::LruCache<K, V> — O(1) LRU cache
//
//      nova::LruCache<std::string, int> cache(2);
//      cache.put("a", 1);
//      cache.put("b", 2);
//      cache.get("a", out);      // hit -> "a" ab MRU ban gaya
//      cache.put("c", 3);        // "b" evict (sabse purana)
//      cache.evictions();        // 1
//
//  Andar: std::list (MRU -> LRU order) + unordered_map (key -> node).
//  Isliye get/put/erase sab O(1). K me std::hash aur operator== chahiye.
// ============================================================
template <typename K, typename V>
class LruCache {
public:
    explicit LruCache(std::size_t capacity = 64) : capacity_(capacity) {}

    // key mila to true, aur out me value daal deta hai (node MRU ban jata hai)
    bool get(const K& key, V& out)
    {
        const auto it = map_.find(key);
        if (it == map_.end()) {
            ++misses_;
            return false;
        }
        ++hits_;
        // MRU (front) par shift karo
        entries_.splice(entries_.begin(), entries_, it->second);
        out = it->second->second;
        return true;
    }

    // pointer chahiye to (nullptr = miss)
    V* get(const K& key)
    {
        const auto it = map_.find(key);
        if (it == map_.end()) {
            ++misses_;
            return nullptr;
        }
        ++hits_;
        entries_.splice(entries_.begin(), entries_, it->second);
        return &it->second->second;
    }

    // bina order badle / bina stats chhue dekho
    const V* peek(const K& key) const
    {
        const auto it = map_.find(key);
        if (it == map_.end()) return nullptr;
        return &it->second->second;
    }

    bool contains(const K& key) const { return map_.find(key) != map_.end(); }

    // value daalo (already tha to update + MRU). capacity 0 ho to kuch nahi hota.
    void put(const K& key, const V& value)
    {
        if (capacity_ == 0) return;

        const auto it = map_.find(key);
        if (it != map_.end()) {
            it->second->second = value;
            entries_.splice(entries_.begin(), entries_, it->second);
            return;
        }

        // jagah nahi -> sabse purana (back) evict
        while (entries_.size() >= capacity_) {
            evictOldest();
        }
        entries_.push_front(std::make_pair(key, value));
        map_[key] = entries_.begin();
    }

    bool erase(const K& key)
    {
        const auto it = map_.find(key);
        if (it == map_.end()) return false;
        entries_.erase(it->second);
        map_.erase(it);
        return true;
    }

    void clear()
    {
        entries_.clear();
        map_.clear();
    }

    std::size_t size() const { return entries_.size(); }
    bool empty() const { return entries_.empty(); }
    std::size_t capacity() const { return capacity_; }
    std::size_t evictions() const { return evictions_; }
    std::size_t hits() const { return hits_; }
    std::size_t misses() const { return misses_; }

    // capacity chhota karne par turant evict hota hai
    void setCapacity(std::size_t capacity)
    {
        capacity_ = capacity;
        while (entries_.size() > capacity_) evictOldest();
    }

    // MRU se LRU ke order me keys
    std::vector<K> keys() const
    {
        std::vector<K> out;
        out.reserve(entries_.size());
        for (const auto& entry : entries_) out.push_back(entry.first);
        return out;
    }

private:
    using Entry = std::pair<K, V>;
    using List = std::list<Entry>;

    void evictOldest()
    {
        if (entries_.empty()) return;
        const auto last = std::prev(entries_.end());
        map_.erase(last->first);
        entries_.erase(last);
        ++evictions_;
    }

    std::size_t capacity_;
    std::size_t evictions_ = 0;
    std::size_t hits_ = 0;
    std::size_t misses_ = 0;
    List entries_;
    std::unordered_map<K, typename List::iterator> map_;
};

} // namespace nova
