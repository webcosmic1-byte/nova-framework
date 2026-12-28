// ============================================================
//  nova::ArenaAllocator — implementation
// ============================================================

#include <nova/Memory/ArenaAllocator.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>

namespace nova {

ArenaAllocator::ArenaAllocator(std::size_t chunkSize) : chunkSize_(chunkSize == 0 ? 4096 : chunkSize) {}

ArenaAllocator::~ArenaAllocator() { reset(); }

std::size_t ArenaAllocator::alignUp(std::size_t value, std::size_t alignment)
{
    if (alignment <= 1) return value;
    if ((alignment & (alignment - 1)) != 0) {
        // power-of-two nahi (e.g. 3) -> agla power-of-two (4)
        std::size_t p = 1;
        while (p < alignment && p < (static_cast<std::size_t>(-1) >> 1)) p <<= 1;
        alignment = p;
    }
    if (value > static_cast<std::size_t>(-1) - (alignment - 1)) throw std::bad_alloc();
    return (value + alignment - 1) & ~(alignment - 1);
}

ArenaAllocator::Chunk* ArenaAllocator::current()
{
    if (chunks_.empty()) return nullptr;
    return &chunks_.back();
}

void* ArenaAllocator::allocate(std::size_t size, std::size_t alignment)
{
    if (size == 0) size = 1;
    if (alignment == 0) alignment = 1;
    // alignment ko power-of-two banao
    {
        std::size_t p = 1;
        while (p < alignment && p < (static_cast<std::size_t>(-1) >> 1)) p <<= 1;
        alignment = p;
    }
    if (size > static_cast<std::size_t>(-1) - alignment) throw std::bad_alloc();

    Chunk* chunk = current();
    if (chunk != nullptr) {
        const std::size_t start = alignUp(chunk->offset, alignment);
        if (start <= chunk->size && size <= chunk->size - start) {
            chunk->offset = start + size;
            used_ += size;
            return chunk->data + start;
        }
    }

    // naya chunk (over-aligned ke liye base pointer bhi align karo)
    const std::size_t need = size + alignment;
    const std::size_t chunkSize = (need > chunkSize_) ? need : chunkSize_;
    auto* data = static_cast<std::uint8_t*>(std::malloc(chunkSize));
    if (data == nullptr) throw std::bad_alloc();

    // malloc max_align_t tak aligned hai; usse zyada alignment chahiye to data ko aage karo
    const std::size_t start = (alignment > alignof(std::max_align_t))
                                  ? (alignment - (reinterpret_cast<std::uintptr_t>(data) % alignment)) % alignment
                                  : 0;
    chunks_.push_back(Chunk{data, chunkSize, 0});
    chunk = &chunks_.back();
    chunk->offset = start + size;
    used_ += size;
    return chunk->data + start;
}

void ArenaAllocator::reset()
{
    for (auto& chunk : chunks_) std::free(chunk.data);
    chunks_.clear();
    used_ = 0;
}

} // namespace nova
