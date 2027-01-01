#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Trie — prefix tree (dictionary / autocomplete)
//
//      nova::Trie t;
//      t.insert("namaste");
//      t.insert("namaskar");
//      t.contains("namaste");            // true
//      t.startsWith("nam");              // true
//      t.prefixSearch("nam");            // {"namaskar", "namaste"}
//      t.fuzzySearch("namast", 1);       // 1 edit door wale words
//
//  Sab traversal iterative hai (koi recursion nahi) — 5000 akshar ka
//  word bhi stack overflow nahi karega.
// ============================================================
class Trie {
public:
    Trie() = default;

    // ek word daalo (duplicate daalne se size nahi badhta)
    void insert(const std::string& word);

    // poora word hai?
    bool contains(const std::string& word) const;

    // koi bhi word is prefix se shuru hota hai?
    bool startsWith(const std::string& prefix) const;

    // prefix se shuru hone wale saare words (lexicographic order me)
    // limit = 0 -> sab
    std::vector<std::string> prefixSearch(const std::string& prefix, std::size_t limit = 0) const;

    // fuzzy traversal: query se maxDistance (Levenshtein) ke andar ke words.
    // branch pruning hoti hai, isliye bade trie me bhi theek chalta hai.
    std::vector<std::string> fuzzySearch(const std::string& query, std::size_t maxDistance,
                                         std::size_t limit = 0) const;

    // saare words (lexicographic)
    std::vector<std::string> words() const;

    // word hatao — true agar tha
    bool erase(const std::string& word);

    void clear();
    bool empty() const { return wordCount_ == 0; }

    // kitne words
    std::size_t size() const { return wordCount_; }
    // kitne nodes (root ke saath) — memory ka andaza
    std::size_t nodeCount() const { return nodes_.size(); }

private:
    // node ke children (chhota alphabet -> linear scan hi theek hai)
    struct Child {
        unsigned char ch;
        std::size_t index;
    };
    struct Node {
        std::vector<Child> children;
        bool terminal = false;
    };

    std::size_t findChild(std::size_t node, unsigned char ch) const;
    std::size_t ensureChild(std::size_t node, unsigned char ch);
    std::size_t walk(const std::string& text) const;   // chain follow, nahi mila -> npos

    std::vector<Node> nodes_ = std::vector<Node>(1);
    std::size_t wordCount_ = 0;
};

} // namespace nova
