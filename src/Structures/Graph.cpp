#include <nova/Structures/Graph.hpp>

#include <deque>
#include <string>

namespace nova {

namespace {
const std::size_t kNone = static_cast<std::size_t>(-1);
}

template <typename T>
std::size_t Graph<T>::indexOf(const T& value) const
{
    const auto it = lookup_.find(value);
    if (it == lookup_.end()) return kNone;
    return it->second;
}

template <typename T>
void Graph<T>::addNode(const T& value)
{
    if (lookup_.find(value) != lookup_.end()) return;
    const std::size_t index = nodes_.size();
    nodes_.push_back(value);
    adjacency_.push_back(std::vector<std::size_t>());
    reverse_.push_back(std::vector<std::size_t>());
    lookup_[value] = index;
}

template <typename T>
void Graph<T>::addEdge(const T& from, const T& to)
{
    addNode(from);
    addNode(to);
    const std::size_t a = indexOf(from);
    const std::size_t b = indexOf(to);

    adjacency_[a].push_back(b);
    reverse_[b].push_back(a);
    ++edgeCount_;

    if (!directed_) {
        adjacency_[b].push_back(a);
        reverse_[a].push_back(b);
        ++edgeCount_;
    }
}

template <typename T>
bool Graph<T>::hasNode(const T& value) const
{
    return lookup_.find(value) != lookup_.end();
}

template <typename T>
bool Graph<T>::hasEdge(const T& from, const T& to) const
{
    const std::size_t a = indexOf(from);
    const std::size_t b = indexOf(to);
    if (a == kNone || b == kNone) return false;
    for (std::size_t n : adjacency_[a]) {
        if (n == b) return true;
    }
    return false;
}

template <typename T>
std::vector<T> Graph<T>::neighbors(const T& value) const
{
    std::vector<T> out;
    const std::size_t a = indexOf(value);
    if (a == kNone) return out;
    for (std::size_t n : adjacency_[a]) out.push_back(nodes_[n]);
    return out;
}

template <typename T>
std::vector<T> Graph<T>::bfsOrder(std::size_t start) const
{
    std::vector<T> order;
    std::vector<bool> seen(nodes_.size(), false);
    std::deque<std::size_t> queue;
    queue.push_back(start);
    seen[start] = true;

    while (!queue.empty()) {
        const std::size_t cur = queue.front();
        queue.pop_front();
        order.push_back(nodes_[cur]);
        for (std::size_t n : adjacency_[cur]) {
            if (seen[n]) continue;
            seen[n] = true;
            queue.push_back(n);
        }
    }
    return order;
}

template <typename T>
std::vector<T> Graph<T>::bfs(const T& start) const
{
    const std::size_t s = indexOf(start);
    if (s == kNone) return std::vector<T>();
    return bfsOrder(s);
}

template <typename T>
std::vector<T> Graph<T>::dfs(const T& start) const
{
    std::vector<T> order;
    const std::size_t s = indexOf(start);
    if (s == kNone) return order;

    // iterative DFS — recursion se stack overflow ka darr nahi
    std::vector<bool> seen(nodes_.size(), false);
    std::vector<std::size_t> stack;
    stack.push_back(s);

    while (!stack.empty()) {
        const std::size_t cur = stack.back();
        stack.pop_back();
        if (seen[cur]) continue;
        seen[cur] = true;
        order.push_back(nodes_[cur]);

        // neighbours ko ulta daalo taaki pehla neighbour pehle nikle
        const std::vector<std::size_t>& kids = adjacency_[cur];
        for (std::size_t i = kids.size(); i > 0; --i) {
            if (!seen[kids[i - 1]]) stack.push_back(kids[i - 1]);
        }
    }
    return order;
}

template <typename T>
std::vector<T> Graph<T>::shortestPath(const T& start, const T& goal) const
{
    std::vector<T> path;
    const std::size_t s = indexOf(start);
    const std::size_t g = indexOf(goal);
    if (s == kNone || g == kNone) return path;

    std::vector<std::size_t> parent(nodes_.size(), kNone);
    std::vector<bool> seen(nodes_.size(), false);
    std::deque<std::size_t> queue;
    queue.push_back(s);
    seen[s] = true;

    bool found = false;
    while (!queue.empty()) {
        const std::size_t cur = queue.front();
        queue.pop_front();
        if (cur == g) {
            found = true;
            break;
        }
        for (std::size_t n : adjacency_[cur]) {
            if (seen[n]) continue;
            seen[n] = true;
            parent[n] = cur;
            queue.push_back(n);
        }
    }
    if (!found) return path;

    // goal se start tak ulta chal ke raasta banao
    std::size_t cur = g;
    while (cur != kNone) {
        path.push_back(nodes_[cur]);
        if (cur == s) break;
        cur = parent[cur];
    }
    if (path.empty() || !(path.back() == start)) return std::vector<T>();
    for (std::size_t i = 0, j = path.size() - 1; i < j; ++i, --j) {
        T tmp = path[i];
        path[i] = path[j];
        path[j] = tmp;
    }
    return path;
}

template <typename T>
bool Graph<T>::hasCycle() const
{
    const std::size_t n = nodes_.size();
    if (!directed_) {
        // undirected: DFS me visited neighbour jo parent nahi hai -> cycle
        std::vector<bool> seen(n, false);
        std::vector<std::size_t> parent(n, kNone);
        for (std::size_t start = 0; start < n; ++start) {
            if (seen[start]) continue;
            std::vector<std::size_t> stack;
            stack.push_back(start);
            seen[start] = true;
            while (!stack.empty()) {
                const std::size_t cur = stack.back();
                stack.pop_back();
                for (std::size_t nb : adjacency_[cur]) {
                    if (!seen[nb]) {
                        seen[nb] = true;
                        parent[nb] = cur;
                        stack.push_back(nb);
                    } else if (parent[cur] != nb) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    // directed: Kahn's algorithm — jo nodes order me nahi aaye, wo cycle me hain
    std::vector<std::size_t> indegree(n, 0);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t nb : adjacency_[i]) ++indegree[nb];
    }
    std::deque<std::size_t> queue;
    for (std::size_t i = 0; i < n; ++i) {
        if (indegree[i] == 0) queue.push_back(i);
    }
    std::size_t visited = 0;
    while (!queue.empty()) {
        const std::size_t cur = queue.front();
        queue.pop_front();
        ++visited;
        for (std::size_t nb : adjacency_[cur]) {
            if (--indegree[nb] == 0) queue.push_back(nb);
        }
    }
    return visited != n;
}

template <typename T>
std::vector<T> Graph<T>::topologicalSort() const
{
    if (!directed_) throw std::runtime_error("Graph::topologicalSort: graph directed hona chahiye");

    const std::size_t n = nodes_.size();
    std::vector<std::size_t> indegree(n, 0);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t nb : adjacency_[i]) ++indegree[nb];
    }

    std::deque<std::size_t> queue;
    for (std::size_t i = 0; i < n; ++i) {
        if (indegree[i] == 0) queue.push_back(i);
    }

    std::vector<T> order;
    while (!queue.empty()) {
        const std::size_t cur = queue.front();
        queue.pop_front();
        order.push_back(nodes_[cur]);
        for (std::size_t nb : adjacency_[cur]) {
            if (--indegree[nb] == 0) queue.push_back(nb);
        }
    }
    if (order.size() != n) throw std::runtime_error("Graph::topologicalSort: cycle hai");
    return order;
}

template <typename T>
std::vector<std::vector<T>> Graph<T>::connectedComponents() const
{
    const std::size_t n = nodes_.size();
    std::vector<std::vector<T>> out;
    std::vector<bool> seen(n, false);

    for (std::size_t start = 0; start < n; ++start) {
        if (seen[start]) continue;
        // dono taraf ke edges dekho -> weakly connected components
        std::vector<std::size_t> stack;
        stack.push_back(start);
        seen[start] = true;
        std::vector<bool> inComp(n, false);
        inComp[start] = true;
        while (!stack.empty()) {
            const std::size_t cur = stack.back();
            stack.pop_back();
            for (std::size_t nb : adjacency_[cur]) {
                if (!seen[nb]) {
                    seen[nb] = true;
                    inComp[nb] = true;
                    stack.push_back(nb);
                }
            }
            for (std::size_t nb : reverse_[cur]) {
                if (!seen[nb]) {
                    seen[nb] = true;
                    inComp[nb] = true;
                    stack.push_back(nb);
                }
            }
        }
        // component ke nodes insertion order me
        std::vector<T> comp;
        for (std::size_t i = 0; i < n; ++i) {
            if (inComp[i]) comp.push_back(nodes_[i]);
        }
        out.push_back(comp);
    }
    return out;
}

template class Graph<std::string>;
template class Graph<int>;

} // namespace nova
