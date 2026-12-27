# Memory

Header: `#include <nova/Memory.hpp>` (ya alag-alag: `nova/Memory/ArenaAllocator.hpp`, ...)

`ArenaAllocator`, `PoolAllocator`, `ObjectPool<T>`, `SmallVector<T, N>`, `RingBuffer<T>`.

## ArenaAllocator

Bump allocator — ek saath bahut chhote allocations, sab ek baar me free.

```cpp
#include <nova/Memory/ArenaAllocator.hpp>

nova::ArenaAllocator arena;          // 4 KiB chunks (chunk size do bhi sakte ho)
void* p = arena.allocate(100);       // aligned memory
char* s = arena.allocate(5, alignof(int));
int* n = arena.create<int>(42);      // construct karke deta hai

arena.used();      // kitne byte diye
arena.chunks();    // kitne chunks bane
arena.reset();     // sab kuch wapas free (O(1))
```

## PoolAllocator

Ek hi size ke blocks ka pool (free list).

```cpp
#include <nova/Memory/PoolAllocator.hpp>

nova::PoolAllocator pool(sizeof(Node), 64);   // block size, blocks per chunk
void* block = pool.allocate();
pool.deallocate(block);
pool.allocated();   // abhi kitne blocks diye hue hain
```

## ObjectPool<T>

`T` objects ka pool — construct / destroy ke saath.

```cpp
#include <nova/Memory/ObjectPool.hpp>

nova::ObjectPool<Bullet> pool;
Bullet* b = pool.create(/* ctor args */);   // constructor chalta hai
pool.destroy(b);                            // destructor chalta hai

Bullet* b2 = pool.acquire();                // same as create()
pool.release(b2);                           // sirf memory wapas (destructor nahi)

pool.liveCount();
pool.clear();
```

## SmallVector<T, N>

Chhote size ke liye storage andar hi (heap allocation nahi).

```cpp
#include <nova/Memory/SmallVector.hpp>

nova::SmallVector<int, 8> v;    // 8 tak ints bina heap
v.push_back(1);
v.push_back(2);
v.size();        // 2
v[0];            // 1
v.front(); v.back();
v.begin(); v.end();
v.pop_back(); v.clear(); v.empty();
v.onHeap();      // N se zyada hone par true
```

## RingBuffer<T>

Fixed-size circular buffer — bhar jaye to purana item khud nikal jata hai.

```cpp
#include <nova/Memory/RingBuffer.hpp>

nova::RingBuffer<int> ring(3);
ring.push(1); ring.push(2); ring.push(3);
ring.full();     // true
ring.front();    // 1
ring.back();     // 3
ring[1];         // 2 (front se index)
ring.push(4);    // 1 nikal gaya, ab {2,3,4}
ring.pop();      // 2
ring.toVector(); // {3,4}
ring.clear();
```
