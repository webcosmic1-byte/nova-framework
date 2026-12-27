#pragma once

#include <cstddef>
#include <deque>
#include <new>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::ObjectPool<T> — T objects ka pool (construct/destroy ke saath)
//
//  Usage:
//      nova::ObjectPool<Bullet> pool;
//      Bullet* b = pool.create(/* ctor args */);
//      pool.destroy(b);
//
//      // ya acquire/release (constructor/destructor apne aap)
//      Bullet* b2 = pool.acquire();
//      pool.release(b2);
//
//  create() T ka constructor chalata hai; destroy() destructor chalata hai.
//  release() sirf memory wapas karta hai (destructor nahi) — POD ke liye.
// ============================================================
template <typename T>
class ObjectPool {
public:
    explicit ObjectPool(std::size_t reserveCount = 0)
    {
        (void)reserveCount;   // deque me reserve nahi hota
    }

    ~ObjectPool() { clear(); }

    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;

    template <typename... Args>
    T* create(Args&&... args)
    {
        void* memory = acquireRaw();
        T* object = new (memory) T(std::forward<Args>(args)...);
        live_.push_back(object);
        return object;
    }

    void destroy(T* object)
    {
        if (object == nullptr) return;
        object->~T();
        releaseRaw(object);
    }

    T* acquire() { return create(); }
    void release(T* object) { releaseRaw(object); }

    void clear()
    {
        for (T* object : live_) {
            object->~T();
            releaseRaw(object);
        }
        live_.clear();
    }

    std::size_t liveCount() const { return live_.size(); }
    std::size_t capacity() const { return slots_.size(); }

private:
    struct Slot {
        alignas(T) unsigned char storage[sizeof(T)];
        bool used = false;
    };

    std::deque<Slot> slots_;   // deque: push_back par purane slots ke pointers stable rehte hain
    std::vector<std::size_t> freeSlots_;
    std::vector<T*> live_;

    void* acquireRaw()
    {
        if (!freeSlots_.empty()) {
            const std::size_t index = freeSlots_.back();
            freeSlots_.pop_back();
            slots_[index].used = true;
            return slots_[index].storage;
        }
        slots_.push_back(Slot{});
        slots_.back().used = true;
        return slots_.back().storage;
    }

    void releaseRaw(T* object)
    {
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            if (reinterpret_cast<T*>(slots_[i].storage) == object) {
                slots_[i].used = false;
                freeSlots_.push_back(i);
                break;
            }
        }
        for (std::size_t i = 0; i < live_.size(); ++i) {
            if (live_[i] == object) {
                live_.erase(live_.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
    }
};

} // namespace nova
