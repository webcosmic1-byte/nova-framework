// ============================================================
//  nova::Memory — chhota example
//  (ArenaAllocator, PoolAllocator, ObjectPool, SmallVector, RingBuffer)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_memory_example
// ============================================================

#include <nova/Memory.hpp>

#include <iostream>
#include <string>

int main()
{
    // ---- ArenaAllocator ----
    nova::ArenaAllocator arena(1024);
    void* p = arena.allocate(16);
    int* n = arena.create<int>(42);
    std::cout << "Arena used    : " << arena.used() << " bytes, chunks=" << arena.chunks()
              << ", int=" << *n << "\n";
    arena.reset();

    // ---- PoolAllocator ----
    nova::PoolAllocator pool(32, 8);
    void* a = pool.allocate();
    void* b = pool.allocate();
    pool.deallocate(a);
    std::cout << "Pool          : allocated=" << pool.allocated() << " (b=" << (b != nullptr) << ")\n";

    // ---- ObjectPool ----
    nova::ObjectPool<std::string> objects;
    std::string* s = objects.create("Nova");
    std::cout << "ObjectPool    : " << *s << " live=" << objects.liveCount() << "\n";
    objects.destroy(s);

    // ---- SmallVector ----
    nova::SmallVector<int, 4> small;
    small.push_back(1);
    small.push_back(2);
    std::cout << "SmallVector   : size=" << small.size() << " onHeap=" << (small.onHeap() ? "true" : "false") << "\n";

    // ---- RingBuffer ----
    nova::RingBuffer<int> ring(3);
    for (int i = 1; i <= 4; ++i) ring.push(i);
    std::cout << "RingBuffer    : front=" << ring.front() << " back=" << ring.back() << " size=" << ring.size() << "\n";

    return 0;
}
