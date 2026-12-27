#pragma once

// ============================================================
//  <nova/Memory.hpp> — ek hi include me poora Memory module
//
//      #include <nova/Memory.hpp>
//      nova::ArenaAllocator arena;
//      nova::PoolAllocator pool(sizeof(Node));
//      nova::ObjectPool<Bullet> bullets;
//      nova::SmallVector<int, 8> small;
//      nova::RingBuffer<int> ring(4);
// ============================================================

#include <nova/Memory/ArenaAllocator.hpp>
#include <nova/Memory/ObjectPool.hpp>
#include <nova/Memory/PoolAllocator.hpp>
#include <nova/Memory/RingBuffer.hpp>
#include <nova/Memory/SmallVector.hpp>
