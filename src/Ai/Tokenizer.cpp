// ============================================================
//  src/Ai/Tokenizer.cpp — BPE tokenizer (train / encode / decode / save)
// ============================================================

#include <nova/Ai/Tokenizer.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

namespace {

// "<0x41>" jaisa byte-fallback piece -> byte value (0..255), warna -1
int parseBytePiece(const std::string& piece)
{
    if (piece.size() != 6) return -1;
    if (piece[0] != '<' || piece[1] != '0' || (piece[2] != 'x' && piece[2] != 'X') ||
        piece[5] != '>') {
        return -1;
    }
    int value = 0;
    for (std::size_t i = 3; i < 5; ++i) {
        const char c = piece[i];
        int digit = -1;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        if (digit < 0) return -1;
        value = value * 16 + digit;
    }
    return value;
}

} // namespace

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
    scores_.clear();
    types_.clear();
    byteIds_.fill(-1);
    addDummyPrefix_ = true;
    bosId_ = -1;
    eosId_ = -1;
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
    // SentencePiece .model se load hua hai (scores maujood hain) -> Viterbi
    if (!scores_.empty()) return encodeUnigram(text);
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
    for (int id : ids) {
        const std::string piece = token(id);            // bahar wala id -> AiError
        if (!types_.empty() && static_cast<std::size_t>(id) < types_.size()) {
            const int type = types_[static_cast<std::size_t>(id)];
            if (type == static_cast<int>(PieceType::Control) ||
                type == static_cast<int>(PieceType::Unused)) {
                continue;                               // <s>, </s>, unused — text me nahi aate
            }
            if (type == static_cast<int>(PieceType::Byte)) {
                const int value = parseBytePiece(piece);   // "<0x41>" -> 'A'
                if (value >= 0) {
                    text += static_cast<char>(value);
                    continue;
                }
            }
        }
        text += piece;
    }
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

    // SentencePiece .model se aaya tokenizer: scores/types bhi save karo,
    // taaki load ke baad wahi Viterbi behaviour mile.
    if (!scores_.empty()) {
        root["sentencepiece"] = nova::Json(true);
        root["add_dummy_prefix"] = nova::Json(addDummyPrefix_);
        nova::Json scoreArray = nova::Json::array();
        for (float score : scores_) scoreArray.pushBack(nova::Json(static_cast<double>(score)));
        root["scores"] = scoreArray;
        nova::Json typeArray = nova::Json::array();
        for (int type : types_) typeArray.pushBack(nova::Json(type));
        root["types"] = typeArray;
    }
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

    // SentencePiece model wala data (agar save hua tha)
    if (root.contains("scores") && root["scores"].isArray()) {
        const nova::Json scoreArray = root["scores"];
        if (scoreArray.size() != tokenizer.vocab_.size()) {
            throw AiError("BpeTokenizer::fromJson: scores ka size vocab se match nahi karta");
        }
        for (const nova::Json& item : scoreArray.getArray()) {
            tokenizer.scores_.push_back(static_cast<float>(item.toDouble()));
        }
        if (root.contains("types") && root["types"].isArray()) {
            const nova::Json typeArray = root["types"];
            if (typeArray.size() != tokenizer.vocab_.size()) {
                throw AiError("BpeTokenizer::fromJson: types ka size vocab se match nahi karta");
            }
            for (const nova::Json& item : typeArray.getArray()) {
                tokenizer.types_.push_back(static_cast<int>(item.toLong()));
            }
        }
        if (root.contains("add_dummy_prefix") && root["add_dummy_prefix"].isBoolean()) {
            tokenizer.addDummyPrefix_ = root["add_dummy_prefix"].toBool();
        }
        tokenizer.refreshModelTables();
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

// ============================================================
//  SentencePiece ka binary .model (protobuf ModelProto)
//
//  Wire format (field numbers SentencePiece me stable hain):
//    ModelProto     : 1 = repeated SentencePiece, 2 = TrainerSpec,
//                     3 = NormalizerSpec, 4 = SelfTestData,
//                     5 = DenormalizerSpec
//    SentencePiece  : 1 = piece (string), 2 = score (float, fixed32),
//                     3 = type (enum varint)
//    NormalizerSpec : 3 = add_dummy_prefix (bool varint)
//
//  Yahan apna chhota reader hai — koi protobuf library nahi chahiye.
//  Har read bounds-check hota hai; kata hua / galat input -> false ->
//  upar AiError.
// ============================================================
namespace {

class PbReader {
public:
    explicit PbReader(const std::string& bytes) : data_(bytes) {}

    bool eof() const { return pos_ >= data_.size(); }
    std::size_t remaining() const { return data_.size() - pos_; }

    // varint (base-128, little endian). Bahut lamba ya kata hua -> false.
    bool readVarint(std::uint64_t& out)
    {
        std::uint64_t result = 0;
        int shift = 0;
        while (true) {
            if (pos_ >= data_.size()) return false;
            const unsigned char byte = static_cast<unsigned char>(data_[pos_++]);
            if (shift > 63) return false;
            result |= static_cast<std::uint64_t>(byte & 0x7Fu) << shift;
            if ((byte & 0x80u) == 0) break;
            shift += 7;
            if (shift > 63) return false;
        }
        out = result;
        return true;
    }

    // tag = (field_number << 3) | wire_type
    bool readTag(std::uint32_t& field, std::uint32_t& wire)
    {
        std::uint64_t tag = 0;
        if (!readVarint(tag)) return false;
        if (tag == 0 || tag > 0xFFFFFFFFull) return false;
        wire = static_cast<std::uint32_t>(tag & 0x7u);
        field = static_cast<std::uint32_t>(tag >> 3);
        return field != 0;
    }

    bool readLengthDelimited(std::string& out)
    {
        std::uint64_t length = 0;
        if (!readVarint(length)) return false;
        if (length > remaining()) return false;              // kata hua length
        out.assign(data_, pos_, static_cast<std::size_t>(length));
        pos_ += static_cast<std::size_t>(length);
        return true;
    }

    bool readFixed32(std::uint32_t& out)
    {
        if (remaining() < 4) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            out |= static_cast<std::uint32_t>(static_cast<unsigned char>(data_[pos_ + i]))
                   << (8 * i);
        }
        pos_ += 4;
        return true;
    }

    bool readFixed64(std::uint64_t& out)
    {
        if (remaining() < 8) return false;
        out = 0;
        for (int i = 0; i < 8; ++i) {
            out |= static_cast<std::uint64_t>(static_cast<unsigned char>(data_[pos_ + i]))
                   << (8 * i);
        }
        pos_ += 8;
        return true;
    }

    // anjaan field chhod do (wire type ke hisaab se)
    bool skip(std::uint32_t wire)
    {
        switch (wire) {
            case 0: { std::uint64_t v = 0; return readVarint(v); }
            case 1: { std::uint64_t v = 0; return readFixed64(v); }
            case 2: { std::string v; return readLengthDelimited(v); }
            case 5: { std::uint32_t v = 0; return readFixed32(v); }
            default: return false;                            // groups / invalid wire type
        }
    }

private:
    const std::string& data_;
    std::size_t pos_ = 0;
};

struct SpmPiece {
    std::string piece;
    float score = 0.0f;
    int type = static_cast<int>(PieceType::Normal);
    bool sawPiece = false;
};

struct SpmModel {
    std::vector<SpmPiece> pieces;
    bool addDummyPrefix = true;
};

// SentencePiece message: 1 = piece, 2 = score (float), 3 = type (varint)
bool parseSentencePieceMessage(const std::string& bytes, SpmPiece& out)
{
    PbReader reader(bytes);
    while (!reader.eof()) {
        std::uint32_t field = 0;
        std::uint32_t wire = 0;
        if (!reader.readTag(field, wire)) return false;
        if (field == 1) {
            if (wire != 2) return false;
            if (!reader.readLengthDelimited(out.piece)) return false;
            out.sawPiece = true;
        } else if (field == 2) {
            if (wire != 5) return false;                      // float = fixed32
            std::uint32_t bits = 0;
            if (!reader.readFixed32(bits)) return false;
            std::memcpy(&out.score, &bits, sizeof(out.score));
        } else if (field == 3) {
            if (wire != 0) return false;
            std::uint64_t value = 0;
            if (!reader.readVarint(value)) return false;
            out.type = static_cast<int>(value);
        } else if (!reader.skip(wire)) {
            return false;
        }
    }
    return true;
}

// NormalizerSpec: 3 = add_dummy_prefix (bool)
bool parseNormalizerSpec(const std::string& bytes, SpmModel& out)
{
    PbReader reader(bytes);
    while (!reader.eof()) {
        std::uint32_t field = 0;
        std::uint32_t wire = 0;
        if (!reader.readTag(field, wire)) return false;
        if (field == 3) {
            if (wire != 0) return false;
            std::uint64_t value = 0;
            if (!reader.readVarint(value)) return false;
            out.addDummyPrefix = (value != 0);
        } else if (!reader.skip(wire)) {
            return false;
        }
    }
    return true;
}

// ModelProto: 1 = repeated SentencePiece, 3 = NormalizerSpec (baaki skip)
bool parseModelProto(const std::string& bytes, SpmModel& out)
{
    PbReader reader(bytes);
    while (!reader.eof()) {
        std::uint32_t field = 0;
        std::uint32_t wire = 0;
        if (!reader.readTag(field, wire)) return false;
        if (field == 1) {
            if (wire != 2) return false;
            std::string sub;
            if (!reader.readLengthDelimited(sub)) return false;
            SpmPiece piece;
            if (!parseSentencePieceMessage(sub, piece)) return false;
            if (!piece.sawPiece) return false;                // piece field hi nahi
            out.pieces.push_back(std::move(piece));
        } else if (field == 3) {
            if (wire != 2) return false;
            std::string sub;
            if (!reader.readLengthDelimited(sub)) return false;
            if (!parseNormalizerSpec(sub, out)) return false;
        } else if (!reader.skip(wire)) {
            return false;
        }
    }
    return true;
}

} // namespace

