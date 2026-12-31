// ============================================================
//  src/Ai/Tokenizer.cpp — BPE tokenizer (train / encode / decode / save)
// ============================================================

#include <nova/Ai/Tokenizer.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

// ---- UTF-8 helpers ----

std::vector<std::string> utf8Codepoints(const std::string& text)
{
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        std::size_t len = 1;
        if ((c & 0x80) == 0) {
            len = 1;
        } else if ((c & 0xE0) == 0xC0) {
            len = 2;
        } else if ((c & 0xF0) == 0xE0) {
            len = 3;
        } else if ((c & 0xF8) == 0xF0) {
            len = 4;
        }
        // text khatam ho raha ho to sirf bacha hua hissa lo (galat UTF-8 par crash na ho)
        if (i + len > text.size()) len = text.size() - i;
        out.push_back(text.substr(i, len));
        i += len;
    }
    return out;
}

std::vector<std::string> splitIntoWords(const std::string& text)
{
    const std::string marker = BpeTokenizer::spaceMarker();
    std::vector<std::string> words;
    std::string current;
    for (const std::string& cp : utf8Codepoints(text)) {
        if (cp == marker) {
            // naya word shuru — pehle wala push karo
            if (!current.empty()) {
                words.push_back(current);
                current.clear();
            }
            current = marker;
        } else {
            current += cp;
        }
    }
    if (!current.empty()) words.push_back(current);
    return words;
}

// ---- BpeTokenizer ----

const std::string& BpeTokenizer::spaceMarker()
{
    static const std::string marker = "\xE2\x96\x81";   // U+2581 LOWER ONE EIGHTH BLOCK
    return marker;
}

void BpeTokenizer::clear()
{
    vocab_.clear();
    index_.clear();
    merges_.clear();
    ranks_.clear();
    unkId_ = 0;
}

void BpeTokenizer::addToken(const std::string& token)
{
    if (index_.find(token) != index_.end()) return;
    const int id = static_cast<int>(vocab_.size());
    vocab_.push_back(token);
    index_[token] = id;
}

void BpeTokenizer::addSpecial(const std::string& token) { addToken(token); }

int BpeTokenizer::tokenId(const std::string& token) const
{
    const auto it = index_.find(token);
    return (it == index_.end()) ? -1 : it->second;
}

bool BpeTokenizer::hasToken(const std::string& token) const
{
    return index_.find(token) != index_.end();
}

std::string BpeTokenizer::token(int id) const
{
    if (id < 0 || static_cast<std::size_t>(id) >= vocab_.size()) {
        throw AiError("BpeTokenizer: token id " + std::to_string(id) + " vocab (" +
                      std::to_string(vocab_.size()) + ") se bahar hai");
    }
    return vocab_[static_cast<std::size_t>(id)];
}

void BpeTokenizer::setUnkId(int id)
{
    if (id < 0 || static_cast<std::size_t>(id) >= vocab_.size()) {
        throw AiError("BpeTokenizer::setUnkId: id vocab se bahar hai");
    }
    unkId_ = id;
}

void BpeTokenizer::train(const std::string& corpus, std::size_t vocabSize)
{
    if (corpus.empty()) throw AiError("BpeTokenizer::train: corpus khaali hai");
    clear();

    // special tokens sabse pehle (id 0 = <unk>)
    addToken("<unk>");
    unkId_ = 0;
    addToken("<s>");
    addToken("</s>");

    // ---- word frequencies ----
    std::map<std::string, std::size_t> freqs;
    for (const std::string& word : splitIntoWords(corpus)) freqs[word] += 1;

    // ---- har word ke symbols (codepoints) ----
    std::map<std::string, std::vector<std::string>> symbols;
    for (const auto& entry : freqs) {
        std::vector<std::string> cps = utf8Codepoints(entry.first);
        for (const std::string& cp : cps) addToken(cp);   // base vocab = saare chars
        symbols[entry.first] = std::move(cps);
    }

    // ---- merge loop ----
    while (vocab_.size() < vocabSize) {
        std::map<std::pair<std::string, std::string>, std::size_t> pairCounts;
        for (const auto& entry : symbols) {
            const std::size_t freq = freqs[entry.first];
            const std::vector<std::string>& syms = entry.second;
            for (std::size_t i = 0; i + 1 < syms.size(); ++i) {
                pairCounts[{syms[i], syms[i + 1]}] += freq;
            }
        }
        if (pairCounts.empty()) break;

        // sabse zyada frequency wala pair (tie par lexicographic chhota — deterministic)
        std::pair<std::string, std::string> best;
        std::size_t bestCount = 0;
        bool found = false;
        for (const auto& entry : pairCounts) {
            if (!found || entry.second > bestCount) {
                best = entry.first;
                bestCount = entry.second;
                found = true;
            }
        }
        if (!found || bestCount < 2) break;   // ek hi baar aaya pair merge karne ka fayda nahi

        const std::string merged = best.first + best.second;
        if (index_.find(merged) != index_.end()) {
            // already vocab me hai (e.g. ek hi codepoint) — merge record mat karo,
            // warna rank table gadbad ho jaayegi. Aage badho.
            merges_.push_back(best);
            ranks_[best] = static_cast<int>(merges_.size()) - 1;
        } else {
            addToken(merged);
            merges_.push_back(best);
            ranks_[best] = static_cast<int>(merges_.size()) - 1;
        }

        // saare words me is pair ko merge karo
        for (auto& entry : symbols) {
            std::vector<std::string>& syms = entry.second;
            std::vector<std::string> out;
            out.reserve(syms.size());
            for (std::size_t i = 0; i < syms.size(); ++i) {
                if (i + 1 < syms.size() && syms[i] == best.first && syms[i + 1] == best.second) {
                    out.push_back(merged);
                    ++i;
                } else {
                    out.push_back(syms[i]);
                }
            }
            syms.swap(out);
        }
    }
}

