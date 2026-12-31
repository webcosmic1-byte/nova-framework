#pragma once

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
//  Binary .model (protobuf) parse nahi hota — wo optional hai, docs me
//  likha hai. Jo bhi token vocab me hai wo encode/decode ho jaata hai.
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

private:
    std::vector<std::string> vocab_;
    std::unordered_map<std::string, int> index_;
    std::vector<std::pair<std::string, std::string>> merges_;
    std::map<std::pair<std::string, std::string>, int> ranks_;   // pair -> merge rank
    int unkId_ = 0;

    void addToken(const std::string& token);               // duplicate ho to skip
    std::vector<std::string> bpeWord(const std::string& word) const;
};

// ---- chhote helpers (test aur internal dono use karte hain) ----
std::vector<std::string> utf8Codepoints(const std::string& text);
std::vector<std::string> splitIntoWords(const std::string& text);   // "▁"-prefixed pieces

} // namespace Ai
} // namespace nova
