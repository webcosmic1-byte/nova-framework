#include <nova/Structures/Trie.hpp>

#include <algorithm>
#include <utility>

namespace nova {

namespace {
const std::size_t kNpos = static_cast<std::size_t>(-1);
}

std::size_t Trie::findChild(std::size_t node, unsigned char ch) const
{
    for (const Child& c : nodes_[node].children) {
        if (c.ch == ch) return c.index;
    }
    return kNpos;
}

std::size_t Trie::ensureChild(std::size_t node, unsigned char ch)
{
    const std::size_t found = findChild(node, ch);
    if (found != kNpos) return found;

    Node fresh;
    nodes_.push_back(fresh);
    const std::size_t index = nodes_.size() - 1;
    nodes_[node].children.push_back(Child{ch, index});
    return index;
}

std::size_t Trie::walk(const std::string& text) const
{
    std::size_t node = 0;
    for (char raw : text) {
        const unsigned char ch = static_cast<unsigned char>(raw);
        const std::size_t next = findChild(node, ch);
        if (next == kNpos) return kNpos;
        node = next;
    }
    return node;
}

void Trie::insert(const std::string& word)
{
    std::size_t node = 0;
    for (char raw : word) {
        node = ensureChild(node, static_cast<unsigned char>(raw));
    }
    if (!nodes_[node].terminal) {
        nodes_[node].terminal = true;
        ++wordCount_;
    }
}

bool Trie::contains(const std::string& word) const
{
    const std::size_t node = walk(word);
    return node != kNpos && nodes_[node].terminal;
}

bool Trie::startsWith(const std::string& prefix) const
{
    return walk(prefix) != kNpos;
}

std::vector<std::string> Trie::prefixSearch(const std::string& prefix, std::size_t limit) const
{
    std::vector<std::string> out;
    const std::size_t start = walk(prefix);
    if (start == kNpos) return out;

    // iterative DFS, stack me (node, prefix) — bade trie me stack safe rehta hai
    struct Item {
        std::size_t node;
        std::string text;
    };
    std::vector<Item> stack;
    stack.push_back(Item{start, prefix});

    while (!stack.empty()) {
        Item cur = std::move(stack.back());
        stack.pop_back();

        if (nodes_[cur.node].terminal) {
            out.push_back(cur.text);
            if (limit != 0 && out.size() >= limit) break;
        }

        // children ko reverse order me daalo taaki chhote byte pehle nikle
        const std::vector<Child>& kids = nodes_[cur.node].children;
        for (std::size_t i = kids.size(); i > 0; --i) {
            const Child& c = kids[i - 1];
            stack.push_back(Item{c.index, cur.text + static_cast<char>(c.ch)});
        }
    }

    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> Trie::words() const
{
    return prefixSearch("", 0);
}

bool Trie::erase(const std::string& word)
{
    if (word.empty()) {
        if (!nodes_[0].terminal) return false;
        nodes_[0].terminal = false;
        --wordCount_;
        return true;
    }

    // raaste ke nodes yaad rakho, phir dead branch prune karo
    std::vector<std::size_t> path;
    path.push_back(0);
    std::size_t node = 0;
    for (char raw : word) {
        const std::size_t next = findChild(node, static_cast<unsigned char>(raw));
        if (next == kNpos) return false;
        node = next;
        path.push_back(node);
    }
    if (!nodes_[node].terminal) return false;
    nodes_[node].terminal = false;
    --wordCount_;

    // neeche se upar: khaali leaf hatao
    for (std::size_t i = path.size() - 1; i > 0; --i) {
        const std::size_t child = path[i];
        const std::size_t parent = path[i - 1];
        if (nodes_[child].terminal || !nodes_[child].children.empty()) break;
        // child ka index nodes_ me last hai ya nahi, dono case handle
        std::vector<Child>& kids = nodes_[parent].children;
        for (std::size_t k = 0; k < kids.size(); ++k) {
            if (kids[k].index == child) {
                kids.erase(kids.begin() + static_cast<std::ptrdiff_t>(k));
                break;
            }
        }
        // node ko reuse karne layak banao (index badalne se bachein: swap-erase
        // se index toot jata, isliye sirf terminal/children saaf karte hain)
        nodes_[child].children.clear();
        nodes_[child].terminal = false;
    }
    return true;
}

void Trie::clear()
{
    nodes_.clear();
    nodes_.push_back(Node());
    wordCount_ = 0;
}

std::vector<std::string> Trie::fuzzySearch(const std::string& query, std::size_t maxDistance,
                                           std::size_t limit) const
{
    std::vector<std::string> out;
    const std::size_t m = query.size();

    struct Item {
        std::size_t node;
        std::string text;
        std::vector<std::size_t> row;   // row[j] = distance(text, query[0..j))
    };

    std::vector<Item> stack;
    Item root;
    root.node = 0;
    root.row.resize(m + 1);
    for (std::size_t j = 0; j <= m; ++j) root.row[j] = j;
    stack.push_back(std::move(root));

    // (distance, word) — distance pe sort karna deterministic ranking deta hai
    std::vector<std::pair<std::size_t, std::string>> hits;

    while (!stack.empty()) {
        Item cur = std::move(stack.back());
        stack.pop_back();

        if (nodes_[cur.node].terminal && cur.row[m] <= maxDistance) {
            hits.push_back(std::make_pair(cur.row[m], cur.text));
        }

        for (const Child& c : nodes_[cur.node].children) {
            const char ch = static_cast<char>(c.ch);
            std::vector<std::size_t> next(m + 1);
            next[0] = cur.row[0] + 1;
            std::size_t rowMin = next[0];
            for (std::size_t j = 1; j <= m; ++j) {
                const std::size_t cost = (query[j - 1] == ch) ? 0u : 1u;
                std::size_t best = cur.row[j] + 1;            // deletion
                if (next[j - 1] + 1 < best) best = next[j - 1] + 1;   // insertion
                if (cur.row[j - 1] + cost < best) best = cur.row[j - 1] + cost; // match/sub
                next[j] = best;
                if (best < rowMin) rowMin = best;
            }
            // is branch ka koi bhi aage ka prefix maxDistance se kam nahi ho sakta
            if (rowMin > maxDistance) continue;
            stack.push_back(Item{c.index, cur.text + ch, std::move(next)});
        }
    }

    std::sort(hits.begin(), hits.end());
    for (const auto& h : hits) {
        out.push_back(h.second);
        if (limit != 0 && out.size() >= limit) break;
    }
    return out;
}

} // namespace nova