void BpeTokenizer::refreshModelTables()
{
    byteIds_.fill(-1);
    bosId_ = -1;
    eosId_ = -1;
    if (types_.empty() || types_.size() != vocab_.size()) return;
    for (std::size_t i = 0; i < vocab_.size(); ++i) {
        const std::string& piece = vocab_[i];
        switch (static_cast<PieceType>(types_[i])) {
            case PieceType::Unknown:
                unkId_ = static_cast<int>(i);                 // <unk> ka id model se hi
                break;
            case PieceType::Control:
                if (piece == "<s>") bosId_ = static_cast<int>(i);
                else if (piece == "</s>") eosId_ = static_cast<int>(i);
                break;
            case PieceType::Byte: {
                const int value = parseBytePiece(piece);
                if (value >= 0 && byteIds_[static_cast<std::size_t>(value)] < 0) {
                    byteIds_[static_cast<std::size_t>(value)] = static_cast<int>(i);
                }
                break;
            }
            default:
                break;
        }
    }
}

int BpeTokenizer::pieceType(int id) const
{
    if (id < 0 || static_cast<std::size_t>(id) >= vocab_.size()) {
        throw AiError("BpeTokenizer::pieceType: id " + std::to_string(id) +
                      " vocab se bahar hai");
    }
    if (types_.size() != vocab_.size()) return static_cast<int>(PieceType::Normal);
    return types_[static_cast<std::size_t>(id)];
}

