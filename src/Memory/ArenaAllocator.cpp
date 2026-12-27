// ============================================================
//  nova::ArenaAllocator — implementation
// ============================================================

#include <nova/Memory/ArenaAllocator.hpp>

#include <cstdlib>
#include <new>

namespace nova {

ArenaAllocator::ArenaAllocator(std::size_t chunkSize) : chunkSize_(chunkSize == 0 ? 4096 : chunkSize) {}

ArenaAllocator::~ArenaAllocator() { reset(); }

std::size_t ArenaAllocator::alignUp(std::size_t value, std::size_t alignment)
{
    if (alignment == 0) alignment = 1;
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

    Chunk* chunk = current();
    if (chunk != nullptr) {
        const std::size_t start = alignUp(chunk->offset, alignment);
        if (start + size <= chunk->size) {
            chunk->offset = start + size;
            used_ += size;
            return chunk->data + start;
        }
    }

    // naya chunk
    const std::size_t chunkSize = (size + alignment > chunkSize_) ? (size + alignment) : chunkSize_;
    auto* data = static_cast<std::uint8_t*>(std::malloc(chunkSize));
    if (data == nullptr) throw std::bad_alloc();

    chunks_.push_back(Chunk{data, chunkSize, 0});
    chunk = &chunks_.back();
    const std::size_t start = alignUp(0, alignment);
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
