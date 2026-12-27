// ============================================================
//  nova::Memory self-check (Arena, Pool, ObjectPool, SmallVector, RingBuffer)
// ============================================================

#include <nova/Memory.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Memory")

    // ---- ArenaAllocator ----
    {
        ArenaAllocator arena(1024);
        void* a = arena.allocate(16);
        void* b = arena.allocate(32);
        NOVA_CHECK(a != nullptr);
        NOVA_CHECK(b != nullptr);
        NOVA_CHECK(a != b);
        NOVA_CHECK_GE(arena.used(), 48u);
        NOVA_CHECK_EQ(arena.chunks(), 1u);

        // bade allocation -> naya chunk
        void* big = arena.allocate(4096);
        NOVA_CHECK(big != nullptr);
        NOVA_CHECK_EQ(arena.chunks(), 2u);

        // create()
        int* value = arena.create<int>(42);
        NOVA_CHECK_EQ(*value, 42);

        arena.reset();
        NOVA_CHECK_EQ(arena.used(), 0u);
        NOVA_CHECK_EQ(arena.chunks(), 0u);
    }

    // ---- PoolAllocator ----
    {
        PoolAllocator pool(32, 4);
        void* a = pool.allocate();
        void* b = pool.allocate();
        NOVA_CHECK(a != nullptr);
        NOVA_CHECK(a != b);
        NOVA_CHECK_EQ(pool.allocated(), 2u);
        pool.deallocate(a);
        NOVA_CHECK_EQ(pool.allocated(), 1u);
        void* c = pool.allocate();
        NOVA_CHECK(c != nullptr);

        // chunk khatam -> naya chunk
        for (int i = 0; i < 10; ++i) pool.allocate();
        NOVA_CHECK_GE(pool.chunks(), 2u);
        pool.deallocate(nullptr);   // safe
    }

    // ---- ObjectPool ----
    {
        ObjectPool<std::string> pool;
        std::string* a = pool.create("hello");
        std::string* b = pool.create("world");
        NOVA_CHECK_STR_EQ(*a, "hello");
        NOVA_CHECK_STR_EQ(*b, "world");
        NOVA_CHECK_EQ(pool.liveCount(), 2u);

        pool.destroy(a);
        NOVA_CHECK_EQ(pool.liveCount(), 1u);

        std::string* c = pool.create("again");
        NOVA_CHECK_STR_EQ(*c, "again");
        NOVA_CHECK_EQ(pool.liveCount(), 2u);

        pool.clear();
        NOVA_CHECK_EQ(pool.liveCount(), 0u);
    }

    // ---- SmallVector ----
    {
        SmallVector<int, 4> v;
        NOVA_CHECK(v.empty());
        v.push_back(1);
        v.push_back(2);
        NOVA_CHECK_EQ(v.size(), 2u);
        NOVA_CHECK_EQ(v[0], 1);
        NOVA_CHECK_FALSE(v.onHeap());
        NOVA_CHECK_EQ(v.capacity(), 4u);

        for (int i = 3; i <= 8; ++i) v.push_back(i);
        NOVA_CHECK_EQ(v.size(), 8u);
        NOVA_CHECK_TRUE(v.onHeap());
        NOVA_CHECK_EQ(v[7], 8);
        NOVA_CHECK_EQ(v.front(), 1);
        NOVA_CHECK_EQ(v.back(), 8);

        v.pop_back();
        NOVA_CHECK_EQ(v.size(), 7u);
        v.clear();
        NOVA_CHECK(v.empty());

        SmallVector<std::string, 2> names;
        names.push_back("a");
        names.push_back("b");
        names.push_back("c");
        NOVA_CHECK_STR_EQ(names[2], "c");
    }

    // ---- RingBuffer ----
    {
        RingBuffer<int> ring(3);
        NOVA_CHECK(ring.empty());
        ring.push(1);
        ring.push(2);
        ring.push(3);
        NOVA_CHECK(ring.full());
        NOVA_CHECK_EQ(ring.front(), 1);
        NOVA_CHECK_EQ(ring.back(), 3);
        NOVA_CHECK_EQ(ring[1], 2);

        ring.push(4);               // purana 1 hat gaya
        NOVA_CHECK_EQ(ring.size(), 3u);
        NOVA_CHECK_EQ(ring.front(), 2);
        NOVA_CHECK_EQ(ring.back(), 4);

        NOVA_CHECK_EQ(ring.pop(), 2);
        NOVA_CHECK_EQ(ring.size(), 2u);

        const auto all = ring.toVector();
        NOVA_CHECK_EQ(all.size(), 2u);
        NOVA_CHECK_EQ(all[0], 3);

        ring.clear();
        NOVA_CHECK(ring.empty());
        NOVA_CHECK_THROWS(ring.pop());
    }

NOVA_TEST_END()