std::vector<std::string> BpeTokenizer::bpeWord(const std::string& word) const
{
    std::vector<std::string> syms = utf8Codepoints(word);
    while (syms.size() > 1) {
        // sabse kam rank (yaani sabse pehle seekha gaya) pair dhoondo
        int bestRank = (std::numeric_limits<int>::max)();
        std::size_t bestIndex = 0;
        bool found = false;
        for (std::size_t i = 0; i + 1 < syms.size(); ++i) {
            const auto it = ranks_.find({syms[i], syms[i + 1]});
            if (it == ranks_.end()) continue;
            if (!found || it->second < bestRank) {
                bestRank = it->second;
                bestIndex = i;
                found = true;
            }
        }
        if (!found) break;
        syms[bestIndex] = syms[bestIndex] + syms[bestIndex + 1];
        syms.erase(syms.begin() + static_cast<std::ptrdiff_t>(bestIndex) + 1);
    }
    return syms;
}

Tokenized BpeTokenizer::encode(const std::string& text) const
{
    if (vocab_.empty()) {
        throw AiError("BpeTokenizer::encode: vocab khaali hai (pehle train() ya load() karo)");
    }
    Tokenized out;
    for (const std::string& word : splitIntoWords(text)) {
        if (ranks_.empty()) {
            // Merge table nahi hai (SentencePiece ka plain .vocab) -> greedy
            // longest-match: jitna lamba token vocab me milta hai wo pehle lo.
            const std::vector<std::string> cps = utf8Codepoints(word);
            std::size_t i = 0;
            while (i < cps.size()) {
                std::size_t matchedLen = 0;
                int matchedId = -1;
                std::string candidate;
                for (std::size_t j = i; j < cps.size(); ++j) {
                    candidate += cps[j];
                    const auto it = index_.find(candidate);
                    if (it != index_.end()) {
                        matchedLen = j - i + 1;
                        matchedId = it->second;
                    }
                }
                if (matchedId >= 0) {
                    out.ids.push_back(matchedId);
                    out.tokens.push_back(token(matchedId));
                    i += matchedLen;
                } else {
                    out.ids.push_back(unkId_);
                    out.tokens.push_back(token(unkId_));
                    i += 1;
                }
            }
            continue;
        }
        for (const std::string& sym : bpeWord(word)) {
            int id = tokenId(sym);
            if (id < 0) id = unkId_;   // unknown token -> <unk>
            out.ids.push_back(id);
            out.tokens.push_back(token(id));
        }
    }
    return out;
}

std::vector<int> BpeTokenizer::encodeIds(const std::string& text) const
{
    return encode(text).ids;
}

std::string BpeTokenizer::decode(const std::vector<int>& ids) const
{
    std::string text;
    for (int id : ids) text += token(id);
    // "▁" wapas space
    const std::string marker = spaceMarker();
    std::string out;
    for (std::size_t i = 0; i < text.size();) {
        if (text.compare(i, marker.size(), marker) == 0) {
            out += ' ';
            i += marker.size();
        } else {
            out += text[i];
            ++i;
        }
    }
    // SentencePiece jaisa: shuru ka ek extra space hata do
    if (!out.empty() && out[0] == ' ') out.erase(out.begin());
    return out;
}

// ---- persistence ----

std::string BpeTokenizer::toJson() const
{
    nova::Json root = nova::Json::object();
    root["type"] = nova::Json("bpe");
    root["unk_id"] = nova::Json(unkId_);

    nova::Json vocab = nova::Json::array();
    for (const std::string& t : vocab_) vocab.pushBack(nova::Json(t));
    root["vocab"] = vocab;

    nova::Json merges = nova::Json::array();
    for (const auto& m : merges_) {
        nova::Json pair = nova::Json::array();
        pair.pushBack(nova::Json(m.first));
        pair.pushBack(nova::Json(m.second));
        merges.pushBack(pair);
    }
    root["merges"] = merges;
    return root.dump(2);
}

