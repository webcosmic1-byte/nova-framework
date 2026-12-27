#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nova {

// ============================================================
//  nova::PoolAllocator — ek hi size ke blocks ka pool (free list)
//
//  Usage:
//      nova::PoolAllocator pool(sizeof(MyStruct));    // fixed block size
//      void* p = pool.allocate();
//      pool.deallocate(p);
//
//  Bar-bar same size ke chhote objects (nodes, particles) ke liye —
//  malloc/free se tez, fragmentation nahi.
// ============================================================
class PoolAllocator {
public:
    explicit PoolAllocator(std::size_t blockSize, std::size_t blocksPerChunk = 64);
    ~PoolAllocator();

    PoolAllocator(const PoolAllocator&) = delete;
    PoolAllocator& operator=(const PoolAllocator&) = delete;

    void* allocate();
    void deallocate(void* block);

    std::size_t blockSize() const { return blockSize_; }
    std::size_t allocated() const { return allocated_; }
    std::size_t chunks() const { return chunks_.size(); }

private:
    std::size_t blockSize_;
    std::size_t blocksPerChunk_;
    std::vector<std::uint8_t*> chunks_;
    std::vector<void*> freeList_;
    std::size_t allocated_ = 0;

    void addChunk();
};

} // namespace nova
