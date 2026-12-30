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
        // Alignment ABSOLUTE address par lagni chahiye: chunk->data kisi
        // alignment par aligned ho sakta hai, par usi chunk se maangi gayi
        // agli allocation ko zyada alignment chahiye ho to offset ko data ke
        // address se adjust karna padega (warna data + k*alignment mis-aligned).
        const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(chunk->data) + chunk->offset;
        const std::size_t pad = (alignment - (address % alignment)) % alignment;
        const std::size_t start = chunk->offset + pad;
        if (start <= chunk->size && size <= chunk->size - start) {
            chunk->offset = start + size;
            used_ += size;
            return chunk->data + start;
        }
    }

    // naya chunk
    const std::size_t need = size + alignment;
    const std::size_t chunkSize = (need > chunkSize_) ? need : chunkSize_;
    // alignment padding ke liye extra jagah
    auto* raw = static_cast<std::uint8_t*>(std::malloc(chunkSize + alignment));
    if (raw == nullptr) throw std::bad_alloc();

    // Base pointer ko hi alignment tak round karo. Pehle sirf pehli allocation
    // ke liye `start` jodta tha, isliye usi chunk se agli over-aligned
    // allocation (data + k*alignment) mis-aligned milti thi.
    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(raw);
    const std::size_t pad = (alignment - (address % alignment)) % alignment;
    std::uint8_t* data = raw + pad;

    chunks_.push_back(Chunk{data, chunkSize, 0, raw});
    chunk = &chunks_.back();
    chunk->offset = size;          // data pehle se aligned hai -> offset 0 se shuru
    used_ += size;
    return chunk->data;
}

void ArenaAllocator::reset()
{
    for (auto& chunk : chunks_) std::free(chunk.raw != nullptr ? chunk.raw : chunk.data);
    chunks_.clear();
    used_ = 0;
}

} // namespace nova