BpeTokenizer BpeTokenizer::fromJson(const std::string& text)
{
    nova::Json root;
    if (!nova::Json::tryParse(text, root)) {
        throw AiError("BpeTokenizer::fromJson: JSON parse nahi hua");
    }
    if (!root.isObject()) throw AiError("BpeTokenizer::fromJson: object chahiye tha");
    const std::string type = root.contains("type") ? root["type"].asString() : "bpe";
    if (type != "bpe") {
        throw AiError("BpeTokenizer::fromJson: type '" + type + "' support nahi hai");
    }

    BpeTokenizer tokenizer;
    const nova::Json vocab = root.contains("vocab") ? root["vocab"] : nova::Json::array();
    if (!vocab.isArray() || vocab.size() == 0) {
        throw AiError("BpeTokenizer::fromJson: vocab khaali hai");
    }
    for (const nova::Json& item : vocab.getArray()) tokenizer.addToken(item.asString());

    const nova::Json merges = root.contains("merges") ? root["merges"] : nova::Json::array();
    if (merges.isArray()) {
        for (const nova::Json& pair : merges.getArray()) {
            if (!pair.isArray() || pair.size() != 2) {
                throw AiError("BpeTokenizer::fromJson: har merge do strings ka array hona chahiye");
            }
            const std::pair<std::string, std::string> p{pair[std::size_t(0)].asString(),
                                                        pair[std::size_t(1)].asString()};
            tokenizer.merges_.push_back(p);
            tokenizer.ranks_[p] = static_cast<int>(tokenizer.merges_.size()) - 1;
        }
    }

    if (root.contains("unk_id")) {
        tokenizer.unkId_ = static_cast<int>(root["unk_id"].toLong());
        if (tokenizer.unkId_ < 0 ||
            static_cast<std::size_t>(tokenizer.unkId_) >= tokenizer.vocab_.size()) {
            throw AiError("BpeTokenizer::fromJson: unk_id vocab se bahar hai");
        }
    }
    return tokenizer;
}

void BpeTokenizer::save(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw AiError("BpeTokenizer::save: file likhi nahi ja saki: " + path);
    out << toJson();
}

BpeTokenizer BpeTokenizer::load(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw AiError("BpeTokenizer::load: file khuli nahi: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return fromJson(buffer.str());
}

namespace {

// "123" jaisa pura integer hai?
bool isIntegerToken(const std::string& text)
{
    if (text.empty()) return false;
    for (char c : text) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::string trimCr(std::string s)
{
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
    return s;
}

} // namespace

BpeTokenizer BpeTokenizer::fromVocabText(const std::string& text)
{
    // line: "piece<TAB>score"  (score float -> id = line number)
    //    ya "piece<TAB>id"     (doosra column integer -> wahi id)
    // Format poore file me ek hi hota hai — isliye pehli line se decide karte hain
    // (per-line decide karte to "…\t0" wali line galti se id column ban jaati).
    struct Row {
        std::string piece;
        int id;
    };
    std::vector<std::pair<std::string, std::string>> raw;
    {
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            line = trimCr(line);
            if (line.empty()) continue;
            const std::size_t tab = line.find('\t');
            std::string piece = (tab == std::string::npos) ? line : line.substr(0, tab);
            std::string second = (tab == std::string::npos) ? "" : line.substr(tab + 1);
            // teesra column ho to pehla hi lete hain
            const std::size_t tab2 = second.find('\t');
            if (tab2 != std::string::npos) second = second.substr(0, tab2);
            raw.emplace_back(piece, second);
        }
    }
    if (raw.empty()) throw AiError("BpeTokenizer::fromVocabText: vocab khaali hai");

    const bool idMode = !raw[0].second.empty() && isIntegerToken(raw[0].second);

    std::vector<Row> rows;
    std::size_t maxId = 0;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const int id = idMode ? std::stoi(raw[i].second) : static_cast<int>(i);
        if (id < 0) throw AiError("BpeTokenizer::fromVocabText: negative id");
        rows.push_back(Row{raw[i].first, id});
        maxId = std::max(maxId, static_cast<std::size_t>(id));
    }

    BpeTokenizer tokenizer;
    tokenizer.vocab_.assign(maxId + 1, std::string());
    for (const Row& row : rows) {
        if (row.id < 0) throw AiError("BpeTokenizer::fromVocabText: negative id");
        tokenizer.vocab_[static_cast<std::size_t>(row.id)] = row.piece;
    }
    // holes (agar ids beech me chhoote hain) ko "<unused>" bana do, taaki
    // vocab me khaali string na rahe
    for (std::size_t i = 0; i < tokenizer.vocab_.size(); ++i) {
        if (tokenizer.vocab_[i].empty()) tokenizer.vocab_[i] = "<unused>";
        tokenizer.index_[tokenizer.vocab_[i]] = static_cast<int>(i);
    }
    const auto unk = tokenizer.index_.find("<unk>");
    tokenizer.unkId_ = (unk == tokenizer.index_.end()) ? 0 : unk->second;
    return tokenizer;
}

BpeTokenizer BpeTokenizer::fromVocabFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw AiError("BpeTokenizer::fromVocabFile: file khuli nahi: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return fromVocabText(buffer.str());
}

} // namespace Ai
} // namespace nova
