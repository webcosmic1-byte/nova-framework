// ============================================================
//  Section K chunk 2 — Structures kit ka self-check
//  (Trie, LruCache, BloomFilter, Graph, UnionFind, PriorityQueue,
//   Deque, MinMaxQueue)
//
//  cmake --build build --target StructuresKitTest && ./build/StructuresKitTest
// ============================================================

#include <nova/Structures.hpp>
#include <nova/Test.hpp>

#include <stdexcept>
#include <string>
#include <vector>

using nova::BloomFilter;
using nova::Deque;
using nova::Graph;
using nova::LruCache;
using nova::MinMaxQueue;
using nova::PriorityQueue;
using nova::Trie;
using nova::UnionFind;

NOVA_TEST_MAIN("nova::Structures kit")
{
    // ---------------- Trie ----------------
    {
        Trie t;
        NOVA_CHECK_TRUE(t.empty());
        NOVA_CHECK_EQ(t.size(), 0u);
        NOVA_CHECK_EQ(t.nodeCount(), 1u);
        NOVA_CHECK_FALSE(t.contains("namaste"));
        NOVA_CHECK_FALSE(t.startsWith("nam"));

        t.insert("namaste");
        t.insert("namaskar");
        t.insert("nam");
        t.insert("nara");
        t.insert("door");
        t.insert("namaste");        // duplicate — ginti nahi badhni chahiye

        NOVA_CHECK_FALSE(t.empty());
        NOVA_CHECK_EQ(t.size(), 5u);
        NOVA_CHECK_TRUE(t.contains("namaste"));
        NOVA_CHECK_TRUE(t.contains("nam"));
        NOVA_CHECK_FALSE(t.contains("nama"));        // prefix hai, word nahi
        NOVA_CHECK_TRUE(t.startsWith("nama"));
        NOVA_CHECK_FALSE(t.startsWith("xyz"));

        const std::vector<std::string> pref = t.prefixSearch("nam");
        NOVA_CHECK_EQ(pref.size(), 3u);
        NOVA_CHECK_STR_EQ(pref[0], "nam");
        NOVA_CHECK_STR_EQ(pref[1], "namaskar");
        NOVA_CHECK_STR_EQ(pref[2], "namaste");

        const std::vector<std::string> limited = t.prefixSearch("nam", 2);
        NOVA_CHECK_EQ(limited.size(), 2u);

        NOVA_CHECK_EQ(t.prefixSearch("zzz").size(), 0u);
        NOVA_CHECK_EQ(t.words().size(), 5u);

        // fuzzy: "namast" se 1 edit door sirf "namaste"
        const std::vector<std::string> f1 = t.fuzzySearch("namast", 1);
        NOVA_CHECK_EQ(f1.size(), 1u);
        NOVA_CHECK_STR_EQ(f1[0], "namaste");
        // 2 edit me "namaskar" (3 edits) nahi aana chahiye
        const std::vector<std::string> f2 = t.fuzzySearch("namast", 2);
        NOVA_CHECK_EQ(f2.size(), 1u);
        // 3 edit me "namaste" (1), aur distance-3 wale "nam", "namaskar", "nara"
        const std::vector<std::string> f3 = t.fuzzySearch("namast", 3);
        NOVA_CHECK_EQ(f3.size(), 4u);
        NOVA_CHECK_STR_EQ(f3[0], "namaste");     // kam distance pehle
        NOVA_CHECK_STR_EQ(f3[1], "nam");         // same distance -> naam se
        NOVA_CHECK_STR_EQ(f3[2], "namaskar");
        NOVA_CHECK_STR_EQ(f3[3], "nara");
        NOVA_CHECK_EQ(t.fuzzySearch("door", 0).size(), 1u);

        // erase
        NOVA_CHECK_TRUE(t.erase("nam"));
        NOVA_CHECK_FALSE(t.erase("nam"));
        NOVA_CHECK_EQ(t.size(), 4u);
        NOVA_CHECK_FALSE(t.contains("nam"));
        NOVA_CHECK_TRUE(t.startsWith("nam"));     // branch abhi zinda hai
        NOVA_CHECK_TRUE(t.erase("namaste"));
        NOVA_CHECK_EQ(t.size(), 3u);

        t.clear();
        NOVA_CHECK_TRUE(t.empty());
        NOVA_CHECK_EQ(t.size(), 0u);
        NOVA_CHECK_EQ(t.nodeCount(), 1u);
        NOVA_CHECK_FALSE(t.contains("door"));
    }

    // Trie: khaali word, 5000 akshar ka lamba word (koi recursion nahi)
    {
        Trie t;
        t.insert("");
        NOVA_CHECK_TRUE(t.contains(""));
        NOVA_CHECK_EQ(t.size(), 1u);

        const std::string longWord(5000, 'a');
        t.insert(longWord);
        NOVA_CHECK_TRUE(t.contains(longWord));
        NOVA_CHECK_EQ(t.size(), 2u);
        NOVA_CHECK_TRUE(t.startsWith(std::string(4999, 'a')));
        NOVA_CHECK_EQ(t.prefixSearch("aaa", 1).size(), 1u);
        // fuzzy traversal prune ho jata hai, lamba word bhaari nahi
        NOVA_CHECK_EQ(t.fuzzySearch("aa", 0).size(), 0u);
        NOVA_CHECK_EQ(t.fuzzySearch("aaa", 0).size(), 0u);
        NOVA_CHECK_TRUE(t.erase(longWord));
        NOVA_CHECK_EQ(t.size(), 1u);
    }

    // ---------------- LruCache ----------------
    {
        LruCache<int, std::string> cache(2);
        NOVA_CHECK_EQ(cache.capacity(), 2u);
        NOVA_CHECK_TRUE(cache.empty());

        cache.put(1, "a");
        cache.put(2, "b");
        NOVA_CHECK_EQ(cache.size(), 2u);
        // MRU pehle
        NOVA_CHECK_EQ(cache.keys()[0], 2);
        NOVA_CHECK_EQ(cache.keys()[1], 1);

        std::string out;
        NOVA_CHECK_TRUE(cache.get(1, out));
        NOVA_CHECK_STR_EQ(out, "a");
        NOVA_CHECK_EQ(cache.keys()[0], 1);        // 1 ab MRU
        NOVA_CHECK_EQ(cache.hits(), 1u);
        NOVA_CHECK_FALSE(cache.get(99, out));
        NOVA_CHECK_EQ(cache.misses(), 1u);

        // peek order nahi badalta
        NOVA_CHECK_TRUE(cache.peek(2) != nullptr);
        NOVA_CHECK_EQ(cache.keys()[0], 1);
        NOVA_CHECK_TRUE(cache.peek(99) == nullptr);

        cache.put(3, "c");                        // 2 evict
        NOVA_CHECK_FALSE(cache.contains(2));
        NOVA_CHECK_TRUE(cache.contains(1));
        NOVA_CHECK_TRUE(cache.contains(3));
        NOVA_CHECK_EQ(cache.evictions(), 1u);
        NOVA_CHECK_EQ(cache.size(), 2u);

        // existing key update — size same
        cache.put(1, "z");
        NOVA_CHECK_EQ(cache.size(), 2u);
        NOVA_CHECK_STR_EQ(*cache.peek(1), "z");

        NOVA_CHECK_TRUE(cache.erase(1));
        NOVA_CHECK_FALSE(cache.erase(1));
        NOVA_CHECK_EQ(cache.size(), 1u);

        cache.setCapacity(0);
        NOVA_CHECK_EQ(cache.size(), 0u);
        cache.put(5, "e");                        // capacity 0 -> kuch store nahi
        NOVA_CHECK_EQ(cache.size(), 0u);

        LruCache<int, int> zero(0);
        zero.put(1, 1);
        NOVA_CHECK_TRUE(zero.empty());

        cache.clear();
        NOVA_CHECK_TRUE(cache.empty());
    }

    // ---------------- BloomFilter ----------------
    {
        NOVA_CHECK_EQ(BloomFilter::fnv1a(""), 0xCBF29CE484222325ULL);

        BloomFilter bf(1000, 0.01);
        NOVA_CHECK_TRUE(bf.bitCount() > 1000u);
        NOVA_CHECK_TRUE(bf.hashCount() >= 1u);
        NOVA_CHECK_FALSE(bf.mayContain("namaste"));
        NOVA_CHECK_EQ(bf.inserted(), 0u);

        bf.add("namaste");
        NOVA_CHECK_TRUE(bf.mayContain("namaste"));
        NOVA_CHECK_EQ(bf.inserted(), 1u);
        NOVA_CHECK_TRUE(bf.setBits() > 0u);

        // 500 items — koi false negative nahi hona chahiye
        std::vector<std::string> items;
        for (int i = 0; i < 500; ++i) {
            items.push_back("item-" + std::to_string(i));
            bf.add(items.back());
        }
        bool noFalseNegative = true;
        for (const std::string& key : items) {
            if (!bf.mayContain(key)) noFalseNegative = false;
        }
        NOVA_CHECK_TRUE(noFalseNegative);
        NOVA_CHECK_EQ(bf.inserted(), 501u);

        // false positive rate ~1% ke aas-paas (deterministic hash)
        int falsePositives = 0;
        for (int i = 0; i < 500; ++i) {
            if (bf.mayContain("absent-" + std::to_string(i))) ++falsePositives;
        }
        NOVA_CHECK_TRUE(falsePositives <= 30);
        NOVA_CHECK_TRUE(bf.estimatedFalsePositiveRate() > 0.0);
        NOVA_CHECK_TRUE(bf.estimatedFalsePositiveRate() < 0.2);

        bf.clear();
        NOVA_CHECK_FALSE(bf.mayContain("namaste"));
        NOVA_CHECK_EQ(bf.inserted(), 0u);
        NOVA_CHECK_EQ(bf.setBits(), 0u);

        const BloomFilter small = BloomFilter::withSize(64, 3);
        NOVA_CHECK_EQ(small.bitCount(), 64u);
        NOVA_CHECK_EQ(small.hashCount(), 3u);
        NOVA_CHECK_EQ(small.byteSize(), 8u);

        BloomFilter tiny(0, 0.0);       // galat input bhi safe
        tiny.add("x");
        NOVA_CHECK_TRUE(tiny.mayContain("x"));
    }

    // ---------------- Graph (undirected) ----------------
    {
        Graph<std::string> g(false);
        g.addEdge("delhi", "agra");
        g.addEdge("agra", "jaipur");
        g.addEdge("mumbai", "pune");

        NOVA_CHECK_EQ(g.nodeCount(), 5u);
        NOVA_CHECK_EQ(g.edgeCount(), 6u);         // undirected -> dono taraf
        NOVA_CHECK_TRUE(g.hasNode("delhi"));
        NOVA_CHECK_FALSE(g.hasNode("chennai"));
        NOVA_CHECK_TRUE(g.hasEdge("agra", "delhi"));
        NOVA_CHECK_FALSE(g.hasEdge("delhi", "jaipur"));
        NOVA_CHECK_EQ(g.neighbors("delhi").size(), 1u);
        NOVA_CHECK_STR_EQ(g.neighbors("delhi")[0], "agra");

        const std::vector<std::string> order = g.bfs("delhi");
        NOVA_CHECK_EQ(order.size(), 3u);
        NOVA_CHECK_STR_EQ(order[0], "delhi");
        NOVA_CHECK_STR_EQ(order[1], "agra");
        NOVA_CHECK_STR_EQ(order[2], "jaipur");

        const std::vector<std::string> dorder = g.dfs("delhi");
        NOVA_CHECK_EQ(dorder.size(), 3u);
        NOVA_CHECK_STR_EQ(dorder[0], "delhi");
        NOVA_CHECK_STR_EQ(dorder[1], "agra");
        NOVA_CHECK_STR_EQ(dorder[2], "jaipur");

        const std::vector<std::string> path = g.shortestPath("delhi", "jaipur");
        NOVA_CHECK_EQ(path.size(), 3u);
        NOVA_CHECK_STR_EQ(path[0], "delhi");
        NOVA_CHECK_STR_EQ(path[2], "jaipur");
        NOVA_CHECK_EQ(g.shortestPath("delhi", "mumbai").size(), 0u);
        NOVA_CHECK_EQ(g.shortestPath("delhi", "nowhere").size(), 0u);
        NOVA_CHECK_EQ(g.shortestPath("nowhere", "delhi").size(), 0u);
        NOVA_CHECK_EQ(g.bfs("nowhere").size(), 0u);
        NOVA_CHECK_EQ(g.dfs("nowhere").size(), 0u);
        NOVA_CHECK_EQ(g.neighbors("nowhere").size(), 0u);

        const std::vector<std::vector<std::string>> comps = g.connectedComponents();
        NOVA_CHECK_EQ(comps.size(), 2u);
        NOVA_CHECK_EQ(comps[0].size(), 3u);
        NOVA_CHECK_EQ(comps[1].size(), 2u);

        NOVA_CHECK_FALSE(g.hasCycle());
        g.addEdge("delhi", "jaipur");
        NOVA_CHECK_TRUE(g.hasCycle());

        // undirected par topological sort ka koi matlab nahi
        NOVA_CHECK_THROWS(g.topologicalSort());
    }

    // ---------------- Graph (directed) ----------------
    {
        Graph<std::string> g(true);
        g.addEdge("a", "b");
        g.addEdge("b", "c");
        g.addEdge("a", "c");
        NOVA_CHECK_TRUE(g.directed());
        NOVA_CHECK_EQ(g.edgeCount(), 3u);
        NOVA_CHECK_FALSE(g.hasEdge("c", "a"));
        NOVA_CHECK_FALSE(g.hasCycle());

        const std::vector<std::string> topo = g.topologicalSort();
        NOVA_CHECK_EQ(topo.size(), 3u);
        NOVA_CHECK_STR_EQ(topo[0], "a");
        NOVA_CHECK_STR_EQ(topo[1], "b");
        NOVA_CHECK_STR_EQ(topo[2], "c");

        NOVA_CHECK_EQ(g.shortestPath("a", "c").size(), 2u);
        NOVA_CHECK_EQ(g.connectedComponents().size(), 1u);

        g.addEdge("c", "a");
        NOVA_CHECK_TRUE(g.hasCycle());
        NOVA_CHECK_THROWS(g.topologicalSort());
    }

    // Graph<int> — khaali graph, akele node
    {
        Graph<int> g(false);
        NOVA_CHECK_EQ(g.nodeCount(), 0u);
        NOVA_CHECK_EQ(g.connectedComponents().size(), 0u);
        NOVA_CHECK_EQ(g.bfs(1).size(), 0u);
        g.addNode(7);
        NOVA_CHECK_EQ(g.nodeCount(), 1u);
        NOVA_CHECK_EQ(g.shortestPath(7, 7).size(), 1u);
        NOVA_CHECK_EQ(g.connectedComponents().size(), 1u);
    }

    // ---------------- UnionFind ----------------
    {
        UnionFind uf(5);
        NOVA_CHECK_EQ(uf.size(), 5u);
        NOVA_CHECK_EQ(uf.count(), 5u);
        NOVA_CHECK_TRUE(uf.unite(0, 1));
        NOVA_CHECK_FALSE(uf.unite(1, 0));
        NOVA_CHECK_TRUE(uf.connected(0, 1));
        NOVA_CHECK_FALSE(uf.connected(0, 2));
        NOVA_CHECK_EQ(uf.count(), 4u);
        NOVA_CHECK_EQ(uf.componentSize(0), 2u);
        NOVA_CHECK_EQ(uf.componentSize(2), 1u);

        NOVA_CHECK_TRUE(uf.unite(2, 3));
        NOVA_CHECK_TRUE(uf.unite(1, 3));          // do groups jude
        NOVA_CHECK_EQ(uf.count(), 2u);
        NOVA_CHECK_EQ(uf.componentSize(2), 4u);
        NOVA_CHECK_EQ(uf.find(0), uf.find(3));

        const std::size_t extra = uf.addElement();
        NOVA_CHECK_EQ(extra, 5u);
        NOVA_CHECK_EQ(uf.size(), 6u);
        NOVA_CHECK_EQ(uf.count(), 3u);

        NOVA_CHECK_THROWS(uf.find(99));
        NOVA_CHECK_THROWS(uf.unite(0, 99));

        uf.reset(3);
        NOVA_CHECK_EQ(uf.size(), 3u);
        NOVA_CHECK_EQ(uf.count(), 3u);
        NOVA_CHECK_FALSE(uf.connected(0, 1));

        UnionFind empty;
        NOVA_CHECK_EQ(empty.size(), 0u);
        NOVA_CHECK_EQ(empty.count(), 0u);
    }

    // ---------------- PriorityQueue ----------------
    {
        PriorityQueue<int> maxQ;
        NOVA_CHECK_TRUE(maxQ.empty());
        NOVA_CHECK_THROWS(maxQ.pop());
        NOVA_CHECK_THROWS(maxQ.top());

        maxQ.push(3);
        maxQ.push(1);
        maxQ.push(9);
        maxQ.push(5);
        NOVA_CHECK_EQ(maxQ.size(), 4u);
        NOVA_CHECK_EQ(maxQ.top(), 9);
        NOVA_CHECK_EQ(maxQ.pop(), 9);
        NOVA_CHECK_EQ(maxQ.pop(), 5);
        NOVA_CHECK_EQ(maxQ.pop(), 3);
        NOVA_CHECK_EQ(maxQ.pop(), 1);
        NOVA_CHECK_TRUE(maxQ.empty());

        PriorityQueue<int, std::greater<int>> minQ;
        minQ.push(3);
        minQ.push(1);
        minQ.push(9);
        NOVA_CHECK_EQ(minQ.top(), 1);
        NOVA_CHECK_EQ(minQ.pop(), 1);
        NOVA_CHECK_EQ(minQ.pop(), 3);
        NOVA_CHECK_EQ(minQ.pop(), 9);

        PriorityQueue<int, std::greater<int>> helper = nova::minQueue<int>();
        helper.push(4);
        helper.push(2);
        NOVA_CHECK_EQ(helper.top(), 2);

        PriorityQueue<std::string> names;
        names.push("namaste");
        names.push("zebra");
        names.push("apple");
        NOVA_CHECK_STR_EQ(names.top(), "zebra");
        NOVA_CHECK_EQ(names.size(), 3u);
        names.clear();
        NOVA_CHECK_TRUE(names.empty());
    }

    // ---------------- Deque ----------------
    {
        Deque<int> d;
        NOVA_CHECK_TRUE(d.empty());
        NOVA_CHECK_THROWS(d.pop_front());
        NOVA_CHECK_THROWS(d.pop_back());
        NOVA_CHECK_THROWS(d.front());
        NOVA_CHECK_THROWS(d.at(0));

        d.push_back(2);
        d.push_front(1);
        NOVA_CHECK_EQ(d.size(), 2u);
        NOVA_CHECK_EQ(d.front(), 1);
        NOVA_CHECK_EQ(d.back(), 2);
        NOVA_CHECK_EQ(d.at(0), 1);
        NOVA_CHECK_EQ(d.at(1), 2);
        NOVA_CHECK_THROWS(d.at(5));

        d.push_back(3);
        NOVA_CHECK_EQ(d.back(), 3);
        d.pop_front();
        NOVA_CHECK_EQ(d.front(), 2);
        d.pop_back();
        NOVA_CHECK_EQ(d.back(), 2);
        d.pop_back();
        NOVA_CHECK_TRUE(d.empty());

        // ring buffer ka growth
        Deque<int> big(4);
        for (int i = 0; i < 100; ++i) big.push_back(i);
        NOVA_CHECK_EQ(big.size(), 100u);
        NOVA_CHECK_EQ(big.front(), 0);
        NOVA_CHECK_EQ(big.back(), 99);
        NOVA_CHECK_EQ(big.at(50), 50);
        for (int i = 0; i < 50; ++i) big.pop_front();
        NOVA_CHECK_EQ(big.front(), 50);
        big.clear();
        NOVA_CHECK_TRUE(big.empty());
    }

    // ---------------- MinMaxQueue ----------------
    {
        MinMaxQueue<int> w;
        NOVA_CHECK_TRUE(w.empty());
        NOVA_CHECK_THROWS(w.min());
        NOVA_CHECK_THROWS(w.max());
        NOVA_CHECK_THROWS(w.pop());

        w.push(4);
        NOVA_CHECK_EQ(w.min(), 4);
        NOVA_CHECK_EQ(w.max(), 4);
        w.push(2);
        NOVA_CHECK_EQ(w.size(), 2u);
        NOVA_CHECK_EQ(w.min(), 2);
        NOVA_CHECK_EQ(w.max(), 4);

        w.push(7);              // window {4,2,7} -> pop karke 2 rakhna hai
        NOVA_CHECK_EQ(w.max(), 7);
        w.pop();
        NOVA_CHECK_EQ(w.size(), 2u);
        NOVA_CHECK_EQ(w.min(), 2);
        NOVA_CHECK_EQ(w.max(), 7);
        w.pop();
        NOVA_CHECK_EQ(w.min(), 7);
        NOVA_CHECK_EQ(w.max(), 7);
        w.pop();
        NOVA_CHECK_TRUE(w.empty());

        // duplicate values bhi theek
        MinMaxQueue<int> dup;
        dup.push(5);
        dup.push(5);
        dup.push(5);
        NOVA_CHECK_EQ(dup.min(), 5);
        NOVA_CHECK_EQ(dup.max(), 5);
        dup.pop();
        NOVA_CHECK_EQ(dup.size(), 2u);
        NOVA_CHECK_EQ(dup.min(), 5);
        dup.clear();
        NOVA_CHECK_TRUE(dup.empty());
    }
}
NOVA_TEST_END();
