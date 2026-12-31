// ============================================================
//  src/Ai/VectorStore.cpp — in-memory vector index
// ============================================================

#include <nova/Ai/VectorStore.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

namespace {

// ek line me ek entry (compact JSON) — simple persistent format ka ek record
const char* const kMagic = "NOVA-VECTORSTORE-1";

nova::Json entryToJson(const std::string& id, const std::vector<double>& vec,
                       const std::map<std::string, std::string>& meta)
{
    nova::Json obj = nova::Json::object();
    obj["id"] = nova::Json(id);
    nova::Json arr = nova::Json::array();
    for (double v : vec) arr.pushBack(nova::Json(v));
    obj["vector"] = arr;
    nova::Json m = nova::Json::object();
    for (const auto& kv : meta) m[kv.first] = nova::Json(kv.second);
    obj["meta"] = m;
    return obj;
}

struct RawEntry {
    std::string id;
    std::vector<double> vector;
    std::map<std::string, std::string> meta;
};

RawEntry parseEntry(const nova::Json& obj)
{
    if (!obj.isObject()) throw AiError("VectorStore: entry object hona chahiye");
    RawEntry out;
    out.id = obj["id"].asString();
    if (!obj["vector"].isArray()) throw AiError("VectorStore: 'vector' array hona chahiye");
    for (const nova::Json& v : obj["vector"].getArray()) out.vector.push_back(v.toDouble());
    if (obj.contains("meta") && obj["meta"].isObject()) {
        for (const auto& kv : obj["meta"].items()) out.meta[kv.first] = kv.second.asString();
    }
    return out;
}

std::string readWholeFile(const std::string& path, const char* who)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw AiError(std::string(who) + ": file khuli nahi: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

} // namespace

// ---- add / remove ----

VectorStore::Entry* VectorStore::find(const std::string& id)
{
    for (Entry& e : entries_) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

const VectorStore::Entry* VectorStore::find(const std::string& id) const
{
    for (const Entry& e : entries_) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

void VectorStore::add(const std::string& id, std::vector<double> vector,
                      std::map<std::string, std::string> metadata)
{
    if (id.empty()) throw AiError("VectorStore::add: id khaali nahi ho sakti");
    if (vector.empty()) throw AiError("VectorStore::add: vector khaali nahi ho sakta");
    if (dimension_ == 0) {
        dimension_ = vector.size();
    } else if (vector.size() != dimension_) {
        throw AiError("VectorStore::add: vector ka dim " + std::to_string(vector.size()) +
                      " store ke dim " + std::to_string(dimension_) + " se match nahi karta");
    }
    if (Entry* existing = find(id)) {
        existing->vector = std::move(vector);
        existing->metadata = std::move(metadata);
        return;
    }
    entries_.push_back(Entry{id, std::move(vector), std::move(metadata)});
}

bool VectorStore::remove(const std::string& id)
{
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].id == id) {
            entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(i));
            if (entries_.empty()) dimension_ = 0;
            return true;
        }
    }
    return false;
}

void VectorStore::clear()
{
    entries_.clear();
    dimension_ = 0;
}

bool VectorStore::contains(const std::string& id) const { return find(id) != nullptr; }

const std::vector<double>& VectorStore::vector(const std::string& id) const
{
    const Entry* e = find(id);
    if (!e) throw AiError("VectorStore: id '" + id + "' nahi mili");
    return e->vector;
}

const std::map<std::string, std::string>& VectorStore::metadata(const std::string& id) const
{
    const Entry* e = find(id);
    if (!e) throw AiError("VectorStore: id '" + id + "' nahi mili");
    return e->metadata;
}

std::vector<std::string> VectorStore::ids() const
{
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const Entry& e : entries_) out.push_back(e.id);
    return out;
}

// ---- search ----

double VectorStore::similarity(const std::vector<double>& a, const std::vector<double>& b,
                               Metric metric)
{
    if (a.size() != b.size()) {
        throw AiError("VectorStore::similarity: vector lengths match nahi karti (" +
                      std::to_string(a.size()) + " vs " + std::to_string(b.size()) + ")");
    }
    if (metric == Metric::L2) {
        double total = 0.0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            const double d = a[i] - b[i];
            total += d * d;
        }
        return std::sqrt(total);
    }
    double dot = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) dot += a[i] * b[i];
    if (metric == Metric::Dot) return dot;

    // cosine: norm se divide (khaali/zero vector -> 0 similarity)
    double na = 0.0;
    double nb = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        na += a[i] * a[i];
        nb += b[i] * b[i];
    }
    if (na <= 0.0 || nb <= 0.0) return 0.0;
    return dot / (std::sqrt(na) * std::sqrt(nb));
}