float BpeTokenizer::pieceScore(int id) const
{
    if (id < 0 || static_cast<std::size_t>(id) >= vocab_.size()) {
        throw AiError("BpeTokenizer::pieceScore: id " + std::to_string(id) +
                      " vocab se bahar hai");
    }
    if (scores_.size() != vocab_.size()) return 0.0f;
    return scores_[static_cast<std::size_t>(id)];
}

BpeTokenizer BpeTokenizer::fromSentencePieceBytes(const std::string& bytes)
{
    if (bytes.empty()) {
        throw AiError("BpeTokenizer::fromSentencePieceBytes: input khaali hai");
    }

    SpmModel model;
    if (!parseModelProto(bytes, model)) {
        throw AiError("BpeTokenizer::fromSentencePieceBytes: ModelProto parse nahi hua "
                      "(bytes kate hue ya galat hain)");
    }
    if (model.pieces.empty()) {
        throw AiError("BpeTokenizer::fromSentencePieceBytes: model me ek bhi piece nahi hai");
    }

    BpeTokenizer tokenizer;
    tokenizer.vocab_.reserve(model.pieces.size());
    tokenizer.scores_.reserve(model.pieces.size());
    tokenizer.types_.reserve(model.pieces.size());
    for (const SpmPiece& piece : model.pieces) {
        if (piece.piece.empty()) {
            throw AiError("BpeTokenizer::fromSentencePieceBytes: khaali piece mila (id " +
                          std::to_string(tokenizer.vocab_.size()) + ")");
        }
        const int id = static_cast<int>(tokenizer.vocab_.size());
        tokenizer.vocab_.push_back(piece.piece);
        tokenizer.scores_.push_back(piece.score);
        tokenizer.types_.push_back(piece.type);
        // pehla hi id jeetta hai (duplicate piece ho to bhi deterministic)
        if (tokenizer.index_.find(piece.piece) == tokenizer.index_.end()) {
            tokenizer.index_[piece.piece] = id;
        }
    }
    tokenizer.addDummyPrefix_ = model.addDummyPrefix;
    tokenizer.unkId_ = 0;
    tokenizer.refreshModelTables();                   // UNKNOWN piece se unkId, CONTROL se bos/eos
    // model me UNKNOWN type ka piece hi nahi hai to "<unk>" naam dhoondo, warna id 0
    bool hasUnknownType = false;
    for (int type : tokenizer.types_) {
        if (type == static_cast<int>(PieceType::Unknown)) { hasUnknownType = true; break; }
    }
    if (!hasUnknownType) {
        const auto unk = tokenizer.index_.find("<unk>");
        tokenizer.unkId_ = (unk == tokenizer.index_.end()) ? 0 : unk->second;
    }
    return tokenizer;
}

