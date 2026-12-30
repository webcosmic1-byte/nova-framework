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
        const std::size_t index = acquireSlot();
        void* memory = slots_[index].storage;
        T* object = nullptr;
        try {
            object = new (memory) T(std::forward<Args>(args)...);
        } catch (...) {
            // Constructor throw ho gaya: slot wapas free karo, warna pool
            // ka ek slot hamesha ke liye gayab ho jata tha.
            slots_[index].used = false;
            freeSlots_.push_back(index);
            throw;
        }
        live_.push_back(object);
        return object;
    }

    void destroy(T* object)
    {
        if (object == nullptr) return;
        const std::size_t slot = slotOf(object);
        if (slot == kNoSlot || !slots_[slot].used) return;   // is pool ka nahi / already destroyed
        object->~T();
        slots_[slot].used = false;
        freeSlots_.push_back(slot);
        removeLive(object);
    }

    T* acquire() { return create(); }
    void release(T* object)
    {
        if (object == nullptr) return;
        const std::size_t slot = slotOf(object);
        if (slot == kNoSlot || !slots_[slot].used) return;   // double release / foreign pointer
        slots_[slot].used = false;
        freeSlots_.push_back(slot);
        removeLive(object);
    }

    void clear()
    {
        // live_ ko iterate karte hue erase nahi karna (iterator invalidation)
        while (!live_.empty()) {
            T* object = live_.back();
            const std::size_t slot = slotOf(object);
            object->~T();
            if (slot != kNoSlot && slots_[slot].used) {
                slots_[slot].used = false;
                freeSlots_.push_back(slot);
            }
            live_.pop_back();
        }
    }

    std::size_t liveCount() const { return live_.size(); }
    std::size_t capacity() const { return slots_.size(); }

private:
    static constexpr std::size_t kNoSlot = static_cast<std::size_t>(-1);

    struct Slot {
        alignas(T) unsigned char storage[sizeof(T)];
        bool used = false;
    };

    std::deque<Slot> slots_;   // deque: push_back par purane slots ke pointers stable rehte hain
    std::vector<std::size_t> freeSlots_;
    std::vector<T*> live_;

    // slot ka index deta hai (used = true mark karke)
    std::size_t acquireSlot()
    {
        if (!freeSlots_.empty()) {
            const std::size_t index = freeSlots_.back();
            freeSlots_.pop_back();
            slots_[index].used = true;
            return index;
        }
        slots_.push_back(Slot{});
        slots_.back().used = true;
        return slots_.size() - 1;
    }

    std::size_t slotOf(const T* object) const
    {
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            if (reinterpret_cast<const T*>(slots_[i].storage) == object) return i;
        }
        return kNoSlot;
    }

    void removeLive(T* object)
    {
        for (std::size_t i = 0; i < live_.size(); ++i) {
            if (live_[i] == object) {
                live_.erase(live_.begin() + static_cast<std::ptrdiff_t>(i));
                return;
            }
        }
    }
};

} // namespace nova
