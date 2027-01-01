#pragma once

#include <cstddef>
#include <vector>

namespace nova {

// ============================================================
//  nova::UnionFind — disjoint set (union by size + path compression)
//
//      nova::UnionFind uf(5);      // 5 elements: 0..4
//      uf.unite(0, 1);
//      uf.connected(0, 1);         // true
//      uf.count();                 // 4 components
//      uf.componentSize(0);        // 2
//
//  find()/unite() dono practically O(1) (inverse Ackermann).
// ============================================================
class UnionFind {
public:
    explicit UnionFind(std::size_t n = 0);

    // naya element jodo, uska index wapas
    std::size_t addElement();

    // root (path compression ke saath). Galat index -> std::out_of_range
    std::size_t find(std::size_t x);

    // mila do — true agar do alag components jude
    bool unite(std::size_t a, std::size_t b);

    bool connected(std::size_t a, std::size_t b);

    std::size_t size() const { return parent_.size(); }     // total elements
    std::size_t count() const { return components_; }       // components
    std::size_t componentSize(std::size_t x);

    // sab kuch reset (n elements, sab alag)
    void reset(std::size_t n);

private:
    std::vector<std::size_t> parent_;
    std::vector<std::size_t> weight_;
    std::size_t components_ = 0;
};

} // namespace nova
