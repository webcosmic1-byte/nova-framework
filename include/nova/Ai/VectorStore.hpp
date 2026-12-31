#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include <nova/Ai/AiError.hpp>

namespace nova {
namespace Ai {

// similarity ka tarika
enum class Metric {
    Cosine,   // default — cosine similarity (bada = behtar)
    Dot,      // raw dot product (bada = behtar)
    L2        // Euclidean distance (chhota = behtar)
};

struct SearchResult {
    std::string id;
    double score = 0.0;                    // metric ke hisaab se (Cosine/Dot = bada behtar, L2 = chhota behtar)
    std::map<std::string, std::string> metadata;
};

// ============================================================
//  nova::Ai::VectorStore — in-memory vector index
//
//  Har entry: id + vector + metadata (string -> string map).
//  Cosine / dot / L2 similarity, top-k search, add/remove/clear,
//  JSON me save/load + ek simple persistent file format.
//
//  Usage:
//      nova::Ai::VectorStore store;
//      store.add("doc1", {0.1, 0.9, 0.0}, {{"lang", "hi"}});
//      store.add("doc2", {0.8, 0.1, 0.1});
//      auto hits = store.search({0.9, 0.1, 0.0}, 2);   // cosine, top-2
//      store.save("vectors.nvs");
//      nova::Ai::VectorStore again = nova::Ai::VectorStore::load("vectors.nvs");
//
//  Sab vectors ki length same honi chahiye — pehli entry se dim fix ho
//  jaati hai, uske baad alag length -> AiError.
// ============================================================
class VectorStore {
public:
    VectorStore() = default;

    // ---- add / remove ----
    // Wahi id dobara di to purani entry replace ho jaati hai.
    void add(const std::string& id, std::vector<double> vector,
             std::map<std::string, std::string> metadata = {});
    bool remove(const std::string& id);                 // true = hataya gaya
    void clear();
    bool contains(const std::string& id) const;
    std::size_t size() const { return entries_.size(); }
    bool empty() const { return entries_.empty(); }

    // ---- read ----
    const std::vector<double>& vector(const std::string& id) const;      // missing -> AiError
    const std::map<std::string, std::string>& metadata(const std::string& id) const;
    std::vector<std::string> ids() const;
    std::size_t dimension() const { return dimension_; }

    // ---- search ----
    std::vector<SearchResult> search(const std::vector<double>& query, std::size_t k,
                                     Metric metric = Metric::Cosine) const;
    static double similarity(const std::vector<double>& a, const std::vector<double>& b, Metric metric);

    // ---- persistence ----
    std::string toJson() const;
    static VectorStore fromJson(const std::string& text);
    void saveJson(const std::string& path) const;
    static VectorStore loadJson(const std::string& path);

    // simple persistent file format (text, magic header + id/dim/values/meta)
    void save(const std::string& path) const;
    static VectorStore load(const std::string& path);

private:
    struct Entry {
        std::string id;
        std::vector<double> vector;
        std::map<std::string, std::string> metadata;
    };
    std::vector<Entry> entries_;
    std::size_t dimension_ = 0;

    Entry* find(const std::string& id);
    const Entry* find(const std::string& id) const;
};

} // namespace Ai
} // namespace nova
