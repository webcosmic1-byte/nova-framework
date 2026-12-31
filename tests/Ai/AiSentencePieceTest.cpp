// ============================================================
//  tests/Ai/AiSentencePieceTest.cpp — SentencePiece .model support
//
//  BpeTokenizer ka binary SentencePiece ModelProto (protobuf) support:
//  synthetic .model bytes haath se protobuf wire format me banate hain,
//  load karte hain, aur Viterbi encode / decode / unk / byte-fallback /
//  save-load round-trip sab offline check karte hain.
// ============================================================

#include <nova/Ai/Tokenizer.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace nova::Ai;

namespace {

// ---- chhote protobuf writer helpers (wire format haath se) ----

void putVarint(std::string& out, std::uint64_t value)
{
    while (true) {
        unsigned char byte = static_cast<unsigned char>(value & 0x7Fu);
        value >>= 7;
        if (value != 0) {
            out.push_back(static_cast<char>(byte | 0x80u));
        } else {
            out.push_back(static_cast<char>(byte));
            break;
        }
    }
}

std::string pbVarint(std::uint32_t field, std::uint64_t value)
{
    std::string out;
    putVarint(out, (static_cast<std::uint64_t>(field) << 3) | 0u);   // wire type 0
    putVarint(out, value);
    return out;
}

std::string pbString(std::uint32_t field, const std::string& text)
{
    std::string out;
    putVarint(out, (static_cast<std::uint64_t>(field) << 3) | 2u);   // wire type 2
    putVarint(out, text.size());
    out += text;
    return out;
}

std::string pbFloat(std::uint32_t field, float value)
{
    std::string out;
    putVarint(out, (static_cast<std::uint64_t>(field) << 3) | 5u);   // wire type 5
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<char>((bits >> (8 * i)) & 0xFFu));
    }
    return out;
}

// ek SentencePiece message: piece + score + type
std::string spPiece(const std::string& piece, float score, int type)
{
    std::string message;
    message += pbString(1, piece);
    message += pbFloat(2, score);
    message += pbVarint(3, static_cast<std::uint64_t>(type));
    return pbString(1, message);                                    // ModelProto field 1
}

std::string normalizerSpec(bool addDummyPrefix)
{
    std::string message;
    message += pbString(1, "nmt_nfkc");                             // field 1: name (ignored)
    message += pbVarint(3, addDummyPrefix ? 1u : 0u);               // field 3: add_dummy_prefix
    return pbString(3, message);                                    // ModelProto field 3
}

// ---- ek chhota synthetic .model ----
//  id  piece    type              score
//  0   <unk>    UNKNOWN(2)         0.0
//  1   <s>      CONTROL(3)         0.0
//  2   </s>     CONTROL(3)         0.0
//  3   ▁the     NORMAL(1)         -1.0
//  4   ▁cat     NORMAL(1)         -2.0
//  5   ▁        NORMAL(1)         -3.0
//  6   the      NORMAL(1)         -3.5
//  7   cat      NORMAL(1)         -4.0
//  8   <0x41>   BYTE(6)            0.0      ('A' ka byte fallback)
std::string buildModel(bool addDummyPrefix)
{
    std::string model;
    model += spPiece("<unk>", 0.0f, 2);
    model += spPiece("<s>", 0.0f, 3);
    model += spPiece("</s>", 0.0f, 3);
    model += spPiece("\xE2\x96\x81" "the", -1.0f, 1);
    model += spPiece("\xE2\x96\x81" "cat", -2.0f, 1);
    model += spPiece("\xE2\x96\x81", -3.0f, 1);
    model += spPiece("the", -3.5f, 1);
    model += spPiece("cat", -4.0f, 1);
    model += spPiece("<0x41>", 0.0f, 6);
    model += normalizerSpec(addDummyPrefix);
    return model;
}

} // namespace