BpeTokenizer BpeTokenizer::fromSentencePieceModel(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw AiError("BpeTokenizer::fromSentencePieceModel: file khuli nahi: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return fromSentencePieceBytes(buffer.str());
}

// ---- unigram Viterbi encoding (scores wale model ke liye) ----
Tokenized BpeTokenizer::encodeUnigram(const std::string& text) const
{
    Tokenized out;
    if (text.empty()) return out;                     // SentencePiece bhi khaali deta hai

    const std::string marker = spaceMarker();
    // normalise: space -> "▁", aur add_dummy_prefix ho to shuru me ek "▁"
    std::string normalized;
    if (addDummyPrefix_) normalized += marker;
    for (char c : text) {
        if (c == ' ') normalized += marker;
        else normalized += c;
    }

    const std::vector<std::string> cps = utf8Codepoints(normalized);
    const std::size_t n = cps.size();
    if (n == 0) return out;

    // sabse lamba piece kitne codepoints ka hai — usse aage dhoondhna bekaar hai
    std::size_t maxPieceLen = 1;
    for (const std::string& piece : vocab_) {
        const std::size_t len = utf8Codepoints(piece).size();
        if (len > maxPieceLen) maxPieceLen = len;
    }

    // unknown ka penalty: SentencePiece jaisa "sabse kam score - 10"
    double minScore = 0.0;
    bool haveScore = false;
    for (std::size_t i = 0; i < scores_.size(); ++i) {
        const int type = (types_.size() == vocab_.size()) ? types_[i]
                                                          : static_cast<int>(PieceType::Normal);
        if (type != static_cast<int>(PieceType::Normal) &&
            type != static_cast<int>(PieceType::UserDefined)) {
            continue;
        }
        if (!haveScore || static_cast<double>(scores_[i]) < minScore) {
            minScore = static_cast<double>(scores_[i]);
            haveScore = true;
        }
    }
    const double unkScore = minScore - 10.0;

    const double NEG = -1e30;
    std::vector<double> best(n + 1, NEG);
    std::vector<std::size_t> backStart(n + 1, 0);
    std::vector<int> backId(n + 1, -1);
    best[0] = 0.0;

    for (std::size_t i = 0; i < n; ++i) {
        if (best[i] <= NEG / 2.0) continue;

        // (a) vocab ke pieces jo yahan se match karte hain
        std::string candidate;
        for (std::size_t len = 1; len <= maxPieceLen && i + len <= n; ++len) {
            candidate += cps[i + len - 1];
            const auto it = index_.find(candidate);
            if (it == index_.end()) continue;
            const int id = it->second;
            if (id < 0 || static_cast<std::size_t>(id) >= scores_.size()) continue;
            const int type = (types_.size() == vocab_.size())
                                 ? types_[static_cast<std::size_t>(id)]
                                 : static_cast<int>(PieceType::Normal);
            if (type == static_cast<int>(PieceType::Control) ||
                type == static_cast<int>(PieceType::Unused) ||
                type == static_cast<int>(PieceType::Unknown) ||
                type == static_cast<int>(PieceType::Byte)) {
                continue;                             // ye text me segment nahi karte
            }
            const std::size_t j = i + len;
            const double score = best[i] + static_cast<double>(scores_[static_cast<std::size_t>(id)]);
            // zyada score jeeta; barabar par lamba piece jeeta (deterministic)
            const bool better = (score > best[j] + 1e-12) ||
                                (score > best[j] - 1e-12 &&
                                 (backId[j] < 0 || (j - backStart[j]) < len));
            if (better) {
                best[j] = score;
                backStart[j] = i;
                backId[j] = id;
            }
        }

        // (b) ek unknown codepoint
        {
            const std::size_t j = i + 1;
            const double score = best[i] + unkScore;
            if (score > best[j] + 1e-12) {
                best[j] = score;
                backStart[j] = i;
                backId[j] = unkId_;
            }
        }
    }

    // backtrack: (start, end) spans aur unke ids
    std::vector<std::pair<std::size_t, std::size_t>> spans;
    std::vector<int> ids;
    std::size_t pos = n;
    while (pos > 0) {
        std::size_t start = backStart[pos];
        int id = backId[pos];
        if (id < 0 || start >= pos) {                 // kabhi na ho, par safe raho
            start = pos - 1;
            id = unkId_;
        }
        spans.push_back({start, pos});
        ids.push_back(id);
        pos = start;
    }
    std::reverse(spans.begin(), spans.end());
    std::reverse(ids.begin(), ids.end());

    // byte-fallback: unknown codepoint ke saare bytes ke BYTE pieces maujood hon
    // to unhi ko use karo
    for (std::size_t k = 0; k < ids.size(); ++k) {
        const std::size_t start = spans[k].first;
        const std::size_t end = spans[k].second;
        if (ids[k] == unkId_ && end == start + 1) {
            const std::string& cp = cps[start];
            bool allBytes = !cp.empty();
            for (std::size_t b = 0; b < cp.size() && allBytes; ++b) {
                const unsigned char value = static_cast<unsigned char>(cp[b]);
                if (byteIds_[value] < 0) allBytes = false;
            }
            if (allBytes) {
                for (std::size_t b = 0; b < cp.size(); ++b) {
                    const int byteId = byteIds_[static_cast<unsigned char>(cp[b])];
                    out.ids.push_back(byteId);
                    out.tokens.push_back(token(byteId));
                }
                continue;
            }
        }
        out.ids.push_back(ids[k]);
        out.tokens.push_back(token(ids[k]));
    }
    return out;
}

} // namespace Ai
} // namespace nova
