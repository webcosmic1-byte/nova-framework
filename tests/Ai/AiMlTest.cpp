// ============================================================
//  tests/Ai/AiMlTest.cpp — Section F part 2: local AI / ML layer
//
//  Tensor, matrix ops, BPE tokenizer, vector store, embedding store
//  + RAG helpers, dataset loader, chhota neural net, ONNX wrapper.
//  Sab offline chalta hai — koi network, koi model file nahi.
// ============================================================

#include <nova/Ai/Dataset.hpp>
#include <nova/Ai/Matrix.hpp>
#include <nova/Ai/NeuralNet.hpp>
#include <nova/Ai/OnnxRuntime.hpp>
#include <nova/Ai/Rag.hpp>
#include <nova/Ai/Tensor.hpp>
#include <nova/Ai/Tokenizer.hpp>
#include <nova/Ai/VectorStore.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace nova::Ai;

namespace {

// "a".."z" + keyword counts wala ek chhota deterministic embedder
// (dims: nova, framework, http, ai)
std::vector<double> keywordEmbedder(const std::string& text)
{
    const std::vector<std::string> keys = {"nova", "framework", "http", "ai"};
    std::vector<double> vec(keys.size(), 0.0);
    std::string lower;
    for (char c : text) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (std::size_t i = 0; i < keys.size(); ++i) {
        std::size_t pos = 0;
        while ((pos = lower.find(keys[i], pos)) != std::string::npos) {
            vec[i] += 1.0;
            pos += keys[i].size();
        }
    }
    return vec;
}

} // namespace

