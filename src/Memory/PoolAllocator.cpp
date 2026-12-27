// ============================================================
//  nova::PoolAllocator — implementation
// ============================================================

#include <nova/Memory/PoolAllocator.hpp>

#include <cstdlib>
#include <new>

namespace nova {

PoolAllocator::PoolAllocator(std::size_t blockSize, std::size_t blocksPerChunk)
    : blockSize_(blockSize == 0 ? 1 : blockSize), blocksPerChunk_(blocksPerChunk == 0 ? 1 : blocksPerChunk)
{
}

PoolAllocator::~PoolAllocator()
{
    for (auto* chunk : chunks_) std::free(chunk);
}

void PoolAllocator::addChunk()
{
    const std::size_t size = blockSize_ * blocksPerChunk_;
    auto* data = static_cast<std::uint8_t*>(std::malloc(size));
    if (data == nullptr) throw std::bad_alloc();
    chunks_.push_back(data);

    for (std::size_t i = 0; i < blocksPerChunk_; ++i) {
        freeList_.push_back(data + i * blockSize_);
    }
}

void* PoolAllocator::allocate()
{
    if (freeList_.empty()) addChunk();
    void* block = freeList_.back();
    freeList_.pop_back();
    ++allocated_;
    return block;
}

void PoolAllocator::deallocate(void* block)
{
    if (block == nullptr) return;
    freeList_.push_back(block);
    if (allocated_ > 0) --allocated_;
}

} // namespace nova
