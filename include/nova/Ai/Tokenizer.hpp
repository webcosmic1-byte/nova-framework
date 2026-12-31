#pragma once

#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nova/Ai/AiError.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  Tokenized — tokenizer ka output
//
//  ids    : vocab ke integer ids (model ko yahi jaate hain)
//  tokens : wahi cheez string form me (debug / display ke liye)
// ============================================================
// ============================================================
//  PieceType — SentencePiece ke protobuf enum ke barabar
//  (ModelProto.SentencePiece.type ka field 3)
// ============================================================
enum class PieceType : int {
    Normal = 1,        // aam text piece
    Unknown = 2,       // <unk>
    Control = 3,       // <s>, </s> — text me nahi aate
    UserDefined = 4,   // user ne diye hue (kabhi merge nahi hote)
    Unused = 5,        // use nahi hota
    Byte = 6           // byte-fallback piece "<0x41>" jaisa
};

struct Tokenized {
    std::vector<int> ids;
    std::vector<std::string> tokens;

    std::size_t size() const { return ids.size(); }
    bool empty() const { return ids.empty(); }
};

// ============================================================
//  nova::Ai::BpeTokenizer — byte-pair encoding tokenizer
//
//  SentencePiece jaisa simple scheme:
//    - space ko "▁" (U+2581) marker bana dete hain
//    - har word pehle codepoints me tootta hai
//    - training me sabse frequent adjacent pair ko merge karte jaate hain
//      (merge rank = jis order me merge hua)
//    - encode me har word ke andar sabse kam rank wala pair pehle merge hota hai
//
//  Usage:
//      nova::Ai::BpeTokenizer tok;
//      tok.train("the cat sat on the mat ...", 120);   // corpus se vocab banao
//      auto out = tok.encode("the cat");
//      auto text = tok.decode(out.ids);                 // wapas string
//      tok.save("bpe.json");
//      auto tok2 = nova::Ai::BpeTokenizer::load("bpe.json");
//
//  Vocab file (SentencePiece ka TEXT .vocab format):
//      BpeTokenizer::fromVocabFile("spm.vocab");
//
//  Binary SentencePiece .model (protobuf ModelProto) bhi padh sakte hain:
//      auto tok = nova::Ai::BpeTokenizer::fromSentencePieceModel("spm.model");
//  Aise model me har piece ka score hota hai, isliye encode me
//  unigram-style Viterbi segmentation hoti hai (sabse zyada score wala
//  tootd). Details: docs/ai-tokenizer.md
// ============================================================
class BpeTokenizer {
public:
    BpeTokenizer() = default;

    // ---- special marker ----
    static const std::string& spaceMarker();               // "▁" (U+2581)

    // ---- training ----
    // corpus: plain text. vocabSize: total vocab (special tokens included).
    void train(const std::string& corpus, std::size_t vocabSize = 300);

    // ---- encode / decode ----
    Tokenized encode(const std::string& text) const;
    std::vector<int> encodeIds(const std::string& text) const;
    std::string decode(const std::vector<int>& ids) const;

    // ---- vocab ----
    std::size_t vocabSize() const { return vocab_.size(); }
    std::size_t mergeCount() const { return merges_.size(); }
    int tokenId(const std::string& token) const;           // -1 = nahi hai
    std::string token(int id) const;                       // id bahar ho to AiError
    bool hasToken(const std::string& token) const;
    void addSpecial(const std::string& token);             // vocab me daalo (id = size)
    void clear();

    int unkId() const { return unkId_; }
    void setUnkId(int id);                                 // vocab me maujood hona chahiye

    // ---- persistence ----
    std::string toJson() const;
    static BpeTokenizer fromJson(const std::string& text);
    void save(const std::string& path) const;
    static BpeTokenizer load(const std::string& path);

    // SentencePiece ka TEXT .vocab file: "piece<TAB>score" (id = line number)
    // ya "piece<TAB>id" (doosra column integer ho to id maan lete hain).
    static BpeTokenizer fromVocabFile(const std::string& path);
    static BpeTokenizer fromVocabText(const std::string& text);

    // ---- SentencePiece ka BINARY .model (protobuf ModelProto) ----
    // File se padho / bytes se padho. Galat ya kata hua input -> AiError.
    static BpeTokenizer fromSentencePieceModel(const std::string& path);
    static BpeTokenizer fromSentencePieceBytes(const std::string& bytes);

    // ---- model ke baare me info ----
    bool hasModel() const { return !scores_.empty(); }      // scores wala model load hua hai?
    int pieceCount() const { return static_cast<int>(vocab_.size()); }
    int bosId() const { return bosId_; }                    // CONTROL "<s>" mila to id, warna -1
    int eosId() const { return eosId_; }                    // CONTROL "</s>" mila to id, warna -1
    int pieceType(int id) const;                            // PieceType ka int
    float pieceScore(int id) const;                         // score (model na ho to 0)
    bool addDummyPrefix() const { return addDummyPrefix_; }
    void setAddDummyPrefix(bool value) { addDummyPrefix_ = value; }

private:
    std::vector<std::string> vocab_;
    std::unordered_map<std::string, int> index_;
    std::vector<std::pair<std::string, std::string>> merges_;
    std::map<std::pair<std::string, std::string>, int> ranks_;   // pair -> merge rank
    int unkId_ = 0;

    // SentencePiece model se aaya data (khaali scores_ = plain BPE tokenizer)
    std::vector<float> scores_;                            // per id score
    std::vector<int> types_;                               // per id PieceType
    std::array<int, 256> byteIds_ = [] {
        std::array<int, 256> ids;
        ids.fill(-1);
        return ids;
    }();                                                   // byte value -> piece id
    bool addDummyPrefix_ = true;
    int bosId_ = -1;
    int eosId_ = -1;

    void addToken(const std::string& token);               // duplicate ho to skip
    std::vector<std::string> bpeWord(const std::string& word) const;
    Tokenized encodeUnigram(const std::string& text) const;  // scores wala Viterbi
    void refreshModelTables();                              // byteIds_/bos/eos dobara banao
};

// ---- chhote helpers (test aur internal dono use karte hain) ----
std::vector<std::string> utf8Codepoints(const std::string& text);
std::vector<std::string> splitIntoWords(const std::string& text);   // "▁"-prefixed pieces

} // namespace Ai
} // namespace nova
