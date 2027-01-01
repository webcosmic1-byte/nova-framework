# Structures: Trie, LRU, Bloom, Graph, UnionFind, PriorityQueue

Header: `#include <nova/Structures.hpp>` (ya alag-alag
`<nova/Structures/Trie.hpp>` etc.)

Sab kuch **header-only templates** ya chhoti classes hain — koi third-party
library nahi, sab algorithm khud likhe hain.

```cpp
#include <nova/Structures.hpp>

nova::Trie trie;
trie.insert("namaste");
trie.insert("namaskar");
trie.prefixSearch("nam");        // {"namaskar", "namaste"}
trie.fuzzySearch("namast", 1);   // {"namaste"}
```

## nova::Trie — prefix tree

| Method | Kya karta hai |
|---|---|
| `insert(word)` | word daalo (duplicate se size nahi badhta) |
| `contains(word)` | poora word hai? |
| `startsWith(prefix)` | koi word is prefix se shuru hota hai? |
| `prefixSearch(prefix, limit = 0)` | prefix wale saare words (sorted; `limit` 0 = sab) |
| `fuzzySearch(query, maxDistance, limit = 0)` | query se `maxDistance` (Levenshtein) ke andar ke words, kam distance pehle |
| `words()` | saare words, sorted |
| `erase(word)` | word hatao (dead branch prune hota hai) |
| `size()` / `empty()` / `nodeCount()` / `clear()` | ginti aur memory ka andaza |

- Traversal **iterative** hai (koi recursion nahi), isliye 5000 akshar ka word
  bhi stack overflow nahi karta.
- `fuzzySearch` me branch pruning hoti hai: agar row ka minimum hi
  `maxDistance` se bada hai to wo branch chhod di jaati hai.
- `erase()` ke baad node ka pool chhota nahi hota (index reuse nahi hota) —
  `nodeCount()` wahi rehta hai.

## nova::LruCache<K, V>

| Method | Kya karta hai |
|---|---|
| `LruCache(capacity = 64)` | fixed capacity |
| `get(key, out)` / `get(key)` | hit par value (node MRU ban jata hai); miss par `false` / `nullptr` |
| `peek(key)` | value dekho, order/stats nahi badalte |
| `put(key, value)` | daalo ya update karo; jagah nahi to sabse purana evict |
| `erase(key)`, `contains(key)`, `clear()` | usual |
| `size()`, `capacity()`, `evictions()`, `hits()`, `misses()` | stats |
| `setCapacity(n)` | chhota karo to turant evict |
| `keys()` | MRU se LRU ke order me |

- Andar `std::list` + `std::unordered_map` → `get`/`put`/`erase` sab **O(1)**.
- `capacity == 0` par `put()` kuch store nahi karta (eviction bhi count nahi).
- `K` me `std::hash` aur `operator==` chahiye.

## nova::BloomFilter

| Method | Kya karta hai |
|---|---|
| `BloomFilter(expectedItems = 1024, falsePositiveRate = 0.01)` | m (bits) aur k (hashes) khud nikalta hai |
| `withSize(bitCount, hashCount)` | seedha size/hash count |
| `add(key)`, `mayContain(key)` | add / "shayad hai" |
| `bitCount()`, `hashCount()`, `byteSize()`, `setBits()`, `inserted()` | stats |
| `estimatedFalsePositiveRate()` | `(1 - e^(-k*n/m))^k` |
| `clear()` | sab bits 0 |
| `fnv1a(text)` (static) | 64-bit FNV-1a hash |

- **False-negative kabhi nahi**; false-positive ho sakta hai.
- Do hash (FNV-1a + splitmix64) se `k` positions: `h1 + i*h2`.
- `expectedItems = 0` ya galat rate dene par bhi safe defaults lag jaate hain.

## nova::Graph<T>

| Method | Kya karta hai |
|---|---|
| `Graph(directed = false)` | directed ya undirected |
| `addNode(v)`, `addEdge(from, to)` | edge se nodes khud add ho jate hain |
| `hasNode(v)`, `hasEdge(a, b)` | check |
| `nodeCount()`, `edgeCount()`, `nodes()`, `neighbors(v)` | info (undirected me edge dono taraf ginti hai) |
| `bfs(start)`, `dfs(start)` | traversal order me nodes |
| `shortestPath(start, goal)` | BFS wala chhota raasta; na mile to khaali vector |
| `hasCycle()` | directed: Kahn's; undirected: DFS parent check |
| `topologicalSort()` | Kahn's order; cycle ho to `std::runtime_error`; undirected par bhi throw |
| `connectedComponents()` | weakly connected components |

- Nodes **insertion order** me rehte hain, isliye output har platform par same.
- `T` me `std::hash` aur `operator==` chahiye (`std::string`, `int` ready-made
  instantiate hote hain).

## nova::UnionFind

| Method | Kya karta hai |
|---|---|
| `UnionFind(n = 0)` | n elements: 0..n-1 |
| `addElement()` | naya element, uska index |
| `find(x)` | root (path compression); galat index → `std::out_of_range` |
| `unite(a, b)` | juda to `true` |
| `connected(a, b)` | same component? |
| `size()`, `count()`, `componentSize(x)` | elements / components / ek component ka size |
| `reset(n)` | sab alag, n elements |

Union by size + path compression → practically O(1).

## nova::PriorityQueue<T, Compare>

| Method | Kya karta hai |
|---|---|
| `push(v)`, `pop()`, `top()` | `pop()` top hata ke deta hai |
| `empty()`, `size()`, `clear()` | usual |
| `minQueue<T>()`, `maxQueue<T>()` (free functions) | ready-made helpers |

- Default `Compare = std::less<T>` → **max-heap** (sabse bada top).
- `PriorityQueue<int, std::greater<int>>` → **min-heap**.
- Khaali par `top()`/`pop()` `std::out_of_range` throw karte hain.
- push/pop O(log n), top O(1).

## nova::Deque<T> aur nova::MinMaxQueue<T>

`Deque<T>`: circular buffer — `push_front`, `push_back`, `pop_front`,
`pop_back`, `front`, `back`, `at(i)`, `size`, `capacity`, `clear`.
Khaali par `front/back/pop_*/at` throw karte hain.

`MinMaxQueue<T>`: sliding window ka min aur max dono O(1) me (do monotonic
deque) — `push`, `pop` (sabse purana), `min`, `max`, `size`, `empty`, `clear`.

```cpp
nova::MinMaxQueue<int> w;
for (int x : {4, 2, 7}) {
    w.push(x);
    if (w.size() > 2) w.pop();     // window 2
    w.min(); w.max();
}
```

## Limitations

- `Graph` unweighted hai (Dijkstra nahi). Weighted chahiye to `nova::Game::NavGrid`
  ya khud likho.
- `Trie` ka alphabet byte-level hai (UTF-8 bytes), akshar-level nahi.
- Templates ka `.cpp` sirf common types (`int`, `std::string`) ke liye explicit
  instantiation rakhta hai; dusre types header se hi instantiate ho jaate hain.

Example: `examples/text_kit.cpp`. Test: `tests/Structures/StructuresKitTest.cpp`.
