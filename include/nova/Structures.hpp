#pragma once

// ============================================================
//  <nova/Structures.hpp> — poora Structures module ek include me
//
//      #include <nova/Structures.hpp>
//
//      nova::Trie trie;                      // prefix search / autocomplete
//      nova::LruCache<std::string, int> lru(64);
//      nova::BloomFilter bloom(1000, 0.01);
//      nova::Graph<std::string> g(false);    // BFS / DFS / shortest path
//      nova::UnionFind uf(10);
//      nova::PriorityQueue<int> pq;          // max-heap
//      nova::Deque<int> dq;
//      nova::MinMaxQueue<int> window;
// ============================================================

#include <nova/Structures/BloomFilter.hpp>
#include <nova/Structures/Deque.hpp>
#include <nova/Structures/Graph.hpp>
#include <nova/Structures/LruCache.hpp>
#include <nova/Structures/MinMaxQueue.hpp>
#include <nova/Structures/PriorityQueue.hpp>
#include <nova/Structures/Trie.hpp>
#include <nova/Structures/UnionFind.hpp>
