#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nova {

// ============================================================
//  nova::ArenaAllocator — bump allocator (chunk me memory)
//
//  Usage:
//      nova::ArenaAllocator arena;            // 4 KiB chunks
//      void* p = arena.allocate(100);         // 100 byte, aligned
//      char* s = arena.create<char>(5);       // 5 char
//      arena.reset();                          // sab kuch wapas free (O(1))
//
//      // ek hi baar me sab free karna ho (parse, frame, request ke liye)
// ============================================================
class ArenaAllocator {
public:
    explicit ArenaAllocator(std::size_t chunkSize = 4096);
    ~ArenaAllocator();

    ArenaAllocator(const ArenaAllocator&) = delete;
    ArenaAllocator& operator=(const ArenaAllocator&) = delete;

    void* allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t));

    template <typename T, typename... Args>
    T* create(Args&&... args)
    {
        void* memory = allocate(sizeof(T), alignof(T));
        return new (memory) T(std::forward<Args>(args)...);
    }

    void reset();                          // sab chunks wapas free
    std::size_t used() const { return used_; }
    std::size_t chunks() const { return chunks_.size(); }

private:
    struct Chunk {
        std::uint8_t* data = nullptr;   // aligned base (offset isi se ginte hain)
        std::size_t size = 0;
        std::size_t offset = 0;
        std::uint8_t* raw = nullptr;    // malloc se mila asli pointer (free ke liye)
    };

    std::vector<Chunk> chunks_;
    std::size_t chunkSize_;
    std::size_t used_ = 0;

    Chunk* current();
    static std::size_t alignUp(std::size_t value, std::size_t alignment);
};

} // namespace nova
