#pragma once

#include <cstddef>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace nova {

// ============================================================
//  nova::Graph<T> — directed ya undirected graph (unweighted)
//
//      nova::Graph<std::string> g(false);          // undirected
//      g.addEdge("delhi", "agra");
//      g.addEdge("agra", "jaipur");
//      g.bfs("delhi");                              // {"delhi","agra","jaipur"}
//      g.shortestPath("delhi", "jaipur");           // 3 nodes ka raasta
//      g.connectedComponents();                     // {{...}}
//      g.topologicalSort();                         // directed ke liye
//
//  Nodes insertion order me hi rakhe jate hain, isliye traversal ka
//  output har platform par same (deterministic) rehta hai.
//  T ke liye std::hash aur operator== chahiye.
// ============================================================
template <typename T>
class Graph {
public:
    explicit Graph(bool directed = false) : directed_(directed) {}

    bool directed() const { return directed_; }

    // node add (pehle se hai to kuch nahi hota)
    void addNode(const T& value);

    // edge add — dono nodes na ho to apne aap add ho jate hain
    void addEdge(const T& from, const T& to);

    bool hasNode(const T& value) const;
    bool hasEdge(const T& from, const T& to) const;

    std::size_t nodeCount() const { return nodes_.size(); }
    std::size_t edgeCount() const { return edgeCount_; }
    std::vector<T> nodes() const { return nodes_; }
    std::vector<T> neighbors(const T& value) const;

    // BFS / DFS — start se pahunche jaane wale nodes, traversal order me
    std::vector<T> bfs(const T& start) const;
    std::vector<T> dfs(const T& start) const;

    // sabse chhota raasta (BFS, unweighted). Nahi mila -> khaali vector.
    std::vector<T> shortestPath(const T& start, const T& goal) const;

    // directed graph ke liye: koi cycle hai?
    bool hasCycle() const;

    // topological order (Kahn). Cycle ho to std::runtime_error throw.
    std::vector<T> topologicalSort() const;

    // sabhi weakly-connected components (undirected ke liye components)
    std::vector<std::vector<T>> connectedComponents() const;

private:
    std::size_t indexOf(const T& value) const;   // npos = nahi hai
    std::vector<T> bfsOrder(std::size_t start) const;

    bool directed_;
    std::size_t edgeCount_ = 0;
    std::vector<T> nodes_;
    std::vector<std::vector<std::size_t>> adjacency_;   // adjacency_[i] = i ke neighbours
    std::vector<std::vector<std::size_t>> reverse_;     // incoming edges (topo ke liye)
    std::unordered_map<T, std::size_t> lookup_;
};

} // namespace nova