NOVA_TEST_MAIN("AiMlTest")
{
    // ============================================================
    //  1. Tensor
    // ============================================================
    {
        Tensor t({2, 3}, 0.0);
        NOVA_CHECK_EQ(t.rank(), 2);
        NOVA_CHECK_EQ(t.size(), 6);
        NOVA_CHECK_EQ(t.dim(0), 2);
        NOVA_CHECK_EQ(t.dim(1), 3);
        NOVA_CHECK_EQ(t.strides().size(), 2);
        NOVA_CHECK_EQ(t.strides()[0], 3);
        NOVA_CHECK_EQ(t.strides()[1], 1);

        t(0, 1) = 5.0;
        t.at({1, 2}) = 7.0;
        NOVA_CHECK_NEAR(t.at({0, 1}), 5.0, 1e-12);
        NOVA_CHECK_NEAR(t(1, 2), 7.0, 1e-12);
        NOVA_CHECK_NEAR(t.at(1), 5.0, 1e-12);          // flat index

        // ---- factories ----
        Tensor z = Tensor::zeros({3, 2});
        NOVA_CHECK_NEAR(z.sum(), 0.0, 1e-12);
        Tensor o = Tensor::ones({2, 2});
        NOVA_CHECK_NEAR(o.sum(), 4.0, 1e-12);
        Tensor f = Tensor::full({2, 2}, 3.5);
        NOVA_CHECK_NEAR(f.mean(), 3.5, 1e-12);

        Tensor a = Tensor::arange(5);
        NOVA_CHECK_EQ(a.size(), 5);
        NOVA_CHECK_NEAR(a(0), 0.0, 1e-12);
        NOVA_CHECK_NEAR(a(4), 4.0, 1e-12);
        NOVA_CHECK_NEAR(a.sum(), 10.0, 1e-12);
        NOVA_CHECK_NEAR(a.mean(), 2.0, 1e-12);
        NOVA_CHECK_NEAR(a.max(), 4.0, 1e-12);
        NOVA_CHECK_NEAR(a.min(), 0.0, 1e-12);

        Tensor r1 = Tensor::random({4, 4}, -1.0, 1.0, 123);
        Tensor r2 = Tensor::random({4, 4}, -1.0, 1.0, 123);
        NOVA_CHECK_TRUE(r1.allClose(r2, 0.0));          // seed same -> same values
        NOVA_CHECK_GE(r1.max(), r1.min());
        NOVA_CHECK_LE(r1.max(), 1.0);

        NOVA_CHECK_NEAR(Tensor::scalar(9.0).item(), 9.0, 1e-12);

        // ---- reshape ----
        Tensor m = Tensor::fromData({2, 3}, {1, 2, 3, 4, 5, 6});
        Tensor reshaped = m;
        reshaped.reshape({3, 2});
        NOVA_CHECK_EQ(reshaped.dim(0), 3);
        NOVA_CHECK_EQ(reshaped.dim(1), 2);
        NOVA_CHECK_NEAR(reshaped(1, 1), 4.0, 1e-12);
        NOVA_CHECK_THROWS(m.reshape({4, 4}));           // size match nahi

        // ---- transpose ----
        Tensor sq = Tensor::fromData({2, 2}, {1, 2, 3, 4});
        Tensor tr = sq.transpose();
        NOVA_CHECK_EQ(tr.dim(0), 2);
        NOVA_CHECK_NEAR(tr(0, 1), 3.0, 1e-12);
        NOVA_CHECK_NEAR(tr(1, 0), 2.0, 1e-12);

        // 3-D par bhi axes ulte
        Tensor cube = Tensor::arange(24);
        cube.reshape({2, 3, 4});
        Tensor flipped = cube.transpose();
        NOVA_CHECK_EQ(flipped.dim(0), 4);
        NOVA_CHECK_EQ(flipped.dim(1), 3);
        NOVA_CHECK_EQ(flipped.dim(2), 2);

        // ---- slice ----
        Tensor s0 = m.slice(0, 0, 1);                   // pehli row
        NOVA_CHECK_EQ(s0.dim(0), 1);
        NOVA_CHECK_EQ(s0.dim(1), 3);
        NOVA_CHECK_NEAR(s0(0, 2), 3.0, 1e-12);
        Tensor s1 = m.slice(1, 1, 3);                   // doosre column se
        NOVA_CHECK_NEAR(s1(0, 0), 2.0, 1e-12);
        NOVA_CHECK_NEAR(s1(1, 1), 6.0, 1e-12);
        NOVA_CHECK_THROWS(m.slice(0, 0, 5));            // range bahar

        // ---- elementwise arithmetic ----
        Tensor p = Tensor::fromData({2, 2}, {1, 2, 3, 4});
        Tensor q = Tensor::fromData({2, 2}, {10, 20, 30, 40});
        NOVA_CHECK_NEAR((p + q)(1, 1), 44.0, 1e-12);
        NOVA_CHECK_NEAR((q - p)(0, 1), 18.0, 1e-12);
        NOVA_CHECK_NEAR((p * q)(1, 0), 90.0, 1e-12);
        NOVA_CHECK_NEAR((q / p)(0, 1), 10.0, 1e-12);

        // ---- scalar ops ----
        NOVA_CHECK_NEAR((p + 1.0)(0, 0), 2.0, 1e-12);
        NOVA_CHECK_NEAR((p * 2.0)(1, 1), 8.0, 1e-12);
        NOVA_CHECK_NEAR((p - 1.0).sum(), 6.0, 1e-12);
        NOVA_CHECK_NEAR((-p)(0, 0), -1.0, 1e-12);
        Tensor inplace = p;
        inplace += 1.0;
        NOVA_CHECK_NEAR(inplace(0, 0), 2.0, 1e-12);

        // ---- broadcasting ----
        Tensor rowBias = Tensor::fromData({3}, {0.5, 1.5, 2.5});
        Tensor bcast = m + rowBias;                     // {2,3} + {3}
        NOVA_CHECK_EQ(bcast.dim(0), 2);
        NOVA_CHECK_NEAR(bcast(0, 0), 1.5, 1e-12);
        NOVA_CHECK_NEAR(bcast(1, 2), 8.5, 1e-12);

        Tensor colBias = Tensor::fromData({2, 1}, {10.0, 20.0});
        Tensor bcast2 = Tensor::ones({2, 3}) + colBias; // {2,3} + {2,1}
        NOVA_CHECK_NEAR(bcast2(0, 0), 11.0, 1e-12);
        NOVA_CHECK_NEAR(bcast2(1, 2), 21.0, 1e-12);
        NOVA_CHECK_THROWS(Tensor::ones({2, 3}) + Tensor::ones({2}));   // broadcast nahi ho sakta

        // ---- reduce ----
        NOVA_CHECK_NEAR(m.sum(), 21.0, 1e-12);
        NOVA_CHECK_NEAR(m.mean(), 3.5, 1e-12);
        NOVA_CHECK_NEAR(m.max(), 6.0, 1e-12);
        NOVA_CHECK_NEAR(m.min(), 1.0, 1e-12);

        Tensor colSum = m.sum(0);                       // {2,3} -> {3}
        NOVA_CHECK_EQ(colSum.size(), 3);
        NOVA_CHECK_NEAR(colSum(0), 5.0, 1e-12);
        NOVA_CHECK_NEAR(colSum(1), 7.0, 1e-12);
        NOVA_CHECK_NEAR(colSum(2), 9.0, 1e-12);

        Tensor rowSum = m.sum(1);                       // {2,3} -> {2}
        NOVA_CHECK_EQ(rowSum.size(), 2);
        NOVA_CHECK_NEAR(rowSum(0), 6.0, 1e-12);
        NOVA_CHECK_NEAR(rowSum(1), 15.0, 1e-12);

        Tensor rowMean = m.mean(1);
        NOVA_CHECK_NEAR(rowMean(0), 2.0, 1e-12);
        NOVA_CHECK_NEAR(rowMean(1), 5.0, 1e-12);

        Tensor colMax = m.max(0);
        NOVA_CHECK_NEAR(colMax(0), 4.0, 1e-12);
        Tensor colMin = m.min(0);
        NOVA_CHECK_NEAR(colMin(0), 1.0, 1e-12);

        // ---- printing ----
        NOVA_CHECK_TRUE(m.toString().find("2x3") != std::string::npos);
        NOVA_CHECK_TRUE(m.toString().find("1") != std::string::npos);

        // ---- galtiyan ----
        NOVA_CHECK_THROWS(m.at({5, 0}));
        NOVA_CHECK_THROWS(m.at({0}));                   // index length rank se match nahi
        NOVA_CHECK_THROWS(Tensor::fromData({2, 2}, {1, 2, 3}));
        NOVA_CHECK_THROWS(Tensor({2, 2}).item());       // size 4, item nahi
    }

    // ============================================================
    //  2. Matrix ops
    // ============================================================
    {
        Tensor a = Tensor::fromData({2, 2}, {1, 2, 3, 4});
        Tensor b = Tensor::fromData({2, 2}, {5, 6, 7, 8});
        Tensor c = Matrix::matmul(a, b);
        NOVA_CHECK_EQ(c.dim(0), 2);
        NOVA_CHECK_NEAR(c(0, 0), 19.0, 1e-12);
        NOVA_CHECK_NEAR(c(0, 1), 22.0, 1e-12);
        NOVA_CHECK_NEAR(c(1, 0), 43.0, 1e-12);
        NOVA_CHECK_NEAR(c(1, 1), 50.0, 1e-12);

        // dimension mismatch -> AiError
        NOVA_CHECK_THROWS(Matrix::matmul(Tensor::ones({2, 3}), Tensor::ones({2, 3})));

        // 1-D bhi chalte hain
        Tensor vec = Tensor::fromData({2}, {1, 1});
        Tensor mv = Matrix::matmul(a, vec);             // (2,2)x(2) -> (2)
        NOVA_CHECK_EQ(mv.size(), 2);
        NOVA_CHECK_NEAR(mv(0), 3.0, 1e-12);
        NOVA_CHECK_NEAR(mv(1), 7.0, 1e-12);

        // identity
        Tensor id = Matrix::identity(3);
        NOVA_CHECK_NEAR(id(0, 0), 1.0, 1e-12);
        NOVA_CHECK_NEAR(id(0, 1), 0.0, 1e-12);
        Tensor t3 = Tensor::random({3, 3}, -1.0, 1.0, 7);
        NOVA_CHECK_TRUE(Matrix::matmul(id, t3).allClose(t3, 1e-12));

        // transpose
        Tensor at = Matrix::transpose(a);
        NOVA_CHECK_NEAR(at(0, 1), 3.0, 1e-12);
        NOVA_CHECK_NEAR(at(1, 0), 2.0, 1e-12);

        // softmax: sum 1, aur bade logits par bhi stable
        Tensor logits = Tensor::fromData({3}, {1.0, 2.0, 3.0});
        Tensor probs = Matrix::softmax(logits);
        NOVA_CHECK_NEAR(probs.sum(), 1.0, 1e-12);
        NOVA_CHECK_NEAR(probs(2), std::exp(3.0) / (std::exp(1.0) + std::exp(2.0) + std::exp(3.0)),
                        1e-12);
        NOVA_CHECK_GT(probs(2), probs(1));

        Tensor big = Tensor::fromData({3}, {1000.0, 1001.0, 1002.0});
        Tensor bigProbs = Matrix::softmax(big);
        NOVA_CHECK_TRUE(std::isfinite(bigProbs.sum()));
        NOVA_CHECK_NEAR(bigProbs.sum(), 1.0, 1e-12);

        // 2-D softmax last axis par
        Tensor logits2 = Tensor::fromData({2, 2}, {1.0, 1.0, 2.0, 0.0});
        Tensor probs2 = Matrix::softmax(logits2);
        NOVA_CHECK_NEAR(probs2(0, 0), 0.5, 1e-12);
        NOVA_CHECK_NEAR(probs2(0, 1), 0.5, 1e-12);
        NOVA_CHECK_NEAR(probs2(1, 0) + probs2(1, 1), 1.0, 1e-12);
        NOVA_CHECK_GT(probs2(1, 0), probs2(1, 1));

        // argmax
        NOVA_CHECK_EQ(Matrix::argmax(Tensor::fromData({3}, {0.1, 0.9, 0.2})), 1);
        Tensor rows = Tensor::fromData({2, 3}, {1, 5, 3, 9, 2, 0});
        std::vector<std::size_t> am = Matrix::argmax(rows, 1);
        NOVA_CHECK_EQ(am.size(), 2);
        NOVA_CHECK_EQ(am[0], 1);
        NOVA_CHECK_EQ(am[1], 0);

        // dot / norm
        NOVA_CHECK_NEAR(Matrix::dot(Tensor::fromData({3}, {1, 2, 3}),
                                    Tensor::fromData({3}, {4, 5, 6})),
                        32.0, 1e-12);
        NOVA_CHECK_NEAR(Matrix::norm(Tensor::fromData({2}, {3, 4})), 5.0, 1e-12);
        NOVA_CHECK_THROWS(Matrix::dot(Tensor::ones({2}), Tensor::ones({3})));

        // inverse
        Tensor m2 = Tensor::fromData({2, 2}, {4, 7, 2, 6});
        Tensor inv = Matrix::inverse(m2);
        NOVA_CHECK_NEAR(inv(0, 0), 0.6, 1e-9);
        NOVA_CHECK_NEAR(inv(0, 1), -0.7, 1e-9);
        NOVA_CHECK_NEAR(inv(1, 0), -0.2, 1e-9);
        NOVA_CHECK_NEAR(inv(1, 1), 0.4, 1e-9);
        NOVA_CHECK_TRUE(Matrix::matmul(m2, inv).allClose(Matrix::identity(2), 1e-9));
        NOVA_CHECK_THROWS(Matrix::inverse(Tensor::fromData({2, 2}, {1, 2, 2, 4})));   // singular

        // solve: 2x + y = 5, x + 3y = 10  ->  x = 1, y = 3
        Tensor A = Tensor::fromData({2, 2}, {2, 1, 1, 3});
        Tensor rhs = Tensor::fromData({2}, {5, 10});
        Tensor x = Matrix::solve(A, rhs);
        NOVA_CHECK_NEAR(x(0), 1.0, 1e-9);
        NOVA_CHECK_NEAR(x(1), 3.0, 1e-9);
        NOVA_CHECK_THROWS(Matrix::solve(Tensor::fromData({2, 2}, {1, 1, 1, 1}), rhs));
    }

    // ============================================================
    //  3. BPE tokenizer
    // ============================================================
    {
        const std::string corpus =
            "the cat sat on the mat. the cat sat on the mat. the cat sat on the mat. "
            "the cat sat on the mat. the cat sat on the mat. the cat sat on the mat.";

        BpeTokenizer tok;
        tok.train(corpus, 80);
        NOVA_CHECK_GT(tok.vocabSize(), 10);
        NOVA_CHECK_GT(tok.mergeCount(), 0);
        NOVA_CHECK_TRUE(tok.hasToken("t"));            // base characters vocab me hain
        NOVA_CHECK_EQ(tok.tokenId("<unk>"), tok.unkId());
        NOVA_CHECK_EQ(tok.tokenId("bilkul-nahi-hai"), -1);

        Tokenized out = tok.encode("the cat sat");
        NOVA_CHECK_GT(out.size(), 0);
        NOVA_CHECK_EQ(out.tokens.size(), out.ids.size());
        // merges ke baad characters se kam tokens hone chahiye
        NOVA_CHECK_LT(out.size(), std::string("the cat sat").size());
        NOVA_CHECK_STR_EQ(tok.decode(out.ids), "the cat sat");

        // ek hi word dobara encode karo -> wahi ids
        NOVA_CHECK_TRUE(tok.encodeIds("the cat") == tok.encodeIds("the cat"));

        // unknown token handling: corpus me nahi hai 'z'
        Tokenized unknown = tok.encode("zzz");
        NOVA_CHECK_GT(unknown.size(), 0);
        NOVA_CHECK_EQ(unknown.ids[0], tok.unkId());

        // vocab JSON round-trip
        const std::string json = tok.toJson();
        NOVA_CHECK_TRUE(json.find("bpe") != std::string::npos);
        BpeTokenizer again = BpeTokenizer::fromJson(json);
        NOVA_CHECK_EQ(again.vocabSize(), tok.vocabSize());
        NOVA_CHECK_EQ(again.mergeCount(), tok.mergeCount());
        NOVA_CHECK_TRUE(again.encodeIds("the cat sat") == out.ids);

        // file save / load
        const std::string path = nova::TempFile::uniquePath("nova-bpe");
        tok.save(path);
        BpeTokenizer loaded = BpeTokenizer::load(path);
        NOVA_CHECK_EQ(loaded.vocabSize(), tok.vocabSize());
        NOVA_CHECK_STR_EQ(loaded.decode(loaded.encodeIds("the mat")), "the mat");
        std::remove(path.c_str());

        // ---- SentencePiece jaisa TEXT .vocab (score column, id = line number) ----
        const std::string vocabText = "▁the\t-1.5\ncat\t-2.0\n▁cat\t-2.5\n<unk>\t0\n";
        BpeTokenizer spm = BpeTokenizer::fromVocabText(vocabText);
        NOVA_CHECK_EQ(spm.vocabSize(), 4);
        NOVA_CHECK_EQ(spm.tokenId("▁the"), 0);
        NOVA_CHECK_EQ(spm.tokenId("cat"), 1);
        NOVA_CHECK_EQ(spm.tokenId("▁cat"), 2);
        NOVA_CHECK_EQ(spm.unkId(), 3);
        NOVA_CHECK_STR_EQ(spm.token(0), "▁the");
        NOVA_CHECK_STR_EQ(spm.decode({0, 2}), "the cat");
        // merge table nahi hai -> char level, jo vocab me hai wo hi
        NOVA_CHECK_STR_EQ(spm.decode(spm.encodeIds("cat")), "cat");
        NOVA_CHECK_THROWS(spm.token(99));

        // id column wala format
        BpeTokenizer idVocab = BpeTokenizer::fromVocabText("hello\t0\nworld\t1\n");
        NOVA_CHECK_EQ(idVocab.tokenId("hello"), 0);
        NOVA_CHECK_EQ(idVocab.tokenId("world"), 1);

        // khaali vocab par encode -> AiError
        BpeTokenizer empty;
        NOVA_CHECK_THROWS(empty.encode("kuch"));
        NOVA_CHECK_THROWS(tok.train("", 10));
        NOVA_CHECK_THROWS(tok.setUnkId(9999));
    }

    // ============================================================
    //  4. Vector store
    // ============================================================
    {
        VectorStore store;
        NOVA_CHECK_TRUE(store.empty());
        store.add("v1", {1.0, 0.0, 0.0}, {{"tag", "x"}});
        store.add("v2", {0.0, 1.0, 0.0});
        store.add("v3", {0.9, 0.1, 0.0}, {{"tag", "z"}});
        NOVA_CHECK_EQ(store.size(), 3);
        NOVA_CHECK_EQ(store.dimension(), 3);
        NOVA_CHECK_TRUE(store.contains("v1"));
        NOVA_CHECK_STR_EQ(store.metadata("v3").at("tag"), "z");
        NOVA_CHECK_NEAR(store.vector("v2").at(1), 1.0, 1e-12);

        // cosine: query {1,0,0} -> v1 pehle, phir v3, phir v2
        std::vector<SearchResult> cos = store.search({1.0, 0.0, 0.0}, 3);
        NOVA_CHECK_EQ(cos.size(), 3);
        NOVA_CHECK_STR_EQ(cos[0].id, "v1");
        NOVA_CHECK_NEAR(cos[0].score, 1.0, 1e-12);
        NOVA_CHECK_STR_EQ(cos[1].id, "v3");
        NOVA_CHECK_NEAR(cos[2].score, 0.0, 1e-12);
        NOVA_CHECK_STR_EQ(cos[1].metadata.at("tag"), "z");

        // top-k
        std::vector<SearchResult> top1 = store.search({1.0, 0.0, 0.0}, 1);
        NOVA_CHECK_EQ(top1.size(), 1);
        NOVA_CHECK_STR_EQ(top1[0].id, "v1");

        // dot metric
        std::vector<SearchResult> dots = store.search({1.0, 0.0, 0.0}, 3, Metric::Dot);
        NOVA_CHECK_STR_EQ(dots[0].id, "v1");
        NOVA_CHECK_NEAR(dots[0].score, 1.0, 1e-12);
        NOVA_CHECK_STR_EQ(dots[1].id, "v3");

        // L2: chhoti distance behtar
        std::vector<SearchResult> l2 = store.search({1.0, 0.0, 0.0}, 3, Metric::L2);
        NOVA_CHECK_STR_EQ(l2[0].id, "v1");
        NOVA_CHECK_NEAR(l2[0].score, 0.0, 1e-12);
        NOVA_CHECK_STR_EQ(l2[1].id, "v3");

        // similarity helper
        NOVA_CHECK_NEAR(VectorStore::similarity({1, 0}, {1, 0}, Metric::Cosine), 1.0, 1e-12);
        NOVA_CHECK_NEAR(VectorStore::similarity({0, 0}, {1, 0}, Metric::Cosine), 0.0, 1e-12);
        NOVA_CHECK_NEAR(VectorStore::similarity({3, 4}, {0, 0}, Metric::L2), 5.0, 1e-12);

        // replace + remove + clear
        store.add("v1", {0.0, 0.0, 1.0});
        NOVA_CHECK_EQ(store.size(), 3);
        NOVA_CHECK_NEAR(store.vector("v1").at(2), 1.0, 1e-12);
        NOVA_CHECK_TRUE(store.remove("v2"));
        NOVA_CHECK_FALSE(store.remove("v2"));
        NOVA_CHECK_EQ(store.size(), 2);

        // galtiyan
        NOVA_CHECK_THROWS(store.add("bad", {1.0, 2.0}));          // dim match nahi
        NOVA_CHECK_THROWS(store.add("", {1.0, 2.0, 3.0}));        // khaali id
        NOVA_CHECK_THROWS(store.search({1.0, 2.0}, 1));              // query dim galat
        NOVA_CHECK_THROWS(store.vector("nahi-hai"));

        // ---- JSON persistence ----
        const std::string json = store.toJson();
        VectorStore fromJson = VectorStore::fromJson(json);
        NOVA_CHECK_EQ(fromJson.size(), 2);
        NOVA_CHECK_NEAR(fromJson.vector("v1").at(2), 1.0, 1e-12);
        NOVA_CHECK_STR_EQ(fromJson.metadata("v3").at("tag"), "z");

        const std::string jsonPath = nova::TempFile::uniquePath("nova-vs") + ".json";
        store.saveJson(jsonPath);
        VectorStore fromFile = VectorStore::loadJson(jsonPath);
        NOVA_CHECK_EQ(fromFile.size(), 2);
        std::remove(jsonPath.c_str());

        // ---- simple persistent file format ----
        const std::string binPath = nova::TempFile::uniquePath("nova-vs") + ".nvs";
        store.save(binPath);
        VectorStore fromBin = VectorStore::load(binPath);
        NOVA_CHECK_EQ(fromBin.size(), 2);
        NOVA_CHECK_EQ(fromBin.dimension(), 3);
        NOVA_CHECK_STR_EQ(fromBin.ids()[0], "v1");
        NOVA_CHECK_NEAR(fromBin.vector("v3").at(0), 0.9, 1e-12);
        std::remove(binPath.c_str());

        store.clear();
        NOVA_CHECK_TRUE(store.empty());
        NOVA_CHECK_EQ(store.dimension(), 0);
    }

    // ============================================================
    //  5. Embedding store + RAG helpers
    // ============================================================
    {
        // ---- chunking ----
        const std::string text =
            "Nova ek C++ framework hai. Ye HTTP server deta hai. "
            "AI layer bhi isme aata hai. Sab kuch header-only nahi hai.";
        std::vector<std::string> sentences = TextChunker::splitSentences(text);
        NOVA_CHECK_EQ(sentences.size(), 4);

        ChunkConfig cfg;
        cfg.chunkSize = 60;
        cfg.overlap = 15;
        std::vector<Chunk> chunks = TextChunker::split(text, cfg, "docA");
        NOVA_CHECK_GT(chunks.size(), 1);
        NOVA_CHECK_STR_EQ(chunks[0].id, "docA#0");
        NOVA_CHECK_STR_EQ(chunks[0].docId, "docA");
        for (const Chunk& chunk : chunks) {
            NOVA_CHECK_LE(chunk.text.size(), cfg.chunkSize);
            NOVA_CHECK_GT(chunk.text.size(), 0);
        }
        // sentences ke beech wala chunk boundary sentence par khatam hona chahiye
        NOVA_CHECK_TRUE(chunks[0].text.find('.') != std::string::npos);

        // overlap: doosra chunk pehle wale ka tail share karta hai
        if (chunks.size() >= 2) {
            NOVA_CHECK_LT(chunks[1].start, chunks[0].end);
        }

        // khaali text -> koi chunk nahi
        NOVA_CHECK_EQ(TextChunker::split("", cfg).size(), 0);

        // ---- embedding store ----
        EmbeddingStore es(keywordEmbedder, ChunkConfig{400, 0});
        NOVA_CHECK_TRUE(es.hasEmbedder());
        NOVA_CHECK_EQ(es.indexDocument("d1", "Nova framework ka HTTP server"), 1);
        NOVA_CHECK_EQ(es.indexDocument("d2", "AI model training aur inference"), 1);
        NOVA_CHECK_EQ(es.chunkCount(), 2);
        NOVA_CHECK_EQ(es.documentCount(), 2);

        std::vector<EmbeddingStore::Hit> hits = es.search("HTTP server", 2);
        NOVA_CHECK_EQ(hits.size(), 2);
        NOVA_CHECK_STR_EQ(hits[0].chunk.docId, "d1");
        NOVA_CHECK_GT(hits[0].score, hits[1].score);
        NOVA_CHECK_TRUE(hits[0].chunk.text.find("HTTP") != std::string::npos);

        // auto doc id
        EmbeddingStore autoStore(keywordEmbedder, ChunkConfig{400, 0});
        NOVA_CHECK_EQ(autoStore.indexText("nova framework"), 1);
        NOVA_CHECK_EQ(autoStore.documentCount(), 1);
        NOVA_CHECK_STR_EQ(autoStore.chunks()[0].docId, "doc-1");

        // embedder ke bina -> AiError
        EmbeddingStore noEmbedder;
        NOVA_CHECK_FALSE(noEmbedder.hasEmbedder());
        NOVA_CHECK_THROWS(noEmbedder.indexDocument("x", "kuch text"));

        // ---- context building ----
        Rag::ContextBudget budget;
        budget.maxChars = 10000;
        const std::string ctx = Rag::buildContext(hits, budget);
        NOVA_CHECK_GT(ctx.size(), 0);
        NOVA_CHECK_TRUE(ctx.find("HTTP") != std::string::npos);
        NOVA_CHECK_TRUE(ctx.find("---") != std::string::npos);      // separator

        // chhota budget -> kam context
        Rag::ContextBudget tight;
        tight.maxChars = 20;
        const std::string smallCtx = Rag::buildContext(hits, tight);
        NOVA_CHECK_LT(smallCtx.size(), ctx.size());

        // token budget
        Rag::ContextBudget tokenBudget;
        tokenBudget.maxChars = 0;
        tokenBudget.maxTokens = 3;
        const std::string tokenCtx = Rag::buildContext(hits, tokenBudget);
        NOVA_CHECK_LE(Rag::estimateTokens(tokenCtx), 3);

        // prompt
        const std::string prompt = Rag::buildPrompt("framework kya hai?", ctx);
        NOVA_CHECK_TRUE(prompt.find("Question: framework kya hai?") != std::string::npos);
        NOVA_CHECK_TRUE(prompt.find("Answer:") != std::string::npos);
        NOVA_CHECK_TRUE(prompt.find("Context:") != std::string::npos);
        const std::string bare = Rag::buildPrompt("hi", "");
        NOVA_CHECK_TRUE(bare.find("Context:") == std::string::npos);

        // estimateTokens / truncate
        NOVA_CHECK_EQ(Rag::estimateTokens("a b  c"), 3);
        NOVA_CHECK_EQ(Rag::estimateTokens(""), 0);
        NOVA_CHECK_STR_EQ(Rag::truncate("hello world", 5), "hello");
        NOVA_CHECK_STR_EQ(Rag::truncate("hi", 100), "hi");
    }

    // ============================================================
    //  6. Dataset loader
    // ============================================================
    {
        // ---- CSV ----
        const std::string csv = "name,age\nRam,20\nSita,21\nGeeta,19\n";
        Dataset ds = Dataset::fromCsv(csv);
        NOVA_CHECK_EQ(ds.size(), 3);
        NOVA_CHECK_TRUE(ds.hasColumn("name"));
        NOVA_CHECK_FALSE(ds.hasColumn("salary"));
        NOVA_CHECK_EQ(ds.columns().size(), 2);
        NOVA_CHECK_STR_EQ(ds.getString(0, "name"), "Ram");
        NOVA_CHECK_NEAR(ds.getDouble(0, "age"), 20.0, 1e-12);
        NOVA_CHECK_NEAR(ds.getDouble(2, "age"), 19.0, 1e-12);
        NOVA_CHECK_STR_EQ(ds.getString(1, "missing", "n/a"), "n/a");
        NOVA_CHECK_NEAR(ds.getDouble(1, "missing", -1.0), -1.0, 1e-12);

        // header ke bina
        Dataset noHeader = Dataset::fromCsv("1,2\n3,4\n", false);
        NOVA_CHECK_EQ(noHeader.size(), 2);
        NOVA_CHECK_STR_EQ(noHeader.columns()[0], "column1");
        NOVA_CHECK_NEAR(noHeader.getDouble(1, "column2"), 4.0, 1e-12);

        // ---- JSONL ----
        const std::string jsonl = "{\"a\":1,\"b\":\"x\"}\n\n{\"a\":2,\"b\":\"y\"}\n";
        Dataset jds = Dataset::fromJsonl(jsonl);
        NOVA_CHECK_EQ(jds.size(), 2);
        NOVA_CHECK_NEAR(jds.getDouble(0, "a"), 1.0, 1e-12);
        NOVA_CHECK_STR_EQ(jds.getString(1, "b"), "y");
        NOVA_CHECK_THROWS(Dataset::fromJsonl("not json\n"));
        NOVA_CHECK_THROWS(Dataset::fromJsonl("[1,2]\n"));   // object chahiye

        // JSONL round-trip
        Dataset back = Dataset::fromJsonl(ds.toJsonl());
        NOVA_CHECK_EQ(back.size(), 3);
        NOVA_CHECK_STR_EQ(back.getString(2, "name"), "Geeta");

        // ---- batching ----
        std::vector<Dataset::Batch> batches = ds.batches(2);
        NOVA_CHECK_EQ(batches.size(), 2);
        NOVA_CHECK_EQ(batches[0].size(), 2);
        NOVA_CHECK_EQ(batches[1].size(), 1);
        std::vector<Dataset::Batch> shuffledBatches = ds.batches(2, true, 42);
        NOVA_CHECK_EQ(shuffledBatches.size(), 2);
        NOVA_CHECK_THROWS(ds.batches(0));

        // ---- seeded shuffle ----
        Dataset a = ds;
        Dataset b = ds;
        a.shuffle(42);
        b.shuffle(42);
        NOVA_CHECK_STR_EQ(a.getString(0, "name"), b.getString(0, "name"));
        NOVA_CHECK_EQ(a.size(), 3);
        // shuffle ke baad bhi wahi rows hain
        std::vector<std::string> namesA;
        for (const auto& r : a) namesA.push_back(r.at("name").asString());
        std::sort(namesA.begin(), namesA.end());
        NOVA_CHECK_STR_EQ(namesA[0], "Geeta");
        NOVA_CHECK_STR_EQ(namesA[2], "Sita");

        // ---- train/test split ----
        Dataset train;
        Dataset test;
        ds.split(0.67, train, test, 42);
        NOVA_CHECK_EQ(train.size() + test.size(), 3);
        NOVA_CHECK_EQ(train.size(), 2);
        NOVA_CHECK_EQ(test.size(), 1);
        NOVA_CHECK_THROWS(ds.split(1.5, train, test));

        // ---- slice / iteration ----
        Dataset part = ds.slice(1, 3);
        NOVA_CHECK_EQ(part.size(), 2);
        NOVA_CHECK_STR_EQ(part.getString(0, "name"), "Sita");
        NOVA_CHECK_THROWS(ds.slice(0, 99));

        int visited = 0;
        ds.forEach([&visited](std::size_t, const Dataset::Row&) { ++visited; });
        NOVA_CHECK_EQ(visited, 3);

        int iterated = 0;
        for (const auto& r : ds) {
            NOVA_CHECK_TRUE(r.find("name") != r.end());
            ++iterated;
        }
        NOVA_CHECK_EQ(iterated, 3);

        // ---- file se ----
        const std::string csvPath = nova::TempFile::uniquePath("nova-ds") + ".csv";
        {
            std::string ignored = csvPath;
            ds.saveJsonl(ignored);   // JSONL file likh ke wapas padho
            Dataset fromFile = Dataset::fromJsonlFile(ignored);
            NOVA_CHECK_EQ(fromFile.size(), 3);
            std::remove(ignored.c_str());
        }
        NOVA_CHECK_THROWS(Dataset::fromCsvFile("/definitely/not/here.csv"));
    }

    // ============================================================
    //  7. Neural net
    // ============================================================
    {
        // ---- Dense forward / backward (haath se check) ----
        Dense dense(2, 1, 7);
        dense.setWeights(Tensor::fromData({2, 1}, {1.0, 2.0}), Tensor::fromData({1}, {0.0}));
        Tensor x = Tensor::fromData({2}, {3.0, 4.0});
        Tensor y = dense.forward(x);
        NOVA_CHECK_NEAR(y(0), 11.0, 1e-12);

        Tensor gradIn = dense.backward(Tensor::fromData({1}, {1.0}));
        NOVA_CHECK_NEAR(gradIn(0), 1.0, 1e-12);          // d/dx = w
        NOVA_CHECK_NEAR(gradIn(1), 2.0, 1e-12);
        NOVA_CHECK_NEAR(dense.gradWeights()(0, 0), 3.0, 1e-12);
        NOVA_CHECK_NEAR(dense.gradWeights()(1, 0), 4.0, 1e-12);
        NOVA_CHECK_NEAR(dense.gradBias()(0), 1.0, 1e-12);

        // batch forward: bias broadcast hota hai
        Tensor xb = Tensor::fromData({2, 2}, {1.0, 0.0, 0.0, 1.0});
        Tensor yb = dense.forward(xb);
        NOVA_CHECK_EQ(yb.dim(0), 2);
        NOVA_CHECK_NEAR(yb(0, 0), 1.0, 1e-12);
        NOVA_CHECK_NEAR(yb(1, 0), 2.0, 1e-12);
        NOVA_CHECK_THROWS(dense.forward(Tensor::ones({3})));
        NOVA_CHECK_THROWS(dense.setWeights(Tensor::ones({3, 3}), Tensor::ones({1})));

        // ---- activations ----
        Activation relu(ActivationType::Relu);
        NOVA_CHECK_STR_EQ(relu.kind(), "relu");
        Tensor r = relu.forward(Tensor::fromData({4}, {-1.0, 2.0, -0.5, 3.0}));
        NOVA_CHECK_NEAR(r(0), 0.0, 1e-12);
        NOVA_CHECK_NEAR(r(1), 2.0, 1e-12);
        NOVA_CHECK_NEAR(r(3), 3.0, 1e-12);
        Tensor rBack = relu.backward(Tensor::fromData({4}, {1.0, 1.0, 1.0, 1.0}));
        NOVA_CHECK_NEAR(rBack(0), 0.0, 1e-12);
        NOVA_CHECK_NEAR(rBack(1), 1.0, 1e-12);

        Activation sigmoid(ActivationType::Sigmoid);
        Tensor s = sigmoid.forward(Tensor::fromData({1}, {0.0}));
        NOVA_CHECK_NEAR(s(0), 0.5, 1e-12);
        Tensor sBack = sigmoid.backward(Tensor::fromData({1}, {1.0}));
        NOVA_CHECK_NEAR(sBack(0), 0.25, 1e-12);          // y*(1-y) = 0.25

        Activation tanhAct(ActivationType::Tanh);
        Tensor th = tanhAct.forward(Tensor::fromData({1}, {0.0}));
        NOVA_CHECK_NEAR(th(0), 0.0, 1e-12);

        Activation softmax(ActivationType::Softmax);
        Tensor sm = softmax.forward(Tensor::fromData({3}, {1.0, 2.0, 3.0}));
        NOVA_CHECK_NEAR(sm.sum(), 1.0, 1e-12);
        Tensor smBack = softmax.backward(Tensor::fromData({3}, {1.0, 0.0, 0.0}));
        NOVA_CHECK_NEAR(smBack.sum(), 0.0, 1e-9);        // softmax grad ka sum 0 hota hai

        NOVA_CHECK_THROWS(Activation::parse("nahi-hai"));
        NOVA_CHECK_EQ(Activation::nameOf(ActivationType::Tanh), std::string("tanh"));

        // ---- losses ----
        NOVA_CHECK_NEAR(Loss::mse(Tensor::fromData({2}, {1.0, 2.0}),
                                  Tensor::fromData({2}, {1.0, 3.0})),
                        0.5, 1e-12);
        NOVA_CHECK_NEAR(Loss::crossEntropy(Tensor::fromData({2}, {0.5, 0.5}),
                                           Tensor::fromData({2}, {1.0, 0.0})),
                        -std::log(0.5) / 2.0, 1e-9);
        NOVA_CHECK_THROWS(Loss::mse(Tensor::ones({2}), Tensor::ones({3})));

        // ---- linear separation (2 class, softmax + cross-entropy) ----
        Sequential linear;
        linear.emplace<Dense>(2, 2, 21);
        linear.emplace<Activation>(ActivationType::Softmax);
        NOVA_CHECK_EQ(linear.layerCount(), 2);
        NOVA_CHECK_EQ(linear.parameterCount(), 6);       // 2*2 + 2

        Tensor lx = Tensor::fromData({4, 2}, {2.0, 2.0, 2.0, 1.0, -2.0, -1.0, -1.0, -2.0});
        Tensor ly = Tensor::fromData({4, 2}, {1, 0, 1, 0, 0, 1, 0, 1});
        double linearLoss = 0.0;
        for (int step = 0; step < 1500; ++step) {
            linearLoss = linear.trainStep(lx, ly, LossType::CrossEntropy, 0.5);
        }
        NOVA_CHECK_LT(linearLoss, 0.1);
        NOVA_CHECK_LT(linear.evaluate(lx, ly, LossType::CrossEntropy), 0.1);
        Tensor linearPred = linear.predict(lx);
        NOVA_CHECK_EQ(Matrix::argmax(linearPred, 1)[0], 0);
        NOVA_CHECK_EQ(Matrix::argmax(linearPred, 1)[2], 1);

        // ---- XOR (2 hidden tanh units, sigmoid output, MSE) ----
        Sequential xorNet;
        xorNet.emplace<Dense>(2, 4, 7);
        xorNet.emplace<Activation>(ActivationType::Tanh);
        xorNet.emplace<Dense>(4, 1, 11);
        xorNet.emplace<Activation>(ActivationType::Sigmoid);

        Tensor xx = Tensor::fromData({4, 2}, {0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 1.0, 1.0});
        Tensor xy = Tensor::fromData({4, 1}, {0.0, 1.0, 1.0, 0.0});
        double xorLoss = 0.0;
        for (int step = 0; step < 20000; ++step) {
            xorLoss = xorNet.trainStep(xx, xy, LossType::MSE, 0.5);
        }
        NOVA_CHECK_LT(xorLoss, 0.1);
        Tensor xorPred = xorNet.predict(xx);
        NOVA_CHECK_LT(xorPred(0, 0), 0.25);              // 0 xor 0 -> 0
        NOVA_CHECK_GT(xorPred(1, 0), 0.75);              // 0 xor 1 -> 1
        NOVA_CHECK_GT(xorPred(2, 0), 0.75);              // 1 xor 0 -> 1
        NOVA_CHECK_LT(xorPred(3, 0), 0.25);              // 1 xor 1 -> 0

        // ---- weights save / load ----
        const std::string weightsPath = nova::TempFile::uniquePath("nova-weights") + ".json";
        xorNet.save(weightsPath);
        Sequential loaded = Sequential::load(weightsPath);
        NOVA_CHECK_EQ(loaded.layerCount(), xorNet.layerCount());
        Tensor loadedPred = loaded.predict(xx);
        NOVA_CHECK_TRUE(loadedPred.allClose(xorPred, 1e-9));
        std::remove(weightsPath.c_str());

        // JSON round-trip seed ke bina bhi same
        Sequential fromJson = Sequential::fromJson(xorNet.toJson());
        NOVA_CHECK_TRUE(fromJson.predict(xx).allClose(xorPred, 1e-9));
        NOVA_CHECK_THROWS(Sequential::fromJson("{ not json"));
        NOVA_CHECK_THROWS(Sequential().forward(xx));     // koi layer nahi
        NOVA_CHECK_THROWS(Sequential::fromJson("{\"layers\":[{\"kind\":\"nahi\"}]}"));
    }

    // ============================================================
    //  8. ONNX Runtime wrapper (optional)
    // ============================================================
    {
        // Is build me ONNX Runtime nahi hai (NOVA_HAS_ONNXRUNTIME default off).
        // Wrapper phir bhi compile hota hai aur saaf-saaf batata hai.
#if defined(NOVA_HAS_ONNXRUNTIME)
        // real ONNX Runtime ke saath build: runtime available hona chahiye
        NOVA_CHECK_TRUE(OnnxModel::runtimeAvailable());
        NOVA_CHECK_FALSE(OnnxModel::runtimeVersion().empty());
        NOVA_CHECK_TRUE(OnnxModel::runtimeVersion().find("not available") == std::string::npos);
#else
        NOVA_CHECK_FALSE(OnnxModel::runtimeAvailable());
        NOVA_CHECK_FALSE(OnnxModel::runtimeVersion().empty());
        NOVA_CHECK_TRUE(OnnxModel::runtimeVersion().find("not available") != std::string::npos);
#endif

        OnnxModel model;
        NOVA_CHECK_FALSE(model.loaded());
        NOVA_CHECK_THROWS(model.load("model.onnx"));
        NOVA_CHECK_FALSE(model.loaded());
        NOVA_CHECK_THROWS(model.load(""));
        NOVA_CHECK_THROWS(model.run({}));
        NOVA_CHECK_THROWS(model.inputNames());
        NOVA_CHECK_THROWS(model.outputNames());

        // unload safe hai
        NOVA_CHECK_NO_THROW(model.unload());

        // move bhi chalega
        OnnxModel moved(std::move(model));
        NOVA_CHECK_FALSE(moved.loaded());
        NOVA_CHECK_THROWS(moved.load("kuch.onnx"));
    }
}
NOVA_TEST_END();
