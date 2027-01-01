#include <nova/Structures/UnionFind.hpp>

#include <stdexcept>

namespace nova {

UnionFind::UnionFind(std::size_t n)
{
    reset(n);
}

void UnionFind::reset(std::size_t n)
{
    parent_.resize(n);
    weight_.assign(n, 1);
    for (std::size_t i = 0; i < n; ++i) parent_[i] = i;
    components_ = n;
}

std::size_t UnionFind::addElement()
{
    const std::size_t index = parent_.size();
    parent_.push_back(index);
    weight_.push_back(1);
    ++components_;
    return index;
}

std::size_t UnionFind::find(std::size_t x)
{
    if (x >= parent_.size()) throw std::out_of_range("UnionFind::find: index range me nahi hai");

    // path compression, iterative (recursion nahi)
    std::size_t root = x;
    while (parent_[root] != root) root = parent_[root];
    while (parent_[x] != root) {
        const std::size_t next = parent_[x];
        parent_[x] = root;
        x = next;
    }
    return root;
}

bool UnionFind::unite(std::size_t a, std::size_t b)
{
    std::size_t ra = find(a);
    std::size_t rb = find(b);
    if (ra == rb) return false;

    // chhota tree bade ke neeche
    if (weight_[ra] < weight_[rb]) {
        const std::size_t tmp = ra;
        ra = rb;
        rb = tmp;
    }
    parent_[rb] = ra;
    weight_[ra] += weight_[rb];
    --components_;
    return true;
}

bool UnionFind::connected(std::size_t a, std::size_t b)
{
    return find(a) == find(b);
}

std::size_t UnionFind::componentSize(std::size_t x)
{
    return weight_[find(x)];
}

} // namespace nova
