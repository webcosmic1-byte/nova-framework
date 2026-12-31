// ============================================================
//  src/Ai/Rag.cpp — chunking, embedding store, context builder
// ============================================================

#include <nova/Ai/Rag.hpp>

#include <algorithm>
#include <cctype>

namespace nova {
namespace Ai {

// ---- sentence split ----

std::vector<std::string> TextChunker::splitSentences(const std::string& text)
{
    std::vector<std::string> out;
    std::string current;
    auto flush = [&]() {
        // aage-pichhe ka space hata do, khaali sentence skip
        std::size_t b = 0;
        std::size_t e = current.size();
        while (b < e && std::isspace(static_cast<unsigned char>(current[b]))) ++b;
        while (e > b && std::isspace(static_cast<unsigned char>(current[e - 1]))) --e;
        if (e > b) out.push_back(current.substr(b, e - b));
        current.clear();
    };

    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        current += text[i];
        // sentence end: . ! ? newline, aur Devanagari danda "।" (E0 A5 A4)
        bool end = (c == '.' || c == '!' || c == '?' || c == '\n');
        if (!end && c == 0xE0 && i + 2 < text.size() &&
            static_cast<unsigned char>(text[i + 1]) == 0xA5 &&
            static_cast<unsigned char>(text[i + 2]) == 0xA4) {
            current += text[i + 1];
            current += text[i + 2];
            i += 2;
            end = true;
        }
        if (end) flush();
    }
    flush();
    return out;
}

// ---- chunking ----

std::vector<Chunk> TextChunker::split(const std::string& text, const ChunkConfig& config,
                                      const std::string& docId)
{
    std::vector<Chunk> out;
    if (text.empty()) return out;

    const std::size_t chunkSize = (config.chunkSize == 0) ? 1 : config.chunkSize;
    // overlap chunkSize se chhota hona chahiye, warna loop aage nahi badhega
    const std::size_t overlap = std::min(config.overlap, chunkSize / 2);

    std::size_t start = 0;
    std::size_t index = 0;
    while (start < text.size()) {
        std::size_t end = std::min(start + chunkSize, text.size());

        if (end < text.size()) {
            // pehle sentence boundary dhoondo (aadhe chunk ke baad se)
            const std::size_t minEnd = start + chunkSize / 2;
            bool cut = false;
            for (std::size_t i = end; i > minEnd; --i) {
                const char c = text[i - 1];
                if (c == '.' || c == '!' || c == '?' || c == '\n') {
                    end = i;
                    cut = true;
                    break;
                }
            }
            if (!cut) {
                // sentence boundary nahi mila -> space par todo
                for (std::size_t i = end; i > minEnd; --i) {
                    if (std::isspace(static_cast<unsigned char>(text[i - 1]))) {
                        end = i;
                        break;
                    }
                }
            }
        }

        // chunk ke aage-pichhe ka space hata do
        std::size_t b = start;
        std::size_t e = end;
        while (b < e && std::isspace(static_cast<unsigned char>(text[b]))) ++b;
        while (e > b && std::isspace(static_cast<unsigned char>(text[e - 1]))) --e;

        if (e > b) {
            Chunk chunk;
            chunk.docId = docId;
            chunk.index = index;
            chunk.id = docId + "#" + std::to_string(index);
            chunk.text = text.substr(b, e - b);
            chunk.start = b;
            chunk.end = e;
            out.push_back(std::move(chunk));
            ++index;
        }

        if (end >= text.size()) break;

        std::size_t next = (end > start + overlap) ? end - overlap : end;
        if (next <= start) next = start + 1;   // progress guarantee
        // word ke beech se shuru na ho — agle space tak khiskao (chunk ke end se aage nahi)
        while (next < end && !std::isspace(static_cast<unsigned char>(text[next]))) ++next;
        start = next;
    }
    return out;
}

// ---- EmbeddingStore ----

EmbeddingStore::EmbeddingStore(Embedder embedder, ChunkConfig config)
    : embedder_(std::move(embedder)), config_(config)
{
}

std::vector<double> EmbeddingStore::embed(const std::string& text) const
{
    if (!embedder_) {
        throw AiError("EmbeddingStore: embedder set nahi hai");
    }
    std::vector<double> vec = embedder_(text);
    if (vec.empty()) throw AiError("EmbeddingStore: embedder ne khaali vector diya");
    return vec;
}

std::size_t EmbeddingStore::indexDocument(const std::string& docId, const std::string& text)
{
    if (docId.empty()) throw AiError("EmbeddingStore::indexDocument: docId khaali hai");
    if (!embedder_) throw AiError("EmbeddingStore::indexDocument: embedder set nahi hai");

    const std::vector<Chunk> chunks = TextChunker::split(text, config_, docId);
    if (chunks.empty()) return 0;

    for (const Chunk& chunk : chunks) {
        std::vector<double> vec = embed(chunk.text);
        std::map<std::string, std::string> meta;
        meta["doc"] = chunk.docId;
        meta["index"] = std::to_string(chunk.index);
        meta["start"] = std::to_string(chunk.start);
        meta["end"] = std::to_string(chunk.end);
        meta["text"] = chunk.text;
        vectors_.add(chunk.id, std::move(vec), std::move(meta));
    }
    if (std::find(documents_.begin(), documents_.end(), docId) == documents_.end()) {
        documents_.push_back(docId);
    }
    return chunks.size();
}

std::size_t EmbeddingStore::indexText(const std::string& text)
{
    ++autoDocCounter_;
    return indexDocument("doc-" + std::to_string(autoDocCounter_), text);
}

void EmbeddingStore::clear()
{
    vectors_.clear();
    documents_.clear();
    autoDocCounter_ = 0;
}

std::vector<Chunk> EmbeddingStore::chunks() const
{
    std::vector<Chunk> out;
    for (const std::string& id : vectors_.ids()) {
        const auto& meta = vectors_.metadata(id);
        Chunk chunk;
        chunk.id = id;
        const auto doc = meta.find("doc");
        chunk.docId = (doc == meta.end()) ? "" : doc->second;
        const auto idx = meta.find("index");
        chunk.index = (idx == meta.end()) ? 0 : static_cast<std::size_t>(std::stoull(idx->second));
        const auto start = meta.find("start");
        chunk.start = (start == meta.end()) ? 0 : static_cast<std::size_t>(std::stoull(start->second));
        const auto end = meta.find("end");
        chunk.end = (end == meta.end()) ? 0 : static_cast<std::size_t>(std::stoull(end->second));
        const auto txt = meta.find("text");
        chunk.text = (txt == meta.end()) ? "" : txt->second;
        out.push_back(std::move(chunk));
    }
    return out;
}

std::vector<EmbeddingStore::Hit> EmbeddingStore::search(const std::string& query, std::size_t k,
                                                        Metric metric) const
{
    std::vector<double> queryVector = embed(query);
    const std::vector<SearchResult> results = vectors_.search(queryVector, k, metric);

    std::vector<Hit> hits;
    hits.reserve(results.size());
    for (const SearchResult& r : results) {
        Hit hit;
        hit.score = r.score;
        hit.chunk.id = r.id;
        const auto doc = r.metadata.find("doc");
        hit.chunk.docId = (doc == r.metadata.end()) ? "" : doc->second;
        const auto idx = r.metadata.find("index");
        hit.chunk.index =
            (idx == r.metadata.end()) ? 0 : static_cast<std::size_t>(std::stoull(idx->second));
        const auto start = r.metadata.find("start");
        hit.chunk.start =
            (start == r.metadata.end()) ? 0 : static_cast<std::size_t>(std::stoull(start->second));
        const auto end = r.metadata.find("end");
        hit.chunk.end =
            (end == r.metadata.end()) ? 0 : static_cast<std::size_t>(std::stoull(end->second));
        const auto txt = r.metadata.find("text");
        hit.chunk.text = (txt == r.metadata.end()) ? "" : txt->second;
        hits.push_back(std::move(hit));
    }
    return hits;
}

// ---- RAG helpers ----

namespace Rag {

std::size_t estimateTokens(const std::string& text)
{
    std::size_t count = 0;
    bool inWord = false;
    for (char c : text) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            inWord = false;
        } else if (!inWord) {
            inWord = true;
            ++count;
        }
    }
    return count;
}