NOVA_TEST_MAIN("nova::Ai::BpeTokenizer (SentencePiece .model)")
{
    const std::string modelBytes = buildModel(true);

    // ============================================================
    //  1. Model load + vocab info
    // ============================================================
    {
        BpeTokenizer tok = BpeTokenizer::fromSentencePieceBytes(modelBytes);
        NOVA_CHECK_TRUE(tok.hasModel());
        NOVA_CHECK_EQ(tok.vocabSize(), 9);
        NOVA_CHECK_EQ(tok.pieceCount(), 9);
        NOVA_CHECK_EQ(tok.unkId(), 0);
        NOVA_CHECK_EQ(tok.tokenId("<unk>"), 0);
        NOVA_CHECK_EQ(tok.bosId(), 1);
        NOVA_CHECK_EQ(tok.eosId(), 2);
        NOVA_CHECK_TRUE(tok.addDummyPrefix());
        NOVA_CHECK_EQ(tok.mergeCount(), 0);

        NOVA_CHECK_STR_EQ(tok.token(3), "\xE2\x96\x81" "the");
        NOVA_CHECK_STR_EQ(tok.token(8), "<0x41>");
        NOVA_CHECK_EQ(tok.pieceType(0), static_cast<int>(PieceType::Unknown));
        NOVA_CHECK_EQ(tok.pieceType(1), static_cast<int>(PieceType::Control));
        NOVA_CHECK_EQ(tok.pieceType(3), static_cast<int>(PieceType::Normal));
        NOVA_CHECK_EQ(tok.pieceType(8), static_cast<int>(PieceType::Byte));
        NOVA_CHECK_NEAR(tok.pieceScore(3), -1.0, 1e-6);
        NOVA_CHECK_NEAR(tok.pieceScore(7), -4.0, 1e-6);
        NOVA_CHECK_THROWS(tok.pieceScore(99));
        NOVA_CHECK_THROWS(tok.pieceType(-1));
    }

    // ============================================================
    //  2. Viterbi encode
    // ============================================================
    {
        BpeTokenizer tok = BpeTokenizer::fromSentencePieceBytes(modelBytes);

        // "the cat" -> normalise "▁the▁cat" -> best path: ▁the + ▁cat
        const Tokenized out = tok.encode("the cat");
        NOVA_CHECK_EQ(out.size(), std::size_t(2));
        NOVA_CHECK_EQ(out.ids.size(), out.tokens.size());
        NOVA_CHECK_EQ(out.ids[0], 3);
        NOVA_CHECK_EQ(out.ids[1], 4);
        NOVA_CHECK_STR_EQ(out.tokens[0], "\xE2\x96\x81" "the");
        NOVA_CHECK_STR_EQ(out.tokens[1], "\xE2\x96\x81" "cat");
        NOVA_CHECK_TRUE(tok.encodeIds("the cat") == out.ids);

        // wahi input dobara -> wahi ids (deterministic)
        NOVA_CHECK_TRUE(tok.encodeIds("the cat") == tok.encodeIds("the cat"));

        // do baar
        const Tokenized twice = tok.encode("the cat the cat");
        NOVA_CHECK_EQ(twice.size(), std::size_t(4));
        NOVA_CHECK_EQ(twice.ids[0], 3);
        NOVA_CHECK_EQ(twice.ids[1], 4);
        NOVA_CHECK_EQ(twice.ids[2], 3);
        NOVA_CHECK_EQ(twice.ids[3], 4);

        // khaali input -> khaali output (SentencePiece jaisa)
        NOVA_CHECK_TRUE(tok.encode("").empty());

        // scores ke hisaab se tootna: "the" akela "▁the" + ... se better hai
        // (dummy prefix ke saath "the" -> "▁the" = id 3)
        const std::vector<int> single = tok.encodeIds("the");
        NOVA_CHECK_EQ(single.size(), std::size_t(1));
        NOVA_CHECK_EQ(single[0], 3);
    }

    // ============================================================
    //  3. decode
    // ============================================================
    {
        BpeTokenizer tok = BpeTokenizer::fromSentencePieceBytes(modelBytes);

        NOVA_CHECK_STR_EQ(tok.decode({3, 4}), "the cat");
        NOVA_CHECK_STR_EQ(tok.decode({3, 5, 7}), "the cat");   // ▁the + ▁ + cat
        NOVA_CHECK_STR_EQ(tok.decode(tok.encodeIds("the cat the cat")), "the cat the cat");

        // CONTROL pieces text me nahi aate
        NOVA_CHECK_STR_EQ(tok.decode({1, 3, 4, 2}), "the cat");
        // <s> akela -> khaali
        NOVA_CHECK_STR_EQ(tok.decode({1}), "");

        // bahar wala id -> AiError
        NOVA_CHECK_THROWS(tok.decode({99}));
    }

    // ============================================================
    //  4. unknown handling + byte fallback
    // ============================================================
    {
        BpeTokenizer tok = BpeTokenizer::fromSentencePieceBytes(modelBytes);

        // "dog" ke koi pieces nahi -> ▁the + ▁ + unk + unk + unk
        const Tokenized unknown = tok.encode("the dog");
        NOVA_CHECK_EQ(unknown.size(), std::size_t(5));
        NOVA_CHECK_EQ(unknown.ids[0], 3);
        NOVA_CHECK_EQ(unknown.ids[1], 5);
        NOVA_CHECK_EQ(unknown.ids[2], tok.unkId());
        NOVA_CHECK_EQ(unknown.ids[3], tok.unkId());
        NOVA_CHECK_EQ(unknown.ids[4], tok.unkId());
        NOVA_CHECK_STR_EQ(unknown.tokens[2], "<unk>");

        // poora hi unknown text
        const Tokenized junk = tok.encode("zzz");
        NOVA_CHECK_EQ(junk.size(), std::size_t(4));           // ▁ + z + z + z
        NOVA_CHECK_EQ(junk.ids[0], 5);
        NOVA_CHECK_EQ(junk.ids[1], tok.unkId());

        // 'A' ka BYTE piece hai -> unk ki jagah <0x41>
        const Tokenized withByte = tok.encode("the A");
        NOVA_CHECK_EQ(withByte.size(), std::size_t(3));
        NOVA_CHECK_EQ(withByte.ids[0], 3);
        NOVA_CHECK_EQ(withByte.ids[1], 5);
        NOVA_CHECK_EQ(withByte.ids[2], 8);
        NOVA_CHECK_STR_EQ(withByte.tokens[2], "<0x41>");
        // byte piece wapas 'A' banta hai
        NOVA_CHECK_STR_EQ(tok.decode(withByte.ids), "the A");
    }

    // ============================================================
    //  5. add_dummy_prefix = false
    // ============================================================
    {
        const std::string noPrefix = buildModel(false);
        BpeTokenizer tok = BpeTokenizer::fromSentencePieceBytes(noPrefix);
        NOVA_CHECK_FALSE(tok.addDummyPrefix());
        NOVA_CHECK_EQ(tok.vocabSize(), 9);

        // prefix nahi -> "the" seedha piece "the" (id 6) hai
        const std::vector<int> ids = tok.encodeIds("the");
        NOVA_CHECK_EQ(ids.size(), std::size_t(1));
        NOVA_CHECK_EQ(ids[0], 6);
        NOVA_CHECK_STR_EQ(tok.decode(ids), "the");

        // space phir bhi ▁ banta hai -> "the cat" = the + ▁cat
        const Tokenized out = tok.encode("the cat");
        NOVA_CHECK_EQ(out.size(), std::size_t(2));
        NOVA_CHECK_EQ(out.ids[0], 6);
        NOVA_CHECK_EQ(out.ids[1], 4);
        NOVA_CHECK_STR_EQ(tok.decode(out.ids), "the cat");

        // runtime par bhi toggle ho jaata hai
        tok.setAddDummyPrefix(true);
        NOVA_CHECK_TRUE(tok.addDummyPrefix());
        NOVA_CHECK_EQ(tok.encodeIds("the")[0], 3);
    }

    // ============================================================
    //  6. malformed input -> AiError
    // ============================================================
    {
        NOVA_CHECK_THROWS(BpeTokenizer::fromSentencePieceBytes(""));
        // valid varint tag nahi
        NOVA_CHECK_THROWS(BpeTokenizer::fromSentencePieceBytes(std::string("\xFF\xFF\xFF", 3)));
        // length-delimited field me itne bytes hi nahi hain
        NOVA_CHECK_THROWS(BpeTokenizer::fromSentencePieceBytes(std::string("\x0A\x10""abc", 5)));
        // beech se kata hua model
        NOVA_CHECK_THROWS(
            BpeTokenizer::fromSentencePieceBytes(modelBytes.substr(0, modelBytes.size() / 2)));
        // aakhir se ek byte kam
        NOVA_CHECK_THROWS(
            BpeTokenizer::fromSentencePieceBytes(modelBytes.substr(0, modelBytes.size() - 1)));
        // wire type galat (score ke liye varint)
        {
            std::string bad;
            std::string piece;
            piece += pbString(1, "x");
            piece += pbVarint(2, 1);                       // score varint -> galat wire type
            bad += pbString(1, piece);
            NOVA_CHECK_THROWS(BpeTokenizer::fromSentencePieceBytes(bad));
        }
        // model me ek bhi piece nahi
        NOVA_CHECK_THROWS(BpeTokenizer::fromSentencePieceBytes(normalizerSpec(true)));
        // khaali piece string
        {
            std::string bad;
            std::string piece;
            piece += pbString(1, "");
            bad += pbString(1, piece);
            NOVA_CHECK_THROWS(BpeTokenizer::fromSentencePieceBytes(bad));
        }
        // file hi nahi hai
        NOVA_CHECK_THROWS(BpeTokenizer::fromSentencePieceModel("/scratch/nova/definitely-not-here.model"));
    }

    // ============================================================
    //  7. save / load + JSON round-trip
    // ============================================================
    {
        BpeTokenizer tok = BpeTokenizer::fromSentencePieceBytes(modelBytes);
        const std::vector<int> before = tok.encodeIds("the cat");

        // JSON me scores/types bhi aate hain
        const std::string json = tok.toJson();
        NOVA_CHECK_TRUE(json.find("scores") != std::string::npos);
        NOVA_CHECK_TRUE(json.find("sentencepiece") != std::string::npos);

        BpeTokenizer fromJson = BpeTokenizer::fromJson(json);
        NOVA_CHECK_EQ(fromJson.vocabSize(), tok.vocabSize());
        NOVA_CHECK_EQ(fromJson.unkId(), tok.unkId());
        NOVA_CHECK_EQ(fromJson.bosId(), tok.bosId());
        NOVA_CHECK_EQ(fromJson.eosId(), tok.eosId());
        NOVA_CHECK_TRUE(fromJson.hasModel());
        NOVA_CHECK_TRUE(fromJson.addDummyPrefix());
        NOVA_CHECK_EQ(fromJson.pieceType(8), static_cast<int>(PieceType::Byte));
        NOVA_CHECK_NEAR(fromJson.pieceScore(4), -2.0, 1e-6);
        NOVA_CHECK_TRUE(fromJson.encodeIds("the cat") == before);
        NOVA_CHECK_STR_EQ(fromJson.decode(fromJson.encodeIds("the cat")), "the cat");
        // byte fallback bhi load ke baad chalta hai
        NOVA_CHECK_EQ(fromJson.encodeIds("the A")[2], 8);

        // file save / load
        const std::string path = nova::TempFile::uniquePath("nova-spm");
        tok.save(path);
        BpeTokenizer loaded = BpeTokenizer::load(path);
        NOVA_CHECK_EQ(loaded.vocabSize(), tok.vocabSize());
        NOVA_CHECK_EQ(loaded.unkId(), tok.unkId());
        NOVA_CHECK_TRUE(loaded.encodeIds("the cat the cat") == tok.encodeIds("the cat the cat"));
        NOVA_CHECK_STR_EQ(loaded.decode(loaded.encodeIds("the cat")), "the cat");
        std::remove(path.c_str());

        // .model file se seedha load
        const std::string modelPath = nova::TempFile::uniquePath("nova-spm-model");
        {
            std::FILE* file = std::fopen(modelPath.c_str(), "wb");
            NOVA_CHECK_TRUE(file != nullptr);
            if (file != nullptr) {
                std::fwrite(modelBytes.data(), 1, modelBytes.size(), file);
                std::fclose(file);
            }
        }
        BpeTokenizer fromFile = BpeTokenizer::fromSentencePieceModel(modelPath);
        NOVA_CHECK_EQ(fromFile.vocabSize(), 9);
        NOVA_CHECK_TRUE(fromFile.encodeIds("the cat") == before);
        std::remove(modelPath.c_str());
    }
}
NOVA_TEST_END();