std::vector<SearchResult> VectorStore::search(const std::vector<double>& query, std::size_t k,
                                              Metric metric) const
{
    if (query.empty()) throw AiError("VectorStore::search: query khaali hai");
    if (dimension_ != 0 && query.size() != dimension_) {
        throw AiError("VectorStore::search: query ka dim " + std::to_string(query.size()) +
                      " store ke dim " + std::to_string(dimension_) + " se match nahi karta");
    }
    std::vector<SearchResult> scored;
    scored.reserve(entries_.size());
    for (const Entry& e : entries_) {
        scored.push_back(SearchResult{e.id, similarity(query, e.vector, metric), e.metadata});
    }
    // Cosine/Dot -> bada behtar; L2 -> chhota behtar
    const bool higherIsBetter = (metric != Metric::L2);
    std::sort(scored.begin(), scored.end(), [higherIsBetter](const SearchResult& a,
                                                             const SearchResult& b) {
        if (a.score != b.score) return higherIsBetter ? a.score > b.score : a.score < b.score;
        return a.id < b.id;   // tie par id se deterministic order
    });
    if (k < scored.size()) scored.resize(k);
    return scored;
}

// ---- persistence ----

std::string VectorStore::toJson() const
{
    nova::Json root = nova::Json::object();
    root["format"] = nova::Json("nova-vectorstore");
    root["version"] = nova::Json(1);
    root["dimension"] = nova::Json(static_cast<long long>(dimension_));
    nova::Json entries = nova::Json::array();
    for (const Entry& e : entries_) entries.pushBack(entryToJson(e.id, e.vector, e.metadata));
    root["entries"] = entries;
    return root.dump(2);
}

VectorStore VectorStore::fromJson(const std::string& text)
{
    nova::Json root;
    if (!nova::Json::tryParse(text, root)) {
        throw AiError("VectorStore::fromJson: JSON parse nahi hua");
    }
    if (!root.isObject()) throw AiError("VectorStore::fromJson: object chahiye tha");
    if (root.contains("format") && root["format"].asString() != "nova-vectorstore") {
        throw AiError("VectorStore::fromJson: format match nahi hua");
    }
    VectorStore store;
    if (root.contains("entries") && root["entries"].isArray()) {
        for (const nova::Json& item : root["entries"].getArray()) {
            RawEntry raw = parseEntry(item);
            store.add(raw.id, std::move(raw.vector), std::move(raw.meta));
        }
    }
    return store;
}

void VectorStore::saveJson(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw AiError("VectorStore::saveJson: file likhi nahi ja saki: " + path);
    out << toJson();
}

VectorStore VectorStore::loadJson(const std::string& path)
{
    return fromJson(readWholeFile(path, "VectorStore::loadJson"));
}

// simple persistent format: pehli line magic, doosri line count, phir har
// entry ek line me compact JSON (id + vector + meta)
void VectorStore::save(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw AiError("VectorStore::save: file likhi nahi ja saki: " + path);
    out << kMagic << "\n";
    out << entries_.size() << "\n";
    for (const Entry& e : entries_) {
        out << entryToJson(e.id, e.vector, e.metadata).dump() << "\n";
    }
}

VectorStore VectorStore::load(const std::string& path)
{
    std::istringstream in(readWholeFile(path, "VectorStore::load"));
    std::string magic;
    if (!std::getline(in, magic)) throw AiError("VectorStore::load: file khaali hai");
    if (!magic.empty() && magic.back() == '\r') magic.pop_back();
    if (magic != kMagic) {
        throw AiError("VectorStore::load: magic header match nahi hua ('" + magic + "')");
    }
    std::string countLine;
    if (!std::getline(in, countLine)) throw AiError("VectorStore::load: count line missing");
    const std::size_t expected = static_cast<std::size_t>(std::stoull(countLine));

    VectorStore store;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        nova::Json obj;
        if (!nova::Json::tryParse(line, obj)) {
            throw AiError("VectorStore::load: entry line JSON nahi hai");
        }
        RawEntry raw = parseEntry(obj);
        store.add(raw.id, std::move(raw.vector), std::move(raw.meta));
    }
    if (store.size() != expected) {
        throw AiError("VectorStore::load: count match nahi hua (header " +
                      std::to_string(expected) + ", mili " + std::to_string(store.size()) + ")");
    }
    return store;
}

} // namespace Ai
} // namespace nova
