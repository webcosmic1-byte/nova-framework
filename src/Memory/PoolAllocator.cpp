// ============================================================
//  nova::PoolAllocator — implementation
// ============================================================

#include <nova/Memory/PoolAllocator.hpp>

#include <cstddef>
#include <cstdlib>
#include <new>

namespace nova {

namespace {
constexpr std::size_t kPoolAlign = alignof(std::max_align_t);
std::size_t roundUp(std::size_t v, std::size_t a) { return (v + a - 1) / a * a; }
} // namespace

PoolAllocator::PoolAllocator(std::size_t blockSize, std::size_t blocksPerChunk)
    : blockSize_(roundUp(blockSize == 0 ? 1 : blockSize, kPoolAlign)),
      blocksPerChunk_(blocksPerChunk == 0 ? 1 : blocksPerChunk)
{
}

PoolAllocator::~PoolAllocator()
{
    for (auto* chunk : chunks_) std::free(chunk);
}

void PoolAllocator::addChunk()
{
    if (blocksPerChunk_ > static_cast<std::size_t>(-1) / blockSize_) throw std::bad_alloc();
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
    // sirf apna block, aur sirf ek baar (double free se free list me duplicate -> aliasing)
    bool known = false;
    bool alreadyFree = false;
    for (std::size_t c = 0; c < chunks_.size() && !known; ++c) {
        const std::uint8_t* base = chunks_[c];
        const std::uint8_t* p = static_cast<const std::uint8_t*>(block);
        if (p < base || p >= base + blockSize_ * blocksPerChunk_) continue;
        const std::size_t off = static_cast<std::size_t>(p - base);
        if (off % blockSize_ != 0) break;     // beech ka pointer — hamara nahi
        known = true;
        for (const void* f : freeList_) {
            if (f == block) { alreadyFree = true; break; }
        }
    }
    if (!known || alreadyFree) return;
    freeList_.push_back(block);
    if (allocated_ > 0) --allocated_;
}

} // namespace nova
