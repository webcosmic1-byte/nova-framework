// ============================================================
//  Text kit — chhota example (Structures + Fuzzy + Unicode + Translit)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_text_kit
//
//  Saare Indic literals \x escapes me hain (MSVC ka source charset issue
//  nahi aata).
// ============================================================

#include <nova/Fuzzy.hpp>
#include <nova/Structures.hpp>
#include <nova/Translit.hpp>
#include <nova/Unicode.hpp>

#include <iostream>
#include <string>
#include <vector>

int main()
{
    // ---- Structures: Trie se autocomplete ----
    nova::Trie trie;
    for (const char* w : {"namaste", "namaskar", "nara", "door"}) trie.insert(w);
    std::cout << "Trie size          : " << trie.size() << "\n";
    std::cout << "prefix 'nam'       :";
    for (const std::string& w : trie.prefixSearch("nam")) std::cout << " " << w;
    std::cout << "\n";
    std::cout << "fuzzy 'namast' (1) :";
    for (const std::string& w : trie.fuzzySearch("namast", 1)) std::cout << " " << w;
    std::cout << "\n";

    // ---- Structures: LRU cache ----
    nova::LruCache<std::string, int> lru(2);
    lru.put("a", 1);
    lru.put("b", 2);
    lru.put("c", 3);                       // "a" evict
    std::cout << "LRU evictions      : " << lru.evictions()
              << ", has(a)=" << (lru.contains("a") ? "yes" : "no") << "\n";

    // ---- Structures: Bloom filter ----
    nova::BloomFilter bloom(1000, 0.01);
    bloom.add("namaste");
    std::cout << "Bloom mayContain   : namaste=" << (bloom.mayContain("namaste") ? "yes" : "no")
              << ", dhanyavad=" << (bloom.mayContain("dhanyavad") ? "yes" : "no")
              << ", bits=" << bloom.bitCount() << "\n";

    // ---- Structures: Graph se raasta ----
    nova::Graph<std::string> g(false);
    g.addEdge("delhi", "agra");
    g.addEdge("agra", "jaipur");
    std::cout << "Graph path         :";
    for (const std::string& city : g.shortestPath("delhi", "jaipur")) std::cout << " " << city;
    std::cout << "\n";

    // ---- Structures: UnionFind + PriorityQueue + Deque + MinMaxQueue ----
    nova::UnionFind uf(5);
    uf.unite(0, 1);
    uf.unite(2, 3);
    std::cout << "UnionFind groups   : " << uf.count() << "\n";

    nova::PriorityQueue<int> pq;
    for (int v : {3, 9, 1, 7}) pq.push(v);
    std::cout << "PQ top / pop       : " << pq.top() << " / " << pq.pop() << "\n";

    nova::Deque<int> dq;
    dq.push_back(2);
    dq.push_front(1);
    std::cout << "Deque front/back   : " << dq.front() << " / " << dq.back() << "\n";

    nova::MinMaxQueue<int> window;
    window.push(4);
    window.push(2);
    window.push(7);
    std::cout << "Window min/max     : " << window.min() << " / " << window.max() << "\n";

    // ---- Fuzzy string matching ----
    std::cout << "levenshtein        : " << nova::Fuzzy::levenshtein("kitten", "sitting") << "\n";
    std::cout << "jaro-winkler       : " << nova::Fuzzy::jaroWinkler("martha", "marhta") << "\n";
    std::cout << "similarity         : " << nova::Fuzzy::similarity("Namaste", "  namast ") << "\n";
    const std::vector<std::string> dict = {"namaste", "namaskar", "dhanyavad", "alvida"};
    std::cout << "bestMatches        :";
    for (const nova::Fuzzy::Match& m : nova::Fuzzy::bestMatches("namast", dict, 2, 0.5)) {
        std::cout << " " << m.value << "(" << m.score << ")";
    }
    std::cout << "\n";

    // ---- Unicode ----
    const std::string namaste = "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87";  // नमस्ते
    std::cout << "UTF-8 bytes        : " << namaste.size() << "\n";
    std::cout << "codepoints         : " << nova::Unicode::length(namaste) << "\n";
    std::cout << "graphemes          : " << nova::Unicode::graphemeLength(namaste) << "\n";
    std::cout << "valid utf8         : " << (nova::Unicode::isValidUtf8(namaste) ? "yes" : "no") << "\n";
    std::cout << "display width      : " << nova::Unicode::width(namaste) << "\n";
    std::cout << "stripDiacritics    : " << nova::Unicode::stripDiacritics("caf\xC3\xA9") << "\n";
    std::cout << "replaceInvalid     : " << nova::Unicode::replaceInvalid("a\xFF" "b") << "\n";

    // ---- Transliteration ----
    std::cout << "devanagari         : " << nova::Translit::transliterate(namaste) << "\n";
    std::cout << "tamil              : "
              << nova::Translit::transliterate("\xE0\xAE\xA4\xE0\xAE\xAE\xE0\xAE\xBF\xE0\xAE\xB4\xE0\xAF\x8D") << "\n";
    std::cout << "bengali            : "
              << nova::Translit::transliterate("\xE0\xA6\xA8\xE0\xA6\xAE\xE0\xA6\xB8\xE0\xA7\x8D\xE0\xA6\x95\xE0\xA6\xBE\xE0\xA6\xB0") << "\n";
    std::cout << "to devanagari      : "
              << nova::Translit::transliterateToDevanagari("bhaarat") << "\n";
    std::cout << "slugify            : "
              << nova::Translit::slugify("\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87 "
                                         "\xE0\xA4\xAD\xE0\xA4\xBE\xE0\xA4\xB0\xE0\xA4\xA4") << "\n";
    return 0;
}