std::string truncate(const std::string& text, std::size_t maxChars)
{
    if (maxChars == 0 || text.size() <= maxChars) return text;
    std::size_t cut = maxChars;
    // word ke beech se na kaato
    while (cut > 0 && !std::isspace(static_cast<unsigned char>(text[cut]))) --cut;
    if (cut == 0) cut = maxChars;   // ek hi lamba word tha
    return text.substr(0, cut);
}

std::string buildContext(const std::vector<EmbeddingStore::Hit>& hits, const ContextBudget& budget)
{
    std::string out;
    for (const EmbeddingStore::Hit& hit : hits) {
        if (hit.chunk.text.empty()) continue;
        std::string piece = hit.chunk.text;
        const std::string addition = out.empty() ? piece : budget.separator + piece;

        if (budget.maxChars > 0 && out.size() + addition.size() > budget.maxChars) {
            // poora chunk fit nahi hota — chhod do, chhota chunk baad me aa sakta hai
            continue;
        }
        if (budget.maxTokens > 0 && estimateTokens(out + addition) > budget.maxTokens) continue;

        out += addition;
    }
    return out;
}

std::string buildPrompt(const std::string& question, const std::string& context)
{
    std::string prompt;
    if (!context.empty()) {
        prompt += "Context:\n";
        prompt += context;
        prompt += "\n\n";
    }
    prompt += "Question: ";
    prompt += question;
    prompt += "\nAnswer:";
    return prompt;
}

} // namespace Rag

} // namespace Ai
} // namespace nova
