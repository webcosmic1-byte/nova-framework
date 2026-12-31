#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <nova/Ai/AiError.hpp>
#include <nova/Ai/VectorStore.hpp>

namespace nova {
namespace Ai {

// text ko vector me badalne ka user ka callback
using Embedder = std::function<std::vector<double>(const std::string&)>;

// ============================================================
//  Chunk / ChunkConfig — text ka ek tukda
// ============================================================
struct Chunk {
    std::string id;         // "<docId>#<index>"
    std::string docId;
    std::size_t index = 0;  // document ke andar is chunk ka number
    std::string text;
    std::size_t start = 0;  // original text me offset
    std::size_t end = 0;
};

struct ChunkConfig {
    std::size_t chunkSize = 200;   // characters
    std::size_t overlap = 40;      // do chunks ke beech overlap (characters)
};

// ============================================================
//  nova::Ai::TextChunker — text ko overlapping chunks me todo
//
//  Chunk khatam karte waqt pehle sentence boundary dhoondhta hai
//  (".", "!", "?", "।", newline), na mile to space par todta hai,
//  wo bhi na mile to hard cut.
//
//  Usage:
//      nova::Ai::ChunkConfig cfg;
//      cfg.chunkSize = 120;
//      cfg.overlap = 20;
//      auto chunks = nova::Ai::TextChunker::split(text, cfg, "doc-1");
// ============================================================
class TextChunker {
public:
    static std::vector<Chunk> split(const std::string& text, const ChunkConfig& config = {},
                                    const std::string& docId = "doc");
    static std::vector<std::string> splitSentences(const std::string& text);
};

// ============================================================
//  nova::Ai::EmbeddingStore — chunks + embeddings + search
//
//  User apna embedder deta hai (std::function<std::string -> vector<double>>),
//  yahi class chunking, indexing aur search jodta hai.
//
//  Usage:
//      nova::Ai::EmbeddingStore store(myEmbedder, {120, 20});
//      store.indexDocument("intro", "Nova ek C++ framework hai. ...");
//      auto hits = store.search("framework kya hai?", 3);
//      std::string ctx = nova::Ai::Rag::buildContext(hits, {600, 0});
// ============================================================
class EmbeddingStore {
public:
    struct Hit {
        Chunk chunk;
        double score = 0.0;
    };

    explicit EmbeddingStore(Embedder embedder = {}, ChunkConfig config = {});

    void setEmbedder(Embedder embedder) { embedder_ = std::move(embedder); }
    bool hasEmbedder() const { return static_cast<bool>(embedder_); }
    void setConfig(const ChunkConfig& config) { config_ = config; }
    const ChunkConfig& config() const { return config_; }

    // ---- indexing ----
    // Chunks bana ke embed karta hai, return = kitne chunks add hue.
    std::size_t indexDocument(const std::string& docId, const std::string& text);
    std::size_t indexText(const std::string& text);          // auto docId "doc-1", "doc-2", ...
    void clear();

    // ---- state ----
    std::size_t chunkCount() const { return vectors_.size(); }
    std::size_t documentCount() const { return documents_.size(); }
    std::vector<Chunk> chunks() const;
    const VectorStore& vectors() const { return vectors_; }
    std::vector<double> embed(const std::string& text) const;

    // ---- search ----
    std::vector<Hit> search(const std::string& query, std::size_t k,
                            Metric metric = Metric::Cosine) const;

private:
    Embedder embedder_;
    ChunkConfig config_;
    VectorStore vectors_;
    std::vector<std::string> documents_;      // index = doc id order
    std::size_t autoDocCounter_ = 0;
};

// ============================================================
//  RAG helpers — retrieved chunks se prompt ka context banao
// ============================================================
namespace Rag {

// prompt me daalne se pehle context ka budget
struct ContextBudget {
    std::size_t maxChars = 2000;   // 0 = koi char limit nahi
    std::size_t maxTokens = 0;     // 0 = koi token limit nahi (token = whitespace word)
    std::string separator = "\n\n---\n\n";
};

// Chunks ko jodta hai, budget ke andar. Jo chunk poora fit nahi hota use
// chhod deta hai (aadha-adhura chunk context me nahi jaata).
std::string buildContext(const std::vector<EmbeddingStore::Hit>& hits,
                         const ContextBudget& budget = {});

// "Context:\n<ctx>\n\nQuestion: <q>\nAnswer:" jaisa ready prompt
std::string buildPrompt(const std::string& question, const std::string& context);

// whitespace se todo — LLM tokens ka mota-mota andaza
std::size_t estimateTokens(const std::string& text);

// text ko char budget me kaat do (word boundary par)
std::string truncate(const std::string& text, std::size_t maxChars);

} // namespace Rag

} // namespace Ai
} // namespace nova
